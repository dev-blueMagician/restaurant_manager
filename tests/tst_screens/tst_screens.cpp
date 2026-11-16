// Opens every screen and drives the main paths through them (NFR-9). Runs on Qt's offscreen platform.

#include "accountdialogs.h"
#include "activationdialog.h"
#include "audit.h"
#include "currencies.h"
#include "firstrundialog.h"
#include "keygenwindow.h"
#include "licence/crypto.h"
#include "licence/issuelog.h"
#include "licence/licence.h"
#include "licence/machinecode.h"
#include "licence/vendorkeyfile.h"
#include "lockscreen.h"
#include "mainwindow.h"
#include "resetpassworddialog.h"
#include "services.h"
#include "settingspage.h"
#include "signindialog.h"
#include "startup.h"
#include "testsupport.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScopedPointer>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using namespace rm;
using namespace rm::test;

namespace {

const QString kUser = QStringLiteral("manager");
const QString kPassword = QStringLiteral("dumplings 42");

template <typename T>
T *find(QObject *parent, const char *name)
{
    T *child = parent->findChild<T *>(QString::fromLatin1(name));
    if (!child)
        qWarning("No child named %s", name);
    return child;
}

bool isShown(QWidget *widget)
{
    return widget && !widget->isHidden();
}

QString lastAuditAction(Services &services)
{
    const QList<AuditLog::Entry> entries = services.audit().recent(1);
    return entries.isEmpty() ? QString() : entries.first().action;
}

} // namespace

class TestScreens : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void activation();
    void activationRejectsWrongKey();
    void activationWithoutVendorKey();
    void checkLicence();
    void firstRun();
    void signIn();
    void signInWait();
    void resetPassword();
    void mainWindow();
    void settingsPage();
    void changePasswordDialog();
    void changeUsernameDialog();
    void idleLock();
    void idleLockTimesOut();
    void idleLockCoversDialogs();
    void keygenWindow();

private:
    void createAccount();

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
};

void TestScreens::initTestCase()
{
    useFastPasswordHashing();
}

void TestScreens::init()
{
    m_dir.reset(new QTemporaryDir);
    QVERIFY(m_dir->isValid());
    m_clock = FakeClock();
    m_services.reset(new Services(m_dir->path(), m_clock));
}

void TestScreens::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

void TestScreens::createAccount()
{
    AccountService::NewAccount account;
    account.restaurantName = QStringLiteral("Golden Dragon");
    account.homeCurrency = commonCurrencies().first();
    account.username = kUser;
    account.password = kPassword;
    account.passwordAgain = kPassword;
    m_services->account().createAccount(account);
}

void TestScreens::activation()
{
    ActivationDialog dialog(*m_services, testMachineCode(), testPublicKey(), QString());
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    QCOMPARE(find<QLineEdit>(&dialog, "machineCode")->text(), MachineCode::format(testMachineCode()));
    QVERIFY(!dialog.findChild<QLabel *>(QStringLiteral("problem")));

    const QString key = licence::issueLicenceKey(testMachineCode(), testSecretKey());
    find<QPlainTextEdit>(&dialog, "licenceKey")->setPlainText(key.toLower() + QStringLiteral("\n"));
    find<QPushButton>(&dialog, "activate")->click();

    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(licence::readKeyFile(m_services->licenceKeyPath()), key);
    QCOMPARE(lastAuditAction(*m_services), QString::fromLatin1(audit::Activated));
}

void TestScreens::activationRejectsWrongKey()
{
    ActivationDialog dialog(*m_services, testMachineCode(), testPublicKey(), QStringLiteral("The saved key is old."));
    dialog.show();
    QVERIFY(isShown(find<QLabel>(&dialog, "problem")));

    QPlainTextEdit *keyEdit = find<QPlainTextEdit>(&dialog, "licenceKey");
    QPushButton *activate = find<QPushButton>(&dialog, "activate");
    QLabel *message = find<QLabel>(&dialog, "message");

    keyEdit->setPlainText(licence::issueLicenceKey(otherMachineCode(), testSecretKey()));
    activate->click();
    QVERIFY(dialog.isVisible());
    QVERIFY(isShown(message));
    QVERIFY(message->text().contains(MachineCode::format(testMachineCode())));

    keyEdit->setPlainText(QStringLiteral("too short"));
    activate->click();
    QVERIFY(dialog.isVisible());
    QCOMPARE(licence::readKeyFile(m_services->licenceKeyPath()), QString());
}

