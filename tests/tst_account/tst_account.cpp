// The manager account (section 3): first run, signing in and the wait after failures, changing the password
// and username, and the forgotten-password reset.

#include "account.h"
#include "audit.h"
#include "currencies.h"
#include "db/database.h"
#include "db/migrations.h"
#include "licence/crypto.h"
#include "error.h"
#include "licence/licence.h"
#include "services.h"
#include "settings.h"
#include "testsupport.h"

#include <QScopedPointer>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;
using namespace rm::test;

namespace {

const QString kUser = QStringLiteral("manager");
const QString kPassword = QStringLiteral("dumplings 42");

AccountService::NewAccount newAccount()
{
    AccountService::NewAccount account;
    account.restaurantName = QStringLiteral("Golden Dragon");
    account.homeCurrency = commonCurrencies().first();
    account.username = kUser;
    account.password = kPassword;
    account.passwordAgain = kPassword;
    return account;
}

} // namespace

class TestAccount : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void firstRun();
    void firstRunRules_data();
    void firstRunRules();
    void signIn();
    void waitSchedule();
    void throttle();
    void throttleSurvivesRestart();
    void throttleClockPutBack();
    void unlockSharesThrottle();
    void changePassword();
    void changeUsername();
    void resetPassword();
    void resetRequestReplaced();
    void resetOnlyOnThisPc();
    void auditNeverHoldsSecrets();
    void users();
    void throttlePerUser();
    void upgradeMakesManagerAnAdmin();
    void clerkAccess();

private:
    AccountService &account() { return m_services->account(); }
    void createAccount() { account().createAccount(newAccount()); }

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
};

void TestAccount::initTestCase()
{
    useFastPasswordHashing();
}

void TestAccount::init()
{
    m_dir.reset(new QTemporaryDir);
    QVERIFY(m_dir->isValid());
    m_clock = FakeClock();
    m_services.reset(new Services(m_dir->path(), m_clock));
}

void TestAccount::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

void TestAccount::firstRun()
{
    QVERIFY(!account().hasAccount());
    QVERIFY(!account().isSignedIn());
    QCOMPARE(account().username(), QString());
    createAccount();
    QVERIFY(account().hasAccount());
    // The first user is an admin, and is signed in.
    QCOMPARE(account().username(), kUser);
    QVERIFY(account().isAdmin());
    QCOMPARE(m_services->settings().restaurantName(), QStringLiteral("Golden Dragon"));
    QCOMPARE(m_services->currencies().home().code, QStringLiteral("TWD"));
    QCOMPARE(m_services->audit().recent(1).at(0).action, QString::fromLatin1(audit::FirstRun));

    // Only once.
    QVERIFY_EXCEPTION_THROWN(createAccount(), Error);
}

void TestAccount::firstRunRules_data()
{
    QTest::addColumn<QString>("restaurant");
    QTest::addColumn<QString>("currencyCode");
    QTest::addColumn<QString>("username");
    QTest::addColumn<QString>("password");
    QTest::addColumn<QString>("again");

    QTest::newRow("no restaurant") << "  " << "TWD" << "manager" << "dumplings 42" << "dumplings 42";
    QTest::newRow("bad currency") << "Golden Dragon" << "TW" << "manager" << "dumplings 42" << "dumplings 42";
    QTest::newRow("no username") << "Golden Dragon" << "TWD" << "  " << "dumplings 42" << "dumplings 42";
    QTest::newRow("short password") << "Golden Dragon" << "TWD" << "manager" << "1234567" << "1234567";
    QTest::newRow("different") << "Golden Dragon" << "TWD" << "manager" << "dumplings 42" << "dumplings 43";
    QTest::newRow("same as username") << "Golden Dragon" << "TWD" << "longusername" << "LongUserName"
                                      << "LongUserName";
}

