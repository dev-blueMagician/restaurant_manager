// Build step 7: backups, restores, the audit view's search and the demo data (sections 3 and 10).

#include "audit.h"
#include "backup.h"
#include "bills.h"
#include "clock.h"
#include "currencies.h"
#include "customers.h"
#include "db/database.h"
#include "db/migrations.h"
#include "demodata.h"
#include "error.h"
#include "ingredients.h"
#include "reports.h"
#include "services.h"
#include "stockcount.h"
#include "testsupport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopedPointer>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;
using namespace rm::test;

class TestBackup : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void dailyBackups();
    void backupToFolder();
    void checkGoodBackup();
    void checkRefusesBadFiles();
    void restore();
    void restoreRefusesDamagedStagedFile();
    void auditSearch();
    void demoData();
    void demoDataInAnotherCurrency();
    void upgradeMakesABackupFirst();

private:
    Services &s() { return *m_services; }
    void createAccount(Services &services, const Currency &home = commonCurrencies().first());
    qint64 addIngredient(const QString &name);
    // A backup copy to change, for the checks.
    QString tamperedCopy(const QString &name, const QStringList &sql);

    QScopedPointer<QTemporaryDir> m_dir;
    QString m_dataDir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
};

void TestBackup::initTestCase()
{
    useFastPasswordHashing();
}

void TestBackup::createAccount(Services &services, const Currency &home)
{
    AccountService::NewAccount account;
    account.restaurantName = QStringLiteral("Golden Dragon");
    account.homeCurrency = home;
    account.username = QStringLiteral("manager");
    account.password = QStringLiteral("dumplings 42");
    account.passwordAgain = account.password;
    services.account().createAccount(account);
}

void TestBackup::init()
{
    m_dir.reset(new QTemporaryDir);
    QVERIFY(m_dir->isValid());
    m_dataDir = m_dir->filePath(QStringLiteral("data"));
    m_clock = FakeClock();
    m_services.reset(new Services(m_dataDir, m_clock));
    createAccount(s());
}

void TestBackup::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

qint64 TestBackup::addIngredient(const QString &name)
{
    Ingredient i;
    i.name = name;
    i.displayUnit = QStringLiteral("kg");
    return s().ingredients().create(i);
}

QString TestBackup::tamperedCopy(const QString &name, const QStringList &sql)
{
    const QString folder = m_dir->filePath(QStringLiteral("copies"));
    QDir().mkpath(folder);
    const QString made = s().backup().backupTo(folder);
    const QString path = QDir(folder).filePath(name);
    QFile::rename(made, path);
    {
        Database db(path);
        execSql(db, QStringLiteral("PRAGMA foreign_keys = OFF"));
        for (const QString &statement : sql)
            execSql(db, statement);
    }
    return path;
}

// --- Backups ---

void TestBackup::dailyBackups()
{
    const QString first = s().backup().makeDailyBackup();
    QCOMPARE(QFileInfo(first).fileName(), QStringLiteral("restaurant-2026-11-15.db"));
    QVERIFY(QFileInfo(first).size() > 0);
    QCOMPARE(QFileInfo(first).absolutePath(), QDir(s().backup().backupDirectory()).absolutePath());
    QVERIFY(s().backup().makeDailyBackup().isEmpty()); // one a day

    // Only the newest 30 are kept.
    for (int day = 1; day <= 34; ++day) {
        m_clock.advance(24 * 3600);
        QVERIFY(!s().backup().makeDailyBackup().isEmpty());
    }
    const QList<BackupFile> files = s().backup().dailyBackups();
    QCOMPARE(files.size(), BackupService::kKeepDaily);
    QCOMPARE(files.first().fileName, QStringLiteral("restaurant-%1.db").arg(toDateText(localToday(m_clock))));
    QCOMPARE(files.last().fileName,
             QStringLiteral("restaurant-%1.db").arg(toDateText(localToday(m_clock).addDays(-29))));
    QVERIFY(!QFileInfo::exists(first));
}