void TestScreens::activationWithoutVendorKey()
{
    ActivationDialog dialog(*m_services, testMachineCode(), QByteArray(), QString());
    dialog.show();
    QVERIFY(isShown(find<QLabel>(&dialog, "buildProblem")));
    find<QPlainTextEdit>(&dialog, "licenceKey")->setPlainText(licence::issueLicenceKey(testMachineCode(), testSecretKey()));
    find<QPushButton>(&dialog, "activate")->click();
    QVERIFY(dialog.isVisible());
    QCOMPARE(licence::readKeyFile(m_services->licenceKeyPath()), QString());
}

void TestScreens::checkLicence()
{
    const QString path = m_services->licenceKeyPath();
    QString problem;
    QVERIFY(!rm::checkLicence(path, testMachineCode(), testPublicKey(), &problem));
    QVERIFY(problem.isEmpty()); // no key yet is not a problem, just the first start

    licence::writeKeyFile(path, licence::issueLicenceKey(testMachineCode(), testSecretKey()));
    QVERIFY(rm::checkLicence(path, testMachineCode(), testPublicKey(), &problem));

    // After Windows is reinstalled the machine code changes, and the saved key no longer fits (FR-L4).
    QVERIFY(!rm::checkLicence(path, otherMachineCode(), testPublicKey(), &problem));
    QVERIFY(!problem.isEmpty());
}

void TestScreens::firstRun()
{
    FirstRunDialog dialog(*m_services);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    QComboBox *currency = find<QComboBox>(&dialog, "currency");
    QLineEdit *code = find<QLineEdit>(&dialog, "currencyCode");
    currency->setCurrentIndex(currency->count() - 1); // "Other"
    QVERIFY(code->text().isEmpty());
    currency->setCurrentIndex(0);
    QCOMPARE(code->text(), QStringLiteral("TWD"));
    QCOMPARE(find<QSpinBox>(&dialog, "currencyDecimals")->value(), 0);

    find<QLineEdit>(&dialog, "restaurantName")->setText(QStringLiteral("Golden Dragon"));
    find<QLineEdit>(&dialog, "username")->setText(kUser);
    find<QLineEdit>(&dialog, "password")->setText(kPassword);
    find<QLineEdit>(&dialog, "passwordAgain")->setText(QStringLiteral("something else"));
    QPushButton *create = find<QPushButton>(&dialog, "create");
    create->click();
    QVERIFY(dialog.isVisible());
    QVERIFY(isShown(find<QLabel>(&dialog, "message")));
    QVERIFY(!m_services->account().hasAccount());

    find<QLineEdit>(&dialog, "passwordAgain")->setText(kPassword);
    create->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QVERIFY(m_services->account().hasAccount());
    QCOMPARE(m_services->currencies().home().code, QStringLiteral("TWD"));
    QCOMPARE(m_services->settings().restaurantName(), QStringLiteral("Golden Dragon"));
}

void TestScreens::signIn()
{
    createAccount();
    SignInDialog dialog(*m_services, testMachineCode(), testPublicKey());
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    QLineEdit *username = find<QLineEdit>(&dialog, "username");
    QLineEdit *password = find<QLineEdit>(&dialog, "password");
    QPushButton *signIn = find<QPushButton>(&dialog, "signIn");
    QVERIFY(signIn->isEnabled());

    username->setText(kUser);
    password->setText(QStringLiteral("wrong password"));
    signIn->click();
    QVERIFY(dialog.isVisible());
    QVERIFY(password->text().isEmpty());
    QVERIFY(isShown(find<QLabel>(&dialog, "message")));

    QTest::keyClicks(password, kPassword);
    QTest::keyClick(password, Qt::Key_Return);
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
}

void TestScreens::signInWait()
{
    createAccount();
    int wait = 0;
    for (int i = 0; i < 5; ++i)
        m_services->account().signIn(kUser, QStringLiteral("wrong"), &wait);

    SignInDialog dialog(*m_services, testMachineCode(), testPublicKey());
    dialog.show();
    QPushButton *signIn = find<QPushButton>(&dialog, "signIn");
    QLabel *message = find<QLabel>(&dialog, "message");
    QVERIFY(!signIn->isEnabled());
    QVERIFY(message->text().contains(QStringLiteral("0:30")));

    m_clock.advance(30);
    QTRY_VERIFY_WITH_TIMEOUT(signIn->isEnabled(), 3000);
    QVERIFY(!isShown(message));
}