void TestAccount::firstRunRules()
{
    QFETCH(QString, restaurant);
    QFETCH(QString, currencyCode);
    QFETCH(QString, username);
    QFETCH(QString, password);
    QFETCH(QString, again);

    AccountService::NewAccount input = newAccount();
    input.restaurantName = restaurant;
    input.homeCurrency.code = currencyCode;
    input.username = username;
    input.password = password;
    input.passwordAgain = again;
    QVERIFY_EXCEPTION_THROWN(account().createAccount(input), Error);
    // Nothing was saved.
    QVERIFY(!account().hasAccount());
    QVERIFY(!m_services->currencies().hasHome());
    QCOMPARE(m_services->settings().restaurantName(), QString());
}

void TestAccount::signIn()
{
    createAccount();
    int wait = -1;
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::Ok);
    QCOMPARE(wait, 0);
    QCOMPARE(account().signIn(QStringLiteral("  MANAGER "), kPassword, &wait), AccountService::Result::Ok);
    QCOMPARE(account().signIn(kUser, QStringLiteral("dumplings 43"), &wait), AccountService::Result::Wrong);
    QCOMPARE(account().signIn(QStringLiteral("someone"), kPassword, &wait), AccountService::Result::Wrong);
    QCOMPARE(account().signIn(kUser, kPassword.toUpper(), &wait), AccountService::Result::Wrong);
    QCOMPARE(m_services->audit().recent(1).at(0).action, QString::fromLatin1(audit::SignInFailed));
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::Ok);
    QCOMPARE(m_services->audit().recent(1).at(0).action, QString::fromLatin1(audit::SignedIn));
}

void TestAccount::waitSchedule()
{
    QCOMPARE(AccountService::waitSecondsAfter(0), 0);
    QCOMPARE(AccountService::waitSecondsAfter(4), 0);
    QCOMPARE(AccountService::waitSecondsAfter(5), 30);
    QCOMPARE(AccountService::waitSecondsAfter(6), 60);
    QCOMPARE(AccountService::waitSecondsAfter(7), 120);
    QCOMPARE(AccountService::waitSecondsAfter(8), 240);
    QCOMPARE(AccountService::waitSecondsAfter(9), 480);
    QCOMPARE(AccountService::waitSecondsAfter(10), 900);
    QCOMPARE(AccountService::waitSecondsAfter(11), 900);
    QCOMPARE(AccountService::waitSecondsAfter(1000), 900);
}

void TestAccount::throttle()
{
    createAccount();
    int wait = -1;
    for (int i = 1; i <= 4; ++i) {
        QCOMPARE(account().signIn(kUser, QStringLiteral("wrong"), &wait), AccountService::Result::Wrong);
        QCOMPARE(wait, 0);
    }
    QCOMPARE(account().secondsToWait(), 0);

    // The 5th failure in a row starts a 30-second wait.
    QCOMPARE(account().signIn(kUser, QStringLiteral("wrong"), &wait), AccountService::Result::Wrong);
    QCOMPARE(wait, 30);
    QCOMPARE(account().secondsToWait(), 30);

    // While waiting, even the right password is refused without being checked.
    m_clock.advance(10);
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::MustWait);
    QCOMPARE(wait, 20);

    // Each further failure doubles the wait.
    m_clock.advance(20);
    QCOMPARE(account().signIn(kUser, QStringLiteral("wrong"), &wait), AccountService::Result::Wrong);
    QCOMPARE(wait, 60);
    m_clock.advance(60);
    QCOMPARE(account().signIn(kUser, QStringLiteral("wrong"), &wait), AccountService::Result::Wrong);
    QCOMPARE(wait, 120);

    // After the wait, the right password works and clears the count.
    m_clock.advance(120);
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::Ok);
    QCOMPARE(account().secondsToWait(), 0);
    QCOMPARE(account().signIn(kUser, QStringLiteral("wrong"), &wait), AccountService::Result::Wrong);
    QCOMPARE(wait, 0);
}