void TestBackup::backupToFolder()
{
    addIngredient(QStringLiteral("Rice"));
    const QString folder = m_dir->filePath(QStringLiteral("usb"));
    QVERIFY_EXCEPTION_THROWN(s().backup().backupTo(folder), Error); // no such folder
    QDir().mkpath(folder);
    const QString one = s().backup().backupTo(folder);
    QVERIFY(QFileInfo(one).fileName().startsWith(QStringLiteral("Restaurant Manager backup 2026-11-15")));
    const QString two = s().backup().backupTo(folder);
    QVERIFY(two != one);
    QVERIFY(QFileInfo(two).fileName().contains(QStringLiteral("(2)")));
    QCOMPARE(s().audit().recent(1).first().action, QString::fromLatin1(audit::BackupMade));
}

void TestBackup::checkGoodBackup()
{
    addIngredient(QStringLiteral("Rice"));
    s().stock().addOpeningStock(s().ingredients().list().first().id, localToday(m_clock), 1000000, 50, QString());
    const QString folder = m_dir->filePath(QStringLiteral("usb"));
    QDir().mkpath(folder);
    const QString path = s().backup().backupTo(folder);
    const BackupCheck c = BackupService::check(path);
    QVERIFY2(c.ok, qPrintable(c.problems.join(QLatin1Char('\n'))));
    QCOMPARE(c.schemaVersion, latestSchemaVersion());
    QCOMPARE(c.restaurantName, QStringLiteral("Golden Dragon"));
    QCOMPARE(c.username, QStringLiteral("manager"));
    QCOMPARE(c.ingredients, 1);
    QVERIFY(c.lastChange.isValid());
    // Checking never changes the file.
    const QDateTime modified = QFileInfo(path).lastModified();
    BackupService::check(path);
    QCOMPARE(QFileInfo(path).lastModified(), modified);
}

void TestBackup::checkRefusesBadFiles()
{
    const qint64 rice = addIngredient(QStringLiteral("Rice"));
    s().stock().addOpeningStock(rice, localToday(m_clock), 1000000, 50, QString());

    BackupCheck c = BackupService::check(m_dir->filePath(QStringLiteral("missing.db")));
    QVERIFY(!c.ok);

    const QString junk = m_dir->filePath(QStringLiteral("junk.db"));
    QFile file(junk);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(4096, 'x'));
    file.close();
    c = BackupService::check(junk);
    QVERIFY(!c.ok);
    QVERIFY(c.problems.first().contains(QStringLiteral("can't be read as a database")));

    const QString other = m_dir->filePath(QStringLiteral("other.db"));
    {
        Database db(other);
        execSql(db, QStringLiteral("CREATE TABLE notes (id INTEGER PRIMARY KEY)"));
    }
    c = BackupService::check(other);
    QVERIFY(!c.ok);
    QVERIFY(c.problems.first().contains(QStringLiteral("isn't a Restaurant Manager backup")));

    c = BackupService::check(tamperedCopy(QStringLiteral("newer.db"), QStringList() << QStringLiteral("PRAGMA user_version = 999")));
    QVERIFY(!c.ok);
    QVERIFY(c.problems.first().contains(QStringLiteral("newer version")));

    c = BackupService::check(tamperedCopy(
        QStringLiteral("ledger.db"), QStringList() << QStringLiteral("DROP TRIGGER stock_levels_match_ledger")
                                                   << QStringLiteral("UPDATE stock_levels SET on_hand = on_hand + 1")));
    QVERIFY(!c.ok);
    QVERIFY2(c.problems.join(QLatin1Char(' ')).contains(QStringLiteral("doesn't match the stock ledger")),
             qPrintable(c.problems.join(QLatin1Char(' '))));

    c = BackupService::check(tamperedCopy(
        QStringLiteral("keys.db"), QStringList() << QStringLiteral("INSERT INTO stock_levels (ingredient_id) VALUES (999)")));
    QVERIFY(!c.ok);
    QVERIFY(c.problems.join(QLatin1Char(' ')).contains(QStringLiteral("that doesn't exist")));

    c = BackupService::check(tamperedCopy(QStringLiteral("account.db"),
                                          QStringList() << QStringLiteral("DROP TRIGGER users_kept")
                                                        << QStringLiteral("DELETE FROM users")));
    QVERIFY(!c.ok);
    QVERIFY(c.problems.join(QLatin1Char(' ')).contains(QStringLiteral("no active admin account")));
}

