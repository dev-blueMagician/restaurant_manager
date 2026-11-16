#include "backup.h"

#include "audit.h"
#include "clock.h"
#include "db/database.h"
#include "db/migrations.h"
#include "error.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

namespace rm {

namespace {

// restaurant-YYYY-MM-DD.db. The question marks are escaped so they aren't read as trigraphs.
const char kDailyPattern[] = "restaurant-\?\?\?\?-\?\?-\?\?.db";
const char kPendingFile[] = "restore-pending.db";
const char kPendingNameFile[] = "restore-pending.txt";

bool hasTable(const Database &db, const QString &name)
{
    Query q(db, QStringLiteral("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = :name"));
    q.bind(QStringLiteral(":name"), name);
    q.exec();
    return q.next() && q.int64(0) > 0;
}

qint64 count(const Database &db, const QString &sql)
{
    return scalar(db, sql).toLongLong();
}

} // namespace

const int BackupService::kKeepDaily;

BackupService::BackupService(Database &db, AuditLog &audit, const QString &dataDir, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_dataDir(dataDir)
    , m_clock(clock)
{
}

QString BackupService::backupDirectory() const
{
    return QDir(m_dataDir).filePath(QStringLiteral("backups"));
}

QList<BackupFile> BackupService::dailyBackups() const
{
    QList<BackupFile> result;
    const QFileInfoList files = QDir(backupDirectory())
                                    .entryInfoList(QStringList() << QString::fromLatin1(kDailyPattern), QDir::Files,
                                                   QDir::Name | QDir::Reversed);
    for (const QFileInfo &info : files) {
        BackupFile f;
        f.path = info.absoluteFilePath();
        f.fileName = info.fileName();
        f.modified = info.lastModified();
        f.size = info.size();
        result << f;
    }
    return result;
}

void BackupService::vacuumInto(const QString &path)
{
    if (m_db.inTransaction())
        throw Error(tr("A backup can't be made in the middle of a change."));
    if (QFileInfo::exists(path))
        throw Error(tr("%1 already exists.").arg(QDir::toNativeSeparators(path)));
    Query q(m_db, QStringLiteral("VACUUM INTO :path"));
    q.bind(QStringLiteral(":path"), QDir::toNativeSeparators(path));
    q.exec();
    if (!QFileInfo::exists(path))
        throw Error(tr("The backup %1 couldn't be written.").arg(QDir::toNativeSeparators(path)));
}

QString BackupService::makeDailyBackup()
{
    const QString folder = backupDirectory();
    if (!QDir().mkpath(folder))
        throw Error(tr("The backup folder %1 can't be created.").arg(QDir::toNativeSeparators(folder)));
    const QString path =
        QDir(folder).filePath(QStringLiteral("restaurant-%1.db").arg(toDateText(localToday(m_clock))));
    QString made;
    if (!QFileInfo::exists(path)) {
        vacuumInto(path);
        made = path;
    }
    const QList<BackupFile> all = dailyBackups();
    for (int i = kKeepDaily; i < all.size(); ++i)
        QFile::remove(all.at(i).path);
    return made;
}

QString BackupService::backupTo(const QString &folder)
{
    if (folder.trimmed().isEmpty() || !QFileInfo(folder).isDir())
        throw Error(tr("Choose a folder to save the backup in."));
    const QString stem = QStringLiteral("Restaurant Manager backup %1")
                             .arg(m_clock.nowUtc().toLocalTime().toString(QStringLiteral("yyyy-MM-dd HHmm")));
    QString path = QDir(folder).filePath(stem + QStringLiteral(".db"));
    for (int n = 2; QFileInfo::exists(path); ++n)
        path = QDir(folder).filePath(QStringLiteral("%1 (%2).db").arg(stem).arg(n));
    vacuumInto(path);
    m_audit.record(audit::BackupMade, QStringLiteral("Backed up to %1.").arg(QDir::toNativeSeparators(path)));
    return path;
}

BackupCheck BackupService::check(const QString &path)
{
    BackupCheck result;
    QFileInfo info(path);
    if (!info.isFile() || !info.isReadable()) {
        result.problems << tr("%1 can't be read.").arg(QDir::toNativeSeparators(path));
        return result;
    }
    // Work on a copy, so the chosen file is never changed.
    QTemporaryDir temp;
    const QString copy = temp.filePath(QStringLiteral("check.db"));
    if (!temp.isValid() || !QFile::copy(path, copy)) {
        result.problems << tr("%1 can't be copied to check it.").arg(QDir::toNativeSeparators(path));
        return result;
    }
    QFile::setPermissions(copy, QFile::ReadOwner | QFile::WriteOwner);
    try {
        Database db(copy);
        if (scalar(db, QStringLiteral("PRAGMA application_id")).toInt() != kApplicationId) {
            result.problems << tr("The file isn't a Restaurant Manager backup.");
            return result;
        }
        result.schemaVersion = schemaVersion(db);
        if (result.schemaVersion < 1) {
            result.problems << tr("The backup is empty.");
            return result;
        }
        if (result.schemaVersion > latestSchemaVersion()) {
            result.problems << tr("The backup was made by a newer version of Restaurant Manager. Update this copy "
                                  "first.");
            return result;
        }

        // Integrity: the file itself, then the links between tables.
        Query integrity(db, QStringLiteral("PRAGMA integrity_check"));
        integrity.exec();
        QStringList damage;
        while (integrity.next()) {
            if (integrity.text(0) != QLatin1String("ok"))
                damage << integrity.text(0);
        }
        if (!damage.isEmpty())
            result.problems << tr("The backup is damaged: %1").arg(damage.mid(0, 3).join(QStringLiteral("; ")));
        Query keys(db, QStringLiteral("PRAGMA foreign_key_check"));
        keys.exec();
        int broken = 0;
        while (keys.next())
            ++broken;
        if (broken > 0)
            result.problems << tr("%n record(s) in the backup point to records that don't exist.", nullptr, broken);

        // The ledger totals: stock levels equal the stock ledger, and deliveries equal their lines.
        if (hasTable(db, QStringLiteral("stock_movements"))) {
            const qint64 wrong = count(db, QStringLiteral(
                "SELECT count(*) FROM ingredients i LEFT JOIN stock_levels l ON l.ingredient_id = i.id "
                "LEFT JOIN (SELECT ingredient_id, sum(quantity) AS q, sum(value) AS v FROM stock_movements "
                "GROUP BY ingredient_id) m ON m.ingredient_id = i.id "
                "WHERE coalesce(l.on_hand, 0) <> coalesce(m.q, 0) OR coalesce(l.value, 0) <> coalesce(m.v, 0)"));
            if (wrong > 0)
                result.problems << tr("The stock of %n ingredient(s) doesn't match the stock ledger.", nullptr, int(wrong));
        }
        if (hasTable(db, QStringLiteral("receipt_lines"))) {
            const qint64 wrong = count(db, QStringLiteral(
                "SELECT count(*) FROM receipts r WHERE r.subtotal <> "
                "(SELECT coalesce(sum(amount), 0) FROM receipt_lines l WHERE l.receipt_id = r.id)"));
            if (wrong > 0)
                result.problems << tr("%n deliver(ies) don't match their lines.", nullptr, int(wrong));
        }
        if (hasTable(db, QStringLiteral("payment_allocations"))) {
            const qint64 wrong = count(db, QStringLiteral(
                "SELECT count(*) FROM payments p WHERE p.amount < "
                "(SELECT coalesce(sum(amount), 0) FROM payment_allocations a WHERE a.payment_id = p.id)"));
            if (wrong > 0)
                result.problems << tr("%n payment(s) pay more than their amount.", nullptr, int(wrong));
        }

        if (count(db, QStringLiteral("SELECT count(*) FROM manager")) != 1) {
            result.problems << tr("The backup has no manager account.");
        } else {
            result.username = scalar(db, QStringLiteral("SELECT username FROM manager")).toString();
        }
        result.restaurantName =
            scalar(db, QStringLiteral("SELECT coalesce((SELECT value FROM settings WHERE key = 'restaurant_name'), '')"))
                .toString();
        result.lastChange = fromIsoUtc(scalar(db, QStringLiteral("SELECT coalesce(max(at), '') FROM audit_log")).toString());
        if (hasTable(db, QStringLiteral("ingredients")))
            result.ingredients = int(count(db, QStringLiteral("SELECT count(*) FROM ingredients")));
        if (hasTable(db, QStringLiteral("dishes")))
            result.dishes = int(count(db, QStringLiteral("SELECT count(*) FROM dishes")));
        if (hasTable(db, QStringLiteral("sales_days")))
            result.salesDays = int(count(db, QStringLiteral("SELECT count(*) FROM sales_days")));
        if (hasTable(db, QStringLiteral("receipts")))
            result.deliveries = int(count(db, QStringLiteral("SELECT count(*) FROM receipts")));
    } catch (const Error &e) {
        result.problems << tr("The file can't be read as a database: %1").arg(e.message());
        return result;
    }
    result.ok = result.problems.isEmpty();
    return result;
}

void BackupService::stageRestore(const QString &path)
{
    const BackupCheck c = check(path);
    if (!c.ok)
        throw Error(c.problems.join(QLatin1Char('\n')));
    const QString pending = QDir(m_dataDir).filePath(QString::fromLatin1(kPendingFile));
    QFile::remove(pending);
    if (!QFile::copy(path, pending))
        throw Error(tr("The backup can't be copied into the data folder."));
    QFile::setPermissions(pending, QFile::ReadOwner | QFile::WriteOwner);
    QFile name(QDir(m_dataDir).filePath(QString::fromLatin1(kPendingNameFile)));
    if (name.open(QIODevice::WriteOnly | QIODevice::Truncate))
        name.write(QFileInfo(path).fileName().toUtf8());
    m_audit.record(audit::RestoreStaged,
                   QStringLiteral("Restore of %1 (%2, last changed %3) to be done on restart.")
                       .arg(QDir::toNativeSeparators(path), c.restaurantName, toIsoUtc(c.lastChange)));
}

bool BackupService::hasStagedRestore() const
{
    return QFileInfo::exists(QDir(m_dataDir).filePath(QString::fromLatin1(kPendingFile)));
}

QString BackupService::applyStagedRestore(const QString &dataDir, const QDateTime &nowUtc)
{
    const QDir dir(dataDir);
    const QString pending = dir.filePath(QString::fromLatin1(kPendingFile));
    if (!QFileInfo::exists(pending))
        return QString();
    QString original;
    QFile name(dir.filePath(QString::fromLatin1(kPendingNameFile)));
    if (name.open(QIODevice::ReadOnly))
        original = QString::fromUtf8(name.readAll()).trimmed();
    name.close();

    // Checked again: the staged file could have been changed since.
    const BackupCheck c = check(pending);
    if (!c.ok) {
        QFile::remove(pending);
        QFile::remove(name.fileName());
        throw Error(tr("The backup to restore failed its checks, so nothing was changed:\n%1")
                        .arg(c.problems.join(QLatin1Char('\n'))));
    }

    const QString current = dir.filePath(QStringLiteral("restaurant.db"));
    const QString backups = dir.filePath(QStringLiteral("backups"));
    QString kept;
    if (QFileInfo::exists(current)) {
        if (!QDir().mkpath(backups))
            throw Error(tr("The backup folder %1 can't be created.").arg(QDir::toNativeSeparators(backups)));
        kept = QDir(backups).filePath(QStringLiteral("restaurant-before-restore-%1.db")
                                          .arg(nowUtc.toLocalTime().toString(QStringLiteral("yyyy-MM-dd-HHmmss"))));
        if (!QFile::copy(current, kept))
            throw Error(tr("The current data can't be kept as a backup, so nothing was restored."));
        // A journal left by the old file must not be applied to the restored one.
        for (const char *suffix : { "-journal", "-wal", "-shm" })
            QFile::remove(current + QString::fromLatin1(suffix));
        if (!QFile::remove(current))
            throw Error(tr("The current data file can't be replaced, so nothing was restored."));
    }
    if (!QFile::rename(pending, current)) {
        if (!kept.isEmpty())
            QFile::copy(kept, current);
        throw Error(tr("The backup can't be put in place, so nothing was restored."));
    }
    QFile::remove(name.fileName());
    return kept.isEmpty() ? QStringLiteral("Restored from %1.").arg(original)
                          : QStringLiteral("Restored from %1. The data before the restore is kept as %2.")
                                .arg(original, QDir::toNativeSeparators(kept));
}

} // namespace rm