void TestAccount::throttleSurvivesRestart()
{
    createAccount();
    int wait = 0;
    for (int i = 0; i < 5; ++i)
        account().signIn(kUser, QStringLiteral("wrong"), &wait);
    m_clock.advance(30);
    QCOMPARE(account().signIn(kUser, QStringLiteral("wrong"), &wait), AccountService::Result::Wrong);
    QCOMPARE(wait, 60);

    // Closing and opening the app keeps the count and the wait.
    m_services.reset(new Services(m_dir->path(), m_clock));
    QCOMPARE(account().secondsToWait(kUser), 60);
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::MustWait);
    m_clock.advance(60);
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::Ok);
}

void TestAccount::throttleClockPutBack()
{
    createAccount();
    int wait = 0;
    for (int i = 0; i < 5; ++i)
        account().signIn(kUser, QStringLiteral("wrong"), &wait);
    QCOMPARE(wait, 30);

    // Putting the clock back an hour doesn't make the wait last an hour; it starts again from now.
    m_clock.advance(-3600);
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::MustWait);
    QCOMPARE(wait, 30);
    m_clock.advance(30);
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::Ok);
}

void TestAccount::unlockSharesThrottle()
{
    createAccount();
    int wait = 0;
    QCOMPARE(account().unlock(kPassword, &wait), AccountService::Result::Ok);
    QCOMPARE(m_services->audit().recent(1).at(0).action, QString::fromLatin1(audit::Unlocked));
    for (int i = 0; i < 3; ++i)
        QCOMPARE(account().unlock(QStringLiteral("wrong"), &wait), AccountService::Result::Wrong);
    for (int i = 0; i < 2; ++i)
        QCOMPARE(account().signIn(kUser, QStringLiteral("wrong"), &wait), AccountService::Result::Wrong);
    QCOMPARE(wait, 30);
    QCOMPARE(account().unlock(kPassword, &wait), AccountService::Result::MustWait);
}

void TestAccount::changePassword()
{
    createAccount();
    const QString newPassword = QStringLiteral("spring rolls 7");
    QVERIFY_EXCEPTION_THROWN(account().changePassword(QStringLiteral("wrong"), newPassword, newPassword), Error);
    QVERIFY_EXCEPTION_THROWN(account().changePassword(kPassword, QStringLiteral("short"), QStringLiteral("short")),
                             Error);
    QVERIFY_EXCEPTION_THROWN(account().changePassword(kPassword, newPassword, QStringLiteral("spring rolls 8")),
                             Error);
    QVERIFY_EXCEPTION_THROWN(account().changePassword(kPassword, kPassword, kPassword), Error);
    QVERIFY_EXCEPTION_THROWN(account().changePassword(kPassword, QStringLiteral("MANAGER"), QStringLiteral("MANAGER")),
                             Error);

    account().changePassword(kPassword, newPassword, newPassword);
    int wait = 0;
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::Wrong);
    QCOMPARE(account().signIn(kUser, newPassword, &wait), AccountService::Result::Ok);
    QVERIFY(!m_services->audit().recent(10).isEmpty());
    bool logged = false;
    for (const AuditLog::Entry &entry : m_services->audit().recent(10))
        logged |= entry.action == QLatin1String(audit::PasswordChanged);
    QVERIFY(logged);
}

void TestAccount::changeUsername()
{
    createAccount();
    QVERIFY_EXCEPTION_THROWN(account().changeUsername(QStringLiteral("wrong"), QStringLiteral("chef")), Error);
    QVERIFY_EXCEPTION_THROWN(account().changeUsername(kPassword, QStringLiteral("   ")), Error);
    QVERIFY_EXCEPTION_THROWN(account().changeUsername(kPassword, kPassword.toUpper()), Error);
    account().changeUsername(kPassword, QStringLiteral("  chef  "));
    QCOMPARE(account().username(), QStringLiteral("chef"));
    QCOMPARE(m_services->audit().recent(1).at(0).action, QString::fromLatin1(audit::UsernameChanged));
    int wait = 0;
    QCOMPARE(account().signIn(QStringLiteral("chef"), kPassword, &wait), AccountService::Result::Ok);
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::Wrong);
}