void TestScreens::resetPassword()
{
    createAccount();
    ResetPasswordDialog dialog(*m_services, testMachineCode(), testPublicKey());
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    // Opening the dialog made a request; it is shown in groups of five.
    const QString request = m_services->account().pendingResetRequest(testMachineCode());
    QCOMPARE(request.size(), licence::kResetRequestLength);
    QCOMPARE(find<QLineEdit>(&dialog, "requestCode")->text(), groupCode(request));

    find<QPlainTextEdit>(&dialog, "resetCode")->setPlainText(licence::issueResetCode(request, testSecretKey()));
    const QString newPassword = QStringLiteral("spring rolls 7");
    find<QLineEdit>(&dialog, "password")->setText(newPassword);
    find<QLineEdit>(&dialog, "passwordAgain")->setText(newPassword);
    find<QPushButton>(&dialog, "reset")->click();

    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(dialog.username(), kUser);
    int wait = 0;
    QCOMPARE(m_services->account().signIn(kUser, newPassword, &wait), AccountService::Result::Ok);

    // Opening it again makes a fresh request, since the old one was used up.
    ResetPasswordDialog again(*m_services, testMachineCode(), testPublicKey());
    const QString second = m_services->account().pendingResetRequest(testMachineCode());
    QVERIFY(!second.isEmpty());
    QVERIFY(second != request);
}

void TestScreens::mainWindow()
{
    createAccount();
    MainWindow window(*m_services);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QCOMPARE(find<QLabel>(&window, "headerRestaurant")->text(), QStringLiteral("Golden Dragon"));
    QListWidget *navigation = find<QListWidget>(&window, "navigation");
    QCOMPARE(navigation->count(), int(MainWindow::PageCount));
    for (int i = 0; i < MainWindow::PageCount; ++i) {
        window.showPage(i);
        QCOMPARE(window.currentPage(), i);
        QVERIFY(window.page(i)->isVisible());
    }
    navigation->setCurrentRow(MainWindow::PageHome);
    QCOMPARE(window.currentPage(), int(MainWindow::PageHome));

    QSignalSpy lockSpy(&window, &MainWindow::lockRequested);
    find<QPushButton>(&window, "lockButton")->click();
    QCOMPARE(lockSpy.count(), 1);

    // The window saves its size and place when it closes (NFR-7). Restoring them is Qt's restoreGeometry(),
    // which fits the window to the screen, and the offscreen test screen is small, so only the save is checked.
    window.close();
    QSettings state(m_services->uiStatePath(), QSettings::IniFormat);
    QVERIFY(!state.value(QStringLiteral("mainWindow/geometry")).toByteArray().isEmpty());
}

void TestScreens::settingsPage()
{
    createAccount();
    SettingsPage page(*m_services);
    page.show();

    QSpinBox *idle = find<QSpinBox>(&page, "idleMinutes");
    QCOMPARE(idle->value(), 10);
    QSignalSpy idleSpy(&page, &SettingsPage::idleMinutesChanged);
    idle->setValue(5);
    find<QPushButton>(&page, "saveIdleLock")->click();
    QCOMPARE(idleSpy.count(), 1);
    QCOMPARE(idleSpy.at(0).at(0).toInt(), 5);
    QCOMPARE(m_services->settings().idleLockMinutes(), 5);

    QSignalSpy accountSpy(&page, &SettingsPage::accountChanged);
    find<QLineEdit>(&page, "restaurantName")->setText(QStringLiteral("Jade Garden"));
    find<QPlainTextEdit>(&page, "restaurantAddress")->setPlainText(QStringLiteral("2 Side St"));
    find<QPushButton>(&page, "saveRestaurant")->click();
    QCOMPARE(m_services->settings().restaurantName(), QStringLiteral("Jade Garden"));
    QCOMPARE(m_services->settings().restaurantAddress(), QStringLiteral("2 Side St"));
    QCOMPARE(accountSpy.count(), 1);

    find<QLineEdit>(&page, "restaurantName")->setText(QStringLiteral("   "));
    find<QPushButton>(&page, "saveRestaurant")->click();
    QCOMPARE(m_services->settings().restaurantName(), QStringLiteral("Jade Garden"));
}