// --- Restores ---

void TestBackup::restore()
{
    addIngredient(QStringLiteral("Rice"));
    const QString folder = m_dir->filePath(QStringLiteral("usb"));
    QDir().mkpath(folder);
    const QString backup = s().backup().backupTo(folder);
    addIngredient(QStringLiteral("Flour")); // after the backup

    // Nothing staged: nothing happens.
    QCOMPARE(BackupService::applyStagedRestore(m_dataDir, m_clock.nowUtc()), QString());
    QVERIFY(!s().backup().hasStagedRestore());
    QVERIFY_EXCEPTION_THROWN(s().backup().stageRestore(m_dir->filePath(QStringLiteral("missing.db"))), Error);
    QVERIFY(!s().backup().hasStagedRestore());

    s().backup().stageRestore(backup);
    QVERIFY(s().backup().hasStagedRestore());
    QCOMPARE(s().audit().recent(1).first().action, QString::fromLatin1(audit::RestoreStaged));

    // The app restarts: the database is closed, the restore put in place, and the database opened again.
    m_services.reset();
    const QString done = BackupService::applyStagedRestore(m_dataDir, m_clock.nowUtc());
    QVERIFY2(done.startsWith(QStringLiteral("Restored from Restaurant Manager backup")), qPrintable(done));
    QVERIFY(done.contains(QStringLiteral("restaurant-before-restore-")));
    m_services.reset(new Services(m_dataDir, m_clock));
    m_services->audit().record(audit::Restored, done);
    QCOMPARE(s().ingredients().list().size(), 1);
    QCOMPARE(s().ingredients().list().first().name, QStringLiteral("Rice"));
    QVERIFY(!s().backup().hasStagedRestore());

    // The data from before the restore was kept, and can itself be restored.
    const QStringList kept = QDir(s().backup().backupDirectory())
                                 .entryList(QStringList() << QStringLiteral("restaurant-before-restore-*.db"));
    QCOMPARE(kept.size(), 1);
    const BackupCheck c = BackupService::check(QDir(s().backup().backupDirectory()).filePath(kept.first()));
    QVERIFY(c.ok);
    QCOMPARE(c.ingredients, 2);
}

void TestBackup::restoreRefusesDamagedStagedFile()
{
    addIngredient(QStringLiteral("Rice"));
    const QString folder = m_dir->filePath(QStringLiteral("usb"));
    QDir().mkpath(folder);
    s().backup().stageRestore(s().backup().backupTo(folder));
    m_services.reset();
    // The staged file is damaged before the restart.
    QFile pending(QDir(m_dataDir).filePath(QStringLiteral("restore-pending.db")));
    QVERIFY(pending.open(QIODevice::WriteOnly | QIODevice::Truncate));
    pending.write(QByteArray(2048, 'z'));
    pending.close();
    QVERIFY_EXCEPTION_THROWN(BackupService::applyStagedRestore(m_dataDir, m_clock.nowUtc()), Error);
    QVERIFY(!QFileInfo::exists(pending.fileName()));
    m_services.reset(new Services(m_dataDir, m_clock));
    QCOMPARE(s().ingredients().list().size(), 1); // unchanged
}

// --- The audit view ---

