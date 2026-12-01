#ifndef RM_BACKUP_H
#define RM_BACKUP_H

#include <QCoreApplication>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace rm {

class AuditLog;
class Clock;
class Database;

struct BackupFile
{
    QString path;
    QString fileName;
    QDateTime modified;
    qint64 size = 0;
};

// What checking a backup found (section 10, Restore).
struct BackupCheck
{
    bool ok = false;
    QStringList problems; // why it can't be restored; empty when ok
    int schemaVersion = 0;
    QString restaurantName;
    QString username;
    QDateTime lastChange; // the newest audit entry, UTC
    int ingredients = 0;
    int dishes = 0;
    int salesDays = 0;
    int deliveries = 0;
};

// Backups and restores (section 10). Backups are whole copies of the database made with SQLite's VACUUM INTO,
// so they are consistent even while the app is in use.
class BackupService
{
    Q_DECLARE_TR_FUNCTIONS(BackupService)

public:
    static const int kKeepDaily = 30;

    BackupService(Database &db, AuditLog &audit, const QString &dataDir, const Clock &clock);

    // <data folder>\backups
    QString backupDirectory() const;
    // The automatic daily backups, newest first.
    QList<BackupFile> dailyBackups() const;
    // Makes today's backup if there isn't one yet and keeps only the newest 30. Returns the file made, or an
    // empty string if today's already exists. Throws Error.
    QString makeDailyBackup();
    // A backup to any folder, such as a USB stick. Returns the file made. Throws Error.
    QString backupTo(const QString &folder);
    // A copy of the data as it is, made before a newer version of the program upgrades it:
    // backups\restaurant-before-upgrade-<date>-schema<N>.db. It is kept until deleted by hand. Throws Error.
    QString makeUpgradeBackup(int schemaVersion);

    // Checks a backup thoroughly without changing it: that it is a Restaurant Manager database this version can
    // read, its integrity, its foreign keys and its ledger totals, and that it has a manager account.
    static BackupCheck check(const QString &path);

    // Restoring happens when the app starts again, before the database is opened. This checks the backup and
    // puts a copy of it in place to be restored. Throws Error if the check fails.
    void stageRestore(const QString &path);
    bool hasStagedRestore() const;
    // Puts a staged restore in place, keeping the current data as a backup first. Returns a description for the
    // audit log, or an empty string if nothing was staged. Throws Error, leaving the current data as it was.
    static QString applyStagedRestore(const QString &dataDir, const QDateTime &nowUtc);

private:
    void vacuumInto(const QString &path);

    Database &m_db;
    AuditLog &m_audit;
    QString m_dataDir;
    const Clock &m_clock;
};

} // namespace rm

#endif
