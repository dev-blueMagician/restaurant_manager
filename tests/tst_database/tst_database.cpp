// The database layer and its rules: migrations, transactions, constraints and triggers (NFR-4), settings and
// the audit log (FR-A6).

#include "audit.h"
#include "currencies.h"
#include "db/database.h"
#include "db/migrations.h"
#include "error.h"
#include "services.h"
#include "settings.h"
#include "testsupport.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;
using namespace rm::test;

class TestDatabase : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void freshDatabase();
    void reopen();
    void upgradeKeepsData();
    void refusesNewerVersion();
    void refusesForeignDatabase();
    void refusesNonDatabase();

    void transactions();
    void nestedTransactions();
    void nullAndEmptyText();

    void integerColumnsRejectReals();
    void currencyRules();
    void managerRules();
    void auditLogIsAppendOnly();

    void settings();
    void commonCurrencies();
};

void TestDatabase::initTestCase()
{
    useFastPasswordHashing();
}

void TestDatabase::freshDatabase()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    Services services(dir.path(), clock);
    Database &db = services.database();

    QCOMPARE(schemaVersion(db), latestSchemaVersion());
    QCOMPARE(scalar(db, QStringLiteral("PRAGMA application_id")).toInt(), kApplicationId);
    QCOMPARE(scalar(db, QStringLiteral("PRAGMA foreign_keys")).toInt(), 1);
    for (const char *table : { "settings", "currencies", "users", "audit_log" }) {
        Query query(db, QStringLiteral("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = :name"));
        query.bind(QStringLiteral(":name"), QString::fromLatin1(table));
        query.exec();
        QVERIFY(query.next());
        QVERIFY2(query.int64(0) == 1, table);
    }
    QVERIFY(QFile::exists(dir.filePath(QStringLiteral("restaurant.db"))));
    QCOMPARE(services.databasePath(), dir.filePath(QStringLiteral("restaurant.db")));
    QCOMPARE(services.licenceKeyPath(), dir.filePath(QStringLiteral("licence.key")));
}

void TestDatabase::reopen()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    {
        Services services(dir.path(), clock);
        services.settings().setValue(setting::RestaurantName, QStringLiteral("Kept"));
    }
    Services again(dir.path(), clock);
    QCOMPARE(schemaVersion(again.database()), latestSchemaVersion());
    QCOMPARE(again.settings().restaurantName(), QStringLiteral("Kept"));
}

void TestDatabase::upgradeKeepsData()
{
    // A file made by step 1 (schema version 1) is upgraded in place when a newer version opens it.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    {
        Database old(dir.filePath(QStringLiteral("restaurant.db")));
        migrate(old, 1);
        QCOMPARE(schemaVersion(old), 1);
        execSql(old, QStringLiteral("INSERT INTO settings (key, value) VALUES ('restaurant_name', 'Kept')"));
        execSql(old, QStringLiteral("INSERT INTO currencies (code, name, symbol, decimals, is_home, created_at) "
                                    "VALUES ('TWD', 'New Taiwan dollar', 'NT$', 0, 1, 'now')"));
        QVERIFY_EXCEPTION_THROWN(scalar(old, QStringLiteral("SELECT count(*) FROM ingredients")), DatabaseError);
    }
    FakeClock clock;
    Services services(dir.path(), clock);
    QCOMPARE(schemaVersion(services.database()), latestSchemaVersion());
    QCOMPARE(services.settings().restaurantName(), QStringLiteral("Kept"));
    QCOMPARE(services.currencies().home().code, QStringLiteral("TWD"));
    QCOMPARE(services.lists().items(ListKind::WasteReason).size(), 5);
    QCOMPARE(scalar(services.database(), QStringLiteral("PRAGMA foreign_key_check")).isValid(), false);
    QCOMPARE(scalar(services.database(), QStringLiteral("PRAGMA integrity_check")).toString(), QStringLiteral("ok"));
}

void TestDatabase::refusesNewerVersion()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    {
        Services services(dir.path(), clock);
        execSql(services.database(), QStringLiteral("PRAGMA user_version = %1").arg(latestSchemaVersion() + 1));
    }
    QVERIFY_EXCEPTION_THROWN(Services(dir.path(), clock), Error);
}