void TestAccount::resetPassword()
{
    createAccount();
    const QString machine = testMachineCode();
    QCOMPARE(account().pendingResetRequest(kUser, machine), QString());

    const QString request = account().newResetRequest(kUser, machine);
    QCOMPARE(request.size(), licence::kResetRequestLength);
    QCOMPARE(account().pendingResetRequest(kUser, machine), request); // shown again if the dialog is reopened

    // Some failures, so we can see the reset clears the wait too.
    int wait = 0;
    for (int i = 0; i < 5; ++i)
        account().signIn(kUser, QStringLiteral("wrong"), &wait);
    QVERIFY(account().secondsToWait() > 0);

    const QString code = licence::issueResetCode(request, testSecretKey());
    const QString newPassword = QStringLiteral("spring rolls 7");
    QVERIFY_EXCEPTION_THROWN(account().resetPassword(kUser, machine, testPublicKey(), code, QStringLiteral("short"),
                                                     QStringLiteral("short")),
                             Error);
    QVERIFY_EXCEPTION_THROWN(account().resetPassword(kUser, machine, testPublicKey(), QStringLiteral("not a code"), newPassword,
                                                     newPassword),
                             Error);
    QVERIFY_EXCEPTION_THROWN(account().resetPassword(kUser, machine, QByteArray(), code, newPassword, newPassword), Error);

    account().resetPassword(kUser, machine, testPublicKey(), code, newPassword, newPassword);
    QCOMPARE(account().secondsToWait(), 0);
    QCOMPARE(account().signIn(kUser, newPassword, &wait), AccountService::Result::Ok);
    QCOMPARE(account().pendingResetRequest(kUser, machine), QString());

    // A reset code works only once.
    QVERIFY_EXCEPTION_THROWN(account().resetPassword(kUser, machine, testPublicKey(), code, QStringLiteral("third password"),
                                                     QStringLiteral("third password")),
                             Error);
}

void TestAccount::resetRequestReplaced()
{
    createAccount();
    const QString machine = testMachineCode();
    const QString first = account().newResetRequest(kUser, machine);
    const QString firstCode = licence::issueResetCode(first, testSecretKey());
    const QString second = account().newResetRequest(kUser, machine);
    QVERIFY(first != second);

    // The code for the first request stopped working when the second was made.
    const QString newPassword = QStringLiteral("spring rolls 7");
    QVERIFY_EXCEPTION_THROWN(account().resetPassword(kUser, machine, testPublicKey(), firstCode, newPassword, newPassword),
                             Error);
    account().resetPassword(kUser, machine, testPublicKey(), licence::issueResetCode(second, testSecretKey()), newPassword,
                            newPassword);
}

void TestAccount::resetOnlyOnThisPc()
{
    createAccount();
    const QString request = account().newResetRequest(kUser, testMachineCode());
    const QString code = licence::issueResetCode(request, testSecretKey());
    // The same data on another PC (a restored backup, say) has another machine code, so the code doesn't work.
    const QString newPassword = QStringLiteral("spring rolls 7");
    QVERIFY_EXCEPTION_THROWN(
        account().resetPassword(kUser, otherMachineCode(), testPublicKey(), code, newPassword, newPassword), Error);
}

void TestAccount::auditNeverHoldsSecrets()
{
    createAccount();
    const QString machine = testMachineCode();
    const QString newPassword = QStringLiteral("spring rolls 7");
    int wait = 0;
    account().signIn(kUser, kPassword, &wait);
    account().signIn(kPassword, kUser, &wait); // the password typed in the username box
    account().changePassword(kPassword, newPassword, newPassword);
    const QString request = account().newResetRequest(kUser, machine);
    const QString code = licence::issueResetCode(request, testSecretKey());
    const QString thirdPassword = QStringLiteral("third password");
    account().resetPassword(kUser, machine, testPublicKey(), code, thirdPassword, thirdPassword);

    Query query(m_services->database(), QStringLiteral("SELECT action || ' ' || details FROM audit_log"));
    query.exec();
    int rows = 0;
    while (query.next()) {
        const QString text = query.text(0);
        ++rows;
        for (const QString &secret : { kPassword, newPassword, thirdPassword, request, code, machine }) {
            QVERIFY2(!text.contains(secret, Qt::CaseInsensitive), qPrintable(text));
        }
    }
    QVERIFY(rows >= 6);
}