void TestBackup::auditSearch()
{
    addIngredient(QStringLiteral("Rice"));
    m_clock.advance(2 * 24 * 3600);
    addIngredient(QStringLiteral("Brown sugar"));

    AuditLog::Filter all;
    QList<AuditLog::Entry> entries = s().audit().search(all);
    QVERIFY(entries.size() >= 3); // first run and two ingredients
    QCOMPARE(entries.first().action, QString::fromLatin1(audit::IngredientAdded));

    AuditLog::Filter byAction;
    byAction.action = QString::fromLatin1(audit::IngredientAdded);
    QCOMPARE(s().audit().search(byAction).size(), 2);
    AuditLog::Filter byText;
    byText.text = QStringLiteral("brown");
    QCOMPARE(s().audit().search(byText).size(), 1);
    AuditLog::Filter byDate;
    byDate.from = localToday(m_clock);
    byDate.to = localToday(m_clock);
    entries = s().audit().search(byDate);
    QCOMPARE(entries.size(), 1);
    QVERIFY(entries.first().details.contains(QStringLiteral("Brown sugar")));
    byDate.limit = 0;
    QCOMPARE(s().audit().search(byDate).size(), 0);

    QCOMPARE(AuditLog::actionName(QStringLiteral("signed_in")), QStringLiteral("Signed in"));
    QCOMPARE(AuditLog::actionName(QStringLiteral("something_new")), QStringLiteral("something_new"));
    QVERIFY(AuditLog::actions().contains(QString::fromLatin1(audit::Restored)));
    for (const QString &code : AuditLog::actions())
        QVERIFY2(AuditLog::actionName(code) != code, qPrintable(code));
}

// --- Demo data ---

void TestBackup::demoData()
{
    QVERIFY(DemoData::canLoad(s()));
    DemoData::load(s());
    QVERIFY(!DemoData::canLoad(s()));
    QVERIFY_EXCEPTION_THROWN(DemoData::load(s()), Error);

    const QDate today = localToday(m_clock);
    QCOMPARE(s().ingredients().list().size(), 12);
    QCOMPARE(s().suppliers().list().size(), 5);
    QCOMPARE(s().menu().dishes().size(), 9);
    QCOMPARE(s().sales().daysWithSales(today.addDays(-59), today).size(), 57);
    QVERIFY(!s().sales().hasSales(today));
    // Version 2: rooms, customers, a clerk, the three currencies, and the days' sales from bills.
    QCOMPARE(s().currencies().second().code, QStringLiteral("USD"));
    QCOMPARE(s().currencies().third().code, QStringLiteral("CNY"));
    QCOMPARE(s().rooms().rooms().size(), 3);
    QCOMPARE(s().customers().customers().size(), 4);
    QCOMPARE(s().account().users().size(), 2);
    QVERIFY(s().sales().day(today.addDays(-1)).fromBills);
    QVERIFY(s().bills().bills(today.addDays(-1)).size() > 10);
    for (const Dish &dish : s().menu().dishes()) {
        QVERIFY(dish.priceB > 0);
        QVERIFY(dish.priceC > 0);
    }
    // Bills and customer payments in each of the three currencies.
    bool paid[3] = { false, false, false };
    for (const Bill &b : s().bills().bills(today.addDays(-1))) {
        paid[0] = paid[0] || b.paidNowA > 0;
        paid[1] = paid[1] || b.paidNowB > 0;
        paid[2] = paid[2] || b.paidNowC > 0;
    }
    QVERIFY(paid[0] && paid[1] && paid[2]);
    bool inB = false, inC = false;
    for (const Customer &c : s().customers().customers()) {
        for (const CustomerPayment &p : s().customers().payments(c.id)) {
            inB = inB || p.amountB > 0;
            inC = inC || p.amountC > 0;
        }
    }
    QVERIFY(inB && inC);
    QVERIFY(s().receipts().list().size() > 15);
    QVERIFY(s().payments().list().size() > 10);
    QVERIFY(s().expenses().list().size() >= 8);
    int posted = 0, drafts = 0;
    for (const StockCount &c : s().counts().list())
        c.posted ? ++posted : ++drafts;
    QCOMPARE(posted, 1);
    QCOMPARE(drafts, 1);

    const Dashboard d = s().reports().dashboard();
    QCOMPARE(d.missingSalesDays, QList<QDate>() << today.addDays(-20) << today.addDays(-8));
    QVERIFY(d.month.current > 0 || today.day() == 1);
    QVERIFY(!d.payablesDue.isEmpty());
    QVERIFY(!d.priceRises.isEmpty());
    QCOMPARE(d.draftCounts, 1);
    QCOMPARE(d.overdueCustomers.size(), 1); // Mrs Wang
    QCOMPARE(d.overdueCustomers.first().customer.name, QStringLiteral("Mrs Wang"));

    // Every report runs on it, and the menu engineering finds stars.
    ReportOptions o;
    o.period.from = today.addDays(-59);
    o.period.to = today;
    o.ingredientId = s().ingredients().list().first().id;
    o.supplierId = s().suppliers().list().first().id;
    for (const ReportInfo &info : reportList())
        s().reports().run(info.id, o);
    bool star = false;
    for (const DishFigures &f : s().reports().dishFigures(o.period.from, o.period.to))
        star = star || f.menuClass == MenuClass::Star;
    QVERIFY(star);
    QVERIFY(s().payments().exchangeDifference(o.period.from, o.period.to) != 0);

    // A backup of it passes every check.
    const QString folder = m_dir->filePath(QStringLiteral("usb"));
    QDir().mkpath(folder);
    const BackupCheck c = BackupService::check(s().backup().backupTo(folder));
    QVERIFY2(c.ok, qPrintable(c.problems.join(QLatin1Char('\n'))));
    QCOMPARE(c.salesDays, 57);
}