void TestDatabase::refusesForeignDatabase()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    {
        Database other(dir.filePath(QStringLiteral("restaurant.db")));
        execSql(other, QStringLiteral("CREATE TABLE something_else (x INTEGER)"));
    }
    FakeClock clock;
    QVERIFY_EXCEPTION_THROWN(Services(dir.path(), clock), Error);

    // A file with a version but another program's application id is refused too.
    QTemporaryDir dir2;
    {
        Database other(dir2.filePath(QStringLiteral("restaurant.db")));
        execSql(other, QStringLiteral("CREATE TABLE something_else (x INTEGER)"));
        execSql(other, QStringLiteral("PRAGMA user_version = 1"));
    }
    QVERIFY_EXCEPTION_THROWN(Services(dir2.path(), clock), Error);
}

void TestDatabase::refusesNonDatabase()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile file(dir.filePath(QStringLiteral("restaurant.db")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(4096, 'x'));
    file.close();
    FakeClock clock;
    QVERIFY_EXCEPTION_THROWN(Services(dir.path(), clock), Error);
}

void TestDatabase::transactions()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    Services services(dir.path(), clock);
    Database &db = services.database();

    {
        Transaction transaction(db);
        services.settings().setValue(setting::RestaurantName, QStringLiteral("Rolled back"));
        QVERIFY(db.inTransaction());
    }
    QVERIFY(!db.inTransaction());
    QCOMPARE(services.settings().restaurantName(), QString());

    {
        Transaction transaction(db);
        services.settings().setValue(setting::RestaurantName, QStringLiteral("Committed"));
        transaction.commit();
    }
    QCOMPARE(services.settings().restaurantName(), QStringLiteral("Committed"));

    // A failure in the middle undoes the whole change.
    try {
        Transaction transaction(db);
        services.settings().setValue(setting::RestaurantName, QStringLiteral("Half done"));
        execSql(db, QStringLiteral("INSERT INTO users (id) VALUES (2)"));
        transaction.commit();
        QFAIL("The insert should have failed");
    } catch (const DatabaseError &) {
    }
    QCOMPARE(services.settings().restaurantName(), QStringLiteral("Committed"));
}

void TestDatabase::nestedTransactions()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    Services services(dir.path(), clock);
    Database &db = services.database();
    Settings &settings = services.settings();

    {
        Transaction outer(db);
        settings.setValue(setting::RestaurantName, QStringLiteral("Outer"));
        {
            Transaction inner(db);
            settings.setValue(setting::RestaurantAddress, QStringLiteral("Inner, undone"));
        }
        QCOMPARE(settings.restaurantAddress(), QString());
        {
            Transaction inner(db);
            settings.setValue(setting::RestaurantAddress, QStringLiteral("Inner, kept"));
            inner.commit();
        }
        outer.commit();
    }
    QCOMPARE(settings.restaurantName(), QStringLiteral("Outer"));
    QCOMPARE(settings.restaurantAddress(), QStringLiteral("Inner, kept"));

    {
        Transaction outer(db);
        settings.setValue(setting::RestaurantName, QStringLiteral("Outer 2"));
        Transaction inner(db);
        settings.setValue(setting::RestaurantAddress, QStringLiteral("Inner 2"));
        inner.commit();
        // The outer transaction isn't committed, so the inner one is undone with it.
    }
    QCOMPARE(settings.restaurantName(), QStringLiteral("Outer"));
    QCOMPARE(settings.restaurantAddress(), QStringLiteral("Inner, kept"));
}

void TestDatabase::nullAndEmptyText()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    Services services(dir.path(), clock);
    Database &db = services.database();

    // A null QString is stored as empty text, so NOT NULL text columns accept it.
    Query insert(db, QStringLiteral("INSERT INTO settings (key, value) VALUES ('empty', :value)"));
    insert.bind(QStringLiteral(":value"), QString());
    insert.exec();
    QCOMPARE(scalar(db, QStringLiteral("SELECT typeof(value) || ':' || value FROM settings WHERE key = 'empty'"))
                 .toString(),
             QStringLiteral("text:"));

    // nullText() and nullInteger() store NULL.
    Query audit(db, QStringLiteral("INSERT INTO audit_log (at, action, entity, entity_id) "
                                   "VALUES ('now', 'test', :entity, :entity_id)"));
    audit.bind(QStringLiteral(":entity"), nullText());
    audit.bind(QStringLiteral(":entity_id"), nullInteger());
    audit.exec();
    QCOMPARE(scalar(db, QStringLiteral("SELECT count(*) FROM audit_log WHERE entity IS NULL AND entity_id IS NULL"))
                 .toInt(),
             1);
}