// --- Version 2: users and roles (section 15.2) ---

void TestAccount::users()
{
    createAccount();
    // Admins manage users.
    const qint64 mary = account().addUser(QStringLiteral("mary"), Role::Clerk, QStringLiteral("noodles 123"),
                                          QStringLiteral("noodles 123"));
    QVERIFY_EXCEPTION_THROWN(account().addUser(QStringLiteral("MARY"), Role::Clerk, QStringLiteral("noodles 123"),
                                               QStringLiteral("noodles 123")),
                             Error); // usernames are unique, ignoring case
    QVERIFY_EXCEPTION_THROWN(account().addUser(QStringLiteral("john"), Role::Clerk, QStringLiteral("short"),
                                               QStringLiteral("short")),
                             Error); // the password rules of FR-A1
    const qint64 boss = account().addUser(QStringLiteral("boss"), Role::Admin, QStringLiteral("dim sum 456"),
                                          QStringLiteral("dim sum 456"));
    QList<User> list = account().users();
    QCOMPARE(list.size(), 3);
    QCOMPARE(list.at(0).username, QStringLiteral("boss")); // admins first
    QCOMPARE(list.at(2).username, QStringLiteral("mary"));
    QCOMPARE(list.at(2).role, Role::Clerk);
    QCOMPARE(roleName(Role::Clerk), QStringLiteral("Clerk"));

    // A clerk signs in, and can't manage users.
    account().signOut();
    QVERIFY(!account().isSignedIn());
    int wait = 0;
    QCOMPARE(account().signIn(QStringLiteral("Mary"), QStringLiteral("noodles 123"), &wait), AccountService::Result::Ok);
    QCOMPARE(account().username(), QStringLiteral("mary"));
    QVERIFY(!account().isAdmin());
    QVERIFY_EXCEPTION_THROWN(account().addUser(QStringLiteral("x"), Role::Admin, QStringLiteral("password 1"),
                                               QStringLiteral("password 1")),
                             Error);
    QVERIFY_EXCEPTION_THROWN(account().setRole(mary, Role::Admin), Error);
    // Clerks change their own password.
    account().changePassword(QStringLiteral("noodles 123"), QStringLiteral("noodles 789"), QStringLiteral("noodles 789"));
    // FR-U5: the audit log says who.
    QCOMPARE(m_services->audit().recent(1).first().username, QStringLiteral("mary"));
    // FR-U6: a clerk can't use the reset code; an admin sets their password.
    QVERIFY_EXCEPTION_THROWN(account().newResetRequest(QStringLiteral("mary"), testMachineCode()), Error);
    account().signOut();

    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::Ok);
    account().setUserPassword(mary, QStringLiteral("rice bowl 1"), QStringLiteral("rice bowl 1"));
    // There is always an active admin.
    account().setRole(boss, Role::Clerk);
    QVERIFY_EXCEPTION_THROWN(account().setRole(account().currentUser().id, Role::Clerk), Error);
    QVERIFY_EXCEPTION_THROWN(account().setUserActive(account().currentUser().id, false), Error);
    account().setRole(boss, Role::Admin);
    account().setUserActive(mary, false);
    QVERIFY(!account().user(mary).active);
    QCOMPARE(account().users(false).size(), 2);

    // A deactivated user can't sign in.
    account().signOut();
    QCOMPARE(account().signIn(QStringLiteral("mary"), QStringLiteral("rice bowl 1"), &wait),
             AccountService::Result::Wrong);
    QCOMPARE(account().signIn(QStringLiteral("nobody"), QStringLiteral("rice bowl 1"), &wait),
             AccountService::Result::Wrong);
}