void TestScreens::changePasswordDialog()
{
    createAccount();
    ChangePasswordDialog dialog(m_services->account());
    dialog.show();
    const QString newPassword = QStringLiteral("spring rolls 7");
    find<QLineEdit>(&dialog, "currentPassword")->setText(QStringLiteral("wrong"));
    find<QLineEdit>(&dialog, "password")->setText(newPassword);
    find<QLineEdit>(&dialog, "passwordAgain")->setText(newPassword);
    QPushButton *save = find<QPushButton>(&dialog, "save");
    save->click();
    QVERIFY(dialog.isVisible());
    QVERIFY(isShown(find<QLabel>(&dialog, "message")));

    find<QLineEdit>(&dialog, "currentPassword")->setText(kPassword);
    save->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    int wait = 0;
    QCOMPARE(m_services->account().signIn(kUser, newPassword, &wait), AccountService::Result::Ok);
}

void TestScreens::changeUsernameDialog()
{
    createAccount();
    ChangeUsernameDialog dialog(m_services->account());
    dialog.show();
    QLineEdit *username = find<QLineEdit>(&dialog, "username");
    QCOMPARE(username->text(), kUser);
    username->setText(QStringLiteral("chef"));
    find<QLineEdit>(&dialog, "password")->setText(kPassword);
    find<QPushButton>(&dialog, "save")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(m_services->account().username(), QStringLiteral("chef"));
}

void TestScreens::idleLock()
{
    createAccount();
    MainWindow window(*m_services);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QLineEdit *name = find<QLineEdit>(&window, "restaurantName");
    window.showPage(MainWindow::PageSettings);
    name->setText(QStringLiteral("Unsaved edit"));

    IdleLock lock(*m_services, &window);
    QSignalSpy lockedSpy(&lock, &IdleLock::lockedChanged);
    QVERIFY(!lock.isLocked());

    lock.lock();
    QVERIFY(lock.isLocked());
    QCOMPARE(lockedSpy.count(), 1);
    QVERIFY(lock.coverCount() >= 1);
    LockDialog *dialog = lock.lockDialog();
    QVERIFY(dialog);
    QVERIFY(dialog->isVisible());
    QCOMPARE(dialog->windowModality(), Qt::ApplicationModal);
    QCOMPARE(lastAuditAction(*m_services), QString::fromLatin1(audit::Locked));

    // Escape and closing the window don't get past it.
    QTest::keyClick(dialog, Qt::Key_Escape);
    QVERIFY(dialog->isVisible());
    dialog->close();
    QVERIFY(dialog->isVisible());
    QVERIFY(lock.isLocked());

    QLineEdit *password = find<QLineEdit>(dialog, "password");
    QPushButton *unlock = find<QPushButton>(dialog, "unlock");
    password->setText(QStringLiteral("wrong"));
    unlock->click();
    QVERIFY(lock.isLocked());
    QVERIFY(isShown(find<QLabel>(dialog, "message")));

    password->setText(kPassword);
    unlock->click();
    QVERIFY(!lock.isLocked());
    QCOMPARE(lock.coverCount(), 0);
    QCOMPARE(lockedSpy.count(), 2);
    QCOMPARE(lastAuditAction(*m_services), QString::fromLatin1(audit::Unlocked));
    // The work underneath is still there.
    QCOMPARE(name->text(), QStringLiteral("Unsaved edit"));

    // Ctrl+L locks at once, from anywhere in the app.
    QTest::keyClick(name, Qt::Key_L, Qt::ControlModifier);
    QVERIFY(lock.isLocked());
    QCOMPARE(name->text(), QStringLiteral("Unsaved edit")); // the key didn't reach the text box
    find<QLineEdit>(lock.lockDialog(), "password")->setText(kPassword);
    find<QPushButton>(lock.lockDialog(), "unlock")->click();
    QVERIFY(!lock.isLocked());
}