void TestDatabase::integerColumnsRejectReals()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    Services services(dir.path(), clock);
    QVERIFY_EXCEPTION_THROWN(
        execSql(services.database(), QStringLiteral("INSERT INTO currencies (code, name, symbol, decimals, created_at) "
                                                    "VALUES ('USD', 'US dollar', '$', 2.5, 'now')")),
        DatabaseError);
    QVERIFY_EXCEPTION_THROWN(
        execSql(services.database(), QStringLiteral("INSERT INTO currencies (code, name, symbol, decimals, created_at) "
                                                    "VALUES ('USD', 'US dollar', '$', 'two', 'now')")),
        DatabaseError);
}

void TestDatabase::currencyRules()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    Services services(dir.path(), clock);
    Database &db = services.database();

    const QString insert = QStringLiteral("INSERT INTO currencies (code, name, symbol, decimals, is_home, created_at) "
                                          "VALUES ('%1', 'Name', 'S', %2, %3, 'now')");
    execSql(db, insert.arg(QStringLiteral("TWD")).arg(0).arg(1));
    execSql(db, insert.arg(QStringLiteral("USD")).arg(2).arg(0));
    QVERIFY_EXCEPTION_THROWN(execSql(db, insert.arg(QStringLiteral("EUR")).arg(2).arg(1)), DatabaseError); // 2nd home
    QVERIFY_EXCEPTION_THROWN(execSql(db, insert.arg(QStringLiteral("eur")).arg(2).arg(0)), DatabaseError); // case
    QVERIFY_EXCEPTION_THROWN(execSql(db, insert.arg(QStringLiteral("EURO")).arg(2).arg(0)), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, insert.arg(QStringLiteral("EUR")).arg(4).arg(0)), DatabaseError); // decimals
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE currencies SET active = 0 WHERE code = 'TWD'")),
                             DatabaseError);
    execSql(db, QStringLiteral("UPDATE currencies SET active = 0 WHERE code = 'USD'"));

    QVERIFY(services.currencies().hasHome());
    QCOMPARE(services.currencies().home().code, QStringLiteral("TWD"));
    QCOMPARE(services.currencies().find(QStringLiteral("usd")).decimals, 2);
    QVERIFY(!services.currencies().find(QStringLiteral("XYZ")).isValid());
}

void TestDatabase::managerRules()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    Services services(dir.path(), clock);
    Database &db = services.database();

    const QString insert = QStringLiteral("INSERT INTO users (username, role, password_hash, created_at, "
                                          "password_changed_at) VALUES ('%1', '%2', '%3', 'now', 'now')");
    QVERIFY_EXCEPTION_THROWN(execSql(db, insert.arg(QString(), QStringLiteral("admin"), QStringLiteral("$argon2id$x"))),
                             DatabaseError); // empty username
    QVERIFY_EXCEPTION_THROWN(execSql(db, insert.arg(QStringLiteral("x"), QStringLiteral("admin"), QStringLiteral("plain"))),
                             DatabaseError); // not a hash
    QVERIFY_EXCEPTION_THROWN(execSql(db, insert.arg(QStringLiteral("x"), QStringLiteral("boss"), QStringLiteral("$argon2id$x"))),
                             DatabaseError); // no such role
    execSql(db, insert.arg(QStringLiteral("mary"), QStringLiteral("admin"), QStringLiteral("$argon2id$x")));
    execSql(db, insert.arg(QStringLiteral("john"), QStringLiteral("clerk"), QStringLiteral("$argon2id$x")));
    QVERIFY_EXCEPTION_THROWN(execSql(db, insert.arg(QStringLiteral("MARY"), QStringLiteral("clerk"), QStringLiteral("$argon2id$x"))),
                             DatabaseError); // usernames are unique, ignoring case
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("DELETE FROM users")), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE users SET failed_count = -1")), DatabaseError);
    // There is always an active admin.
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE users SET role = 'clerk' WHERE username = 'mary'")),
                             DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE users SET active = 0 WHERE username = 'mary'")),
                             DatabaseError);
    execSql(db, QStringLiteral("UPDATE users SET active = 0 WHERE username = 'john'"));
}