void TestAccount::throttlePerUser()
{
    createAccount();
    account().addUser(QStringLiteral("mary"), Role::Clerk, QStringLiteral("noodles 123"), QStringLiteral("noodles 123"));
    account().signOut();
    int wait = 0;
    for (int i = 0; i < 5; ++i)
        account().signIn(QStringLiteral("mary"), QStringLiteral("wrong"), &wait);
    QCOMPARE(wait, 30);
    QCOMPARE(account().secondsToWait(QStringLiteral("mary")), 30);
    // Mary's mistakes don't lock out anyone else.
    QCOMPARE(account().secondsToWait(kUser), 0);
    QCOMPARE(account().signIn(kUser, kPassword, &wait), AccountService::Result::Ok);
}

void TestAccount::clerkAccess()
{
    createAccount();
    // Until an admin chooses, clerks have the bills and customers pages and nothing else.
    QCOMPARE(account().clerkAccess(), QStringList() << QStringLiteral("sales") << QStringLiteral("customers"));
    QVERIFY(account().may(QStringLiteral("reports"))); // an admin may use everything
    account().addUser(QStringLiteral("mary"), Role::Clerk, QStringLiteral("noodles 123"), QStringLiteral("noodles 123"));

    // An admin chooses; unknown codes are left out, and the order is the navigation's.
    account().setClerkAccess(QStringList() << QStringLiteral("change_prices") << QStringLiteral("reports")
                                           << QStringLiteral("sales") << QStringLiteral("settings"));
    QCOMPARE(account().clerkAccess(), QStringList() << QStringLiteral("sales") << QStringLiteral("reports")
                                                    << QStringLiteral("change_prices"));
    QCOMPARE(m_services->audit().recent(1).first().action, QString::fromLatin1(audit::UserChanged));
    // At least one page.
    QVERIFY_EXCEPTION_THROWN(account().setClerkAccess(QStringList() << QStringLiteral("change_prices")), Error);

    account().signOut();
    int wait = 0;
    QCOMPARE(account().signIn(QStringLiteral("mary"), QStringLiteral("noodles 123"), &wait), AccountService::Result::Ok);
    QVERIFY(account().may(QStringLiteral("reports")));
    QVERIFY(account().may(QStringLiteral("change_prices")));
    QVERIFY(!account().may(QStringLiteral("customers")));
    QVERIFY(!account().may(QStringLiteral("finance")));
    // Only an admin chooses.
    QVERIFY_EXCEPTION_THROWN(account().setClerkAccess(QStringList() << QStringLiteral("finance")), Error);
    account().signOut();
    QVERIFY(!account().may(QStringLiteral("sales"))); // no one signed in
}

void TestAccount::upgradeMakesManagerAnAdmin()
{
    // A version 1 database with its one manager account.
    QTemporaryDir dir;
    {
        Database db(dir.filePath(QStringLiteral("restaurant.db")));
        migrate(db, 6);
        execSql(db, QStringLiteral("INSERT INTO manager (id, username, password_hash, created_at, password_changed_at) "
                                   "VALUES (1, 'chef', '") + crypto::hashPassword(kPassword)
                        + QStringLiteral("', 'now', 'now')"));
    }
    FakeClock clock;
    Services services(dir.path(), clock);
    QCOMPARE(services.account().users().size(), 1);
    QCOMPARE(services.account().users().first().role, Role::Admin);
    int wait = 0;
    QCOMPARE(services.account().signIn(QStringLiteral("chef"), kPassword, &wait), AccountService::Result::Ok);
    QVERIFY(services.account().isAdmin());
}

QTEST_GUILESS_MAIN(TestAccount)
#include "tst_account.moc"