void TestScreens::idleLockTimesOut()
{
    createAccount();
    MainWindow window(*m_services);
    window.show();
    IdleLock lock(*m_services, &window);
    lock.setTimeoutMilliseconds(200);
    QTRY_VERIFY_WITH_TIMEOUT(lock.isLocked(), 5000);
    find<QLineEdit>(lock.lockDialog(), "password")->setText(kPassword);
    find<QPushButton>(lock.lockDialog(), "unlock")->click();
    QVERIFY(!lock.isLocked());
}

void TestScreens::idleLockCoversDialogs()
{
    createAccount();
    MainWindow window(*m_services);
    window.show();
    QDialog open(&window);
    open.setObjectName(QStringLiteral("openDialog"));
    open.resize(300, 200);
    open.open(); // a modal dialog in front of the main window

    IdleLock lock(*m_services, &window);
    lock.lock();
    QVERIFY(lock.coverCount() >= 2); // the main window and the dialog
    QCOMPARE(lock.lockDialog()->parentWidget(), static_cast<QWidget *>(&open)); // on top of the open dialog
    QVERIFY(open.isVisible()); // nothing was closed

    find<QLineEdit>(lock.lockDialog(), "password")->setText(kPassword);
    find<QPushButton>(lock.lockDialog(), "unlock")->click();
    QVERIFY(!lock.isLocked());
    QVERIFY(open.isVisible());
    QCOMPARE(lock.coverCount(), 0);
}

void TestScreens::keygenWindow()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString keyPath = dir.filePath(QStringLiteral("vendor_private.key"));
    const QString passphrase = QStringLiteral("a long vendor passphrase");
    const QByteArray publicKey = licence::VendorKeyFile::create(keyPath, passphrase, 64, 1);

    KeygenWindow window(keyPath);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(!window.isUnlocked());
    QCOMPARE(window.logPath(), dir.filePath(QString::fromLatin1(licence::kIssueLogFileName)));

    QString error;
    QVERIFY(!window.unlockWith(QStringLiteral("not the passphrase"), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(window.unlockWith(passphrase, &error));
    QVERIFY(window.isUnlocked());

    QLineEdit *code = find<QLineEdit>(&window, "code");
    QLineEdit *note = find<QLineEdit>(&window, "note");
    QPushButton *issue = find<QPushButton>(&window, "issue");
    QPlainTextEdit *result = find<QPlainTextEdit>(&window, "result");

    // A licence key, from a machine code typed in lower case with dashes.
    code->setText(MachineCode::format(testMachineCode()).toLower());
    note->clear();
    issue->click();
    QVERIFY(result->toPlainText().isEmpty()); // a note is required
    note->setText(QStringLiteral("Golden Dragon"));
    issue->click();
    QVERIFY(licence::verifyLicenceKey(result->toPlainText(), testMachineCode(), publicKey));

    // A reset code, which needs the identity box ticked.
    const QString request = licence::makeResetRequest(testMachineCode(), licence::newResetNonce());
    find<QRadioButton>(&window, "resetKind")->setChecked(true);
    code->setText(groupCode(request));
    const QString licenceKey = result->toPlainText();
    issue->click();
    QCOMPARE(result->toPlainText(), licenceKey);
    find<QCheckBox>(&window, "identityChecked")->setChecked(true);
    issue->click();
    QVERIFY(licence::verifyResetCode(result->toPlainText(), request, publicKey));

    // A mistyped code is refused.
    QString typo = request;
    typo[5] = typo.at(5) == QLatin1Char('A') ? QLatin1Char('B') : QLatin1Char('A');
    code->setText(typo);
    find<QCheckBox>(&window, "identityChecked")->setChecked(true);
    const QString resetCode = result->toPlainText();
    issue->click();
    QCOMPARE(result->toPlainText(), resetCode);

    // Both issues were logged: the header and two lines.
    QFile log(window.logPath());
    QVERIFY(log.open(QIODevice::ReadOnly));
    QCOMPARE(log.readAll().count('\n'), 3);
}

int main(int argc, char *argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    // The offscreen platform looks for fonts in Qt's own folder, which has none; use the Windows fonts.
    if (qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR")) {
        const QByteArray root = qgetenv("SystemRoot");
        qputenv("QT_QPA_FONTDIR", (root.isEmpty() ? QByteArray("C:/Windows") : root) + "/Fonts");
    }
    QApplication app(argc, argv);
    QApplication::setApplicationDisplayName(QStringLiteral("Restaurant Manager"));
    TestScreens test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_screens.moc"