void TestDatabase::auditLogIsAppendOnly()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    Services services(dir.path(), clock);
    services.audit().record(audit::Locked);
    clock.advance(60);
    services.audit().record(audit::SettingsChanged, QStringLiteral("details"), QStringLiteral("thing"), 42);

    const QList<AuditLog::Entry> entries = services.audit().recent(10);
    QCOMPARE(entries.size(), 2);
    QCOMPARE(entries.at(0).action, QString::fromLatin1(audit::SettingsChanged));
    QCOMPARE(entries.at(0).details, QStringLiteral("details"));
    QCOMPARE(entries.at(0).entity, QStringLiteral("thing"));
    QCOMPARE(entries.at(0).entityId, qint64(42));
    QCOMPARE(entries.at(0).at, clock.nowUtc());
    QCOMPARE(entries.at(1).action, QString::fromLatin1(audit::Locked));
    QVERIFY(entries.at(1).entity.isEmpty());

    QVERIFY_EXCEPTION_THROWN(execSql(services.database(), QStringLiteral("UPDATE audit_log SET details = 'changed'")),
                             DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(services.database(), QStringLiteral("DELETE FROM audit_log")), DatabaseError);
    QCOMPARE(services.audit().recent(10).size(), 2);
}

void TestDatabase::settings()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    FakeClock clock;
    Services services(dir.path(), clock);
    Settings &settings = services.settings();

    QCOMPARE(settings.idleLockMinutes(), Settings::kDefaultIdleLockMinutes);
    settings.setIdleLockMinutes(5);
    QCOMPARE(settings.idleLockMinutes(), 5);
    QVERIFY_EXCEPTION_THROWN(settings.setIdleLockMinutes(0), Error);
    QVERIFY_EXCEPTION_THROWN(settings.setIdleLockMinutes(61), Error);
    settings.setIdleLockMinutes(60);
    QCOMPARE(settings.idleLockMinutes(), 60);

    // A damaged value falls back to the default.
    settings.setValue(setting::IdleLockMinutes, QStringLiteral("lots"));
    QCOMPARE(settings.idleLockMinutes(), Settings::kDefaultIdleLockMinutes);
    settings.setIdleLockMinutes(60);

    settings.setRestaurantDetails(QStringLiteral("  Golden Dragon  "), QStringLiteral(" 1 Main St\nTaipei "));
    QCOMPARE(settings.restaurantName(), QStringLiteral("Golden Dragon"));
    QCOMPARE(settings.restaurantAddress(), QStringLiteral("1 Main St\nTaipei"));
    QVERIFY_EXCEPTION_THROWN(settings.setRestaurantDetails(QStringLiteral("   "), QString()), Error);
    QVERIFY_EXCEPTION_THROWN(settings.setRestaurantDetails(QString(101, QLatin1Char('x')), QString()), Error);

    // Each real change is audited; saving the same values again isn't.
    const int before = services.audit().recent(100).size();
    settings.setRestaurantDetails(QStringLiteral("Golden Dragon"), QStringLiteral("1 Main St\nTaipei"));
    settings.setIdleLockMinutes(60);
    QCOMPARE(services.audit().recent(100).size(), before);
    QCOMPARE(before, 4); // 5 minutes, 60 minutes, 60 minutes again after the damaged value, restaurant details
    QCOMPARE(services.audit().recent(1).at(0).action, QString::fromLatin1(audit::SettingsChanged));
}

void TestDatabase::commonCurrencies()
{
    const QList<Currency> list = rm::commonCurrencies();
    QVERIFY(list.size() >= 10);
    QCOMPARE(list.first().code, QStringLiteral("TWD"));
    QCOMPARE(list.first().decimals, 0);
    for (Currency c : list) {
        const QString code = c.code;
        validateCurrency(&c); // every built-in currency passes the same checks as a typed one
        QCOMPARE(c.code, code);
    }
}

QTEST_GUILESS_MAIN(TestDatabase)
#include "tst_database.moc"