void TestBackup::demoDataInAnotherCurrency()
{
    QTemporaryDir dir;
    Services euro(dir.path(), m_clock);
    Currency eur;
    for (const Currency &c : commonCurrencies()) {
        if (c.code == QLatin1String("EUR"))
            eur = c;
    }
    createAccount(euro, eur);
    DemoData::load(euro);
    QVERIFY(euro.currencies().find(QStringLiteral("USD")).isValid());
    QCOMPARE(euro.currencies().home().name, QStringLiteral("内货"));
    // NT$ 180 for braised pork rice is about EUR 5.63.
    for (const Dish &d : euro.menu().dishes()) {
        if (d.name == QLatin1String("Braised pork rice"))
            QCOMPARE(d.price, 563LL);
    }
}

void TestBackup::upgradeMakesABackupFirst()
{
    // A version 1 database: opening it in this version copies it before upgrading it.
    QTemporaryDir dir;
    {
        Database db(dir.filePath(QStringLiteral("restaurant.db")));
        migrate(db, 6);
    }
    QString copy;
    {
        Services old(dir.path(), m_clock);
        copy = old.upgradeBackup();
        QVERIFY(QFileInfo(copy).fileName().startsWith(QStringLiteral("restaurant-before-upgrade-")));
        QVERIFY(QFileInfo(copy).fileName().endsWith(QStringLiteral("-schema6.db")));
        QCOMPARE(schemaVersion(old.database()), latestSchemaVersion());
        // Not one of the daily backups, so it is never deleted with them.
        QVERIFY(old.backup().dailyBackups().isEmpty());
    }
    {
        Database saved(copy);
        QCOMPARE(schemaVersion(saved), 6);
    }
    // Opening it again upgrades nothing, so no new copy.
    Services again(dir.path(), m_clock);
    QVERIFY(again.upgradeBackup().isEmpty());
}

QTEST_GUILESS_MAIN(TestBackup)
#include "tst_backup.moc"
