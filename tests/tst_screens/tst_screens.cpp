// Opens every screen and drives the main paths through them (NFR-9). Runs on Qt's offscreen platform.

#include "accountdialogs.h"
#include "activationdialog.h"
#include "audit.h"
#include "clock.h"
#include "countstab.h"
#include "currencies.h"
#include "currenciestab.h"
#include "currencyui.h"
#include "customers.h"
#include "customerspage.h"
#include "backup.h"
#include "backuptab.h"
#include "bills.h"
#include "billstab.h"
#include "chartview.h"
#include "expenses.h"
#include "financepage.h"
#include "homepage.h"
#include "reports.h"
#include "reportspage.h"
#include "inputhelper.h"
#include "theme.h"
#include "userstab.h"
#include "tierstab.h"
#include "firstrundialog.h"
#include "lists.h"
#include "payments.h"
#include "ingredientstab.h"
#include "keygenwindow.h"
#include "liststab.h"
#include "movementstab.h"
#include "orders.h"
#include "ordersui.h"
#include "purchasingpage.h"
#include "receipts.h"
#include "receiptsui.h"
#include "returnsui.h"
#include "stockentrytab.h"
#include "stockpage.h"
#include "suppliers.h"
#include "supplierspage.h"
#include "uihelpers.h"
#include "licence/crypto.h"
#include "licence/issuelog.h"
#include "licence/licence.h"
#include "licence/machinecode.h"
#include "licence/vendorkeyfile.h"
#include "lockscreen.h"
#include "mainwindow.h"
#include "menu.h"
#include "recipeeditor.h"
#include "recipespage.h"
#include "rooms.h"
#include "roomstab.h"
#include "resetpassworddialog.h"
#include "sales.h"
#include "salespage.h"
#include "stockcount.h"
#include "services.h"
#include "settingspage.h"
#include "signindialog.h"
#include "startup.h"
#include "testsupport.h"

#include <QApplication>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QFile>
#include <QFileInfo>
#include <QGroupBox>
#include <QLabel>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScopedPointer>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QCompleter>
#include <QVBoxLayout>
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

int rowCount(QTableView *table)
{
    return table && table->model() ? table->model()->rowCount() : -1;
}

QString cellText(QTableView *table, int row, int column)
{
    return table->model()->index(row, column).data().toString();
}

bool selectRowWithText(QTableView *table, int column, const QString &text)
{
    for (int row = 0; row < rowCount(table); ++row) {
        if (cellText(table, row, column) == text) {
            table->selectRow(row);
            return true;
        }
    }
    return false;
}

void chooseData(QComboBox *combo, const QVariant &data)
{
    const int index = combo->findData(data);
    QVERIFY2(index >= 0, "no such item");
    combo->setCurrentIndex(index);
}

void chooseText(QComboBox *combo, const QString &text)
{
    const int index = combo->findText(text);
    QVERIFY2(index >= 0, qPrintable(text));
    combo->setCurrentIndex(index);
}

const qint64 kKg = 1000000;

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

    // Step 2
    void currenciesTab();
    void listsTab();
    void ingredientDialog();
    void ingredientsTab();
    void stockEntryTab();
    void countScreens();
    void movementsTab();
    void stockPage();

    // Step 3
    void supplierDialogs();
    void suppliersPage();
    void receiptDialog();
    void foreignReceiptSavesRate();
    void receiptView();
    void orderScreens();
    void returnScreens();
    void lowStockOrders();
    void priceAlertSetting();

    // Step 4
    void dishDialog();
    void prepDialog();
    void dishesTab();
    void menuCategoriesTab();
    void recipesPage();
    void billsTab();
    void daySummary();
    void countWarnsWithoutSales();
    void targetFoodCostSetting();

    // Step 5
    void paymentDialog();
    void foreignPaymentDialog();
    void expenseDialog();
    void payablesTab();
    void paymentsTab();
    void expensesTab();
    void statementTab();
    void financePage();

    // Step 6
    void homePage();
    void reportsPage();
    void chartRendering();
    void tiersTab();

    // Step 7
    void backupTab();
    void demoDataButton();
    void auditTab();

    // Step 8
    void themeFonts();

    // Step 9
    void searchableLists();
    void stepNumbers();
    void ctrlPlusMinus();
    void hotkeys();
    void hotkeyGuide();
    void themeLook();

    // Step 10
    void usersTab();
    void clerkWindow();
    void clerkAccessChosen();

    // Step 11
    void secondCurrency();

    // Step 12
    void roomsTab();
    void customersPage();

    // Step 13
    void statisticsScreens();

private:
    void createAccount();
    void makeTradingDay();
    qint64 makeIngredient(const QString &name);
    qint64 makeSupplier(const QString &name, const QString &currency = QStringLiteral("TWD"));
    qint64 makeItem(qint64 supplierId, qint64 ingredientId, qint64 packSize, qint64 price = -1);
    qint64 postDelivery(qint64 supplierId, qint64 itemId, qint64 packs, qint64 price, int daysAgo = 0);

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
    QStringList m_messages; // what confirm(), showError() and showInfo() were asked
    bool m_answer = true;   // what confirm() answers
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
    m_messages.clear();
    m_answer = true;
    ui::setMessageHandlerForTests([this](const QString &text) {
        m_messages << text;
        return m_answer;
    });
}

void TestScreens::cleanup()
{
    ui::setMessageHandlerForTests(nullptr);
    m_services.reset();
    m_dir.reset();
}

qint64 TestScreens::makeIngredient(const QString &name)
{
    Ingredient i;
    i.name = name;
    i.displayUnit = QStringLiteral("kg");
    return m_services->ingredients().create(i);
}

qint64 TestScreens::makeSupplier(const QString &name, const QString &currency)
{
    Supplier s;
    s.name = name;
    s.currency = currency;
    return m_services->suppliers().create(s);
}

qint64 TestScreens::makeItem(qint64 supplierId, qint64 ingredientId, qint64 packSize, qint64 price)
{
    SupplierItem item;
    item.supplierId = supplierId;
    item.ingredientId = ingredientId;
    item.packSize = packSize;
    item.pack = QStringLiteral("Bag");
    if (price >= 0) {
        item.hasPrice = true;
        item.lastPrice = price;
        item.lastCurrency = m_services->suppliers().get(supplierId).currency;
    }
    return m_services->suppliers().addItem(item);
}

qint64 TestScreens::postDelivery(qint64 supplierId, qint64 itemId, qint64 packs, qint64 price, int daysAgo)
{
    ReceiptInput in;
    in.supplierId = supplierId;
    in.date = localToday(m_clock).addDays(-daysAgo);
    in.invoiceDate = in.date;
    in.currency = m_services->suppliers().get(supplierId).currency;
    ExchangeRate found;
    if (in.currency != m_services->currencies().home().code
        && m_services->currencies().rateOn(in.currency, in.date, &found))
        in.rate = found.rate;
    ReceiptLineInput line;
    line.itemId = itemId;
    line.packs = packs;
    line.price = price;
    in.lines << line;
    return m_services->receipts().post(in);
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
    QVERIFY(dialog.findChildren<QComboBox *>().isEmpty()); // the three currencies are fixed: nothing to choose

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
    QCOMPARE(m_services->currencies().home().name, QStringLiteral("内货"));
    QCOMPARE(m_services->currencies().second().name, QStringLiteral("外货1"));
    QCOMPARE(m_services->currencies().third().name, QStringLiteral("外货2"));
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
    QVERIFY(signIn->isEnabled()); // the wait is per user (FR-U3): it shows once the username is typed
    find<QLineEdit>(&dialog, "username")->setText(kUser);
    QVERIFY(!signIn->isEnabled());
    QVERIFY(message->text().contains(QStringLiteral("0:30")));

    m_clock.advance(30);
    QTRY_VERIFY_WITH_TIMEOUT(signIn->isEnabled(), 3000);
    QVERIFY(!isShown(message));
}

void TestScreens::resetPassword()
{
    createAccount();
    ResetPasswordDialog dialog(*m_services, kUser, testMachineCode(), testPublicKey());
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    // Opening the dialog made a request; it is shown in groups of five.
    const QString request = m_services->account().pendingResetRequest(kUser, testMachineCode());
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
    ResetPasswordDialog again(*m_services, kUser, testMachineCode(), testPublicKey());
    const QString second = m_services->account().pendingResetRequest(kUser, testMachineCode());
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

// --- Step 2 ---

void TestScreens::currenciesTab()
{
    createAccount();
    m_services->currencies().ensureFixedCurrencies();
    CurrenciesTab tab(*m_services);
    tab.show();

    // Only the names and symbols of the three currencies are shown (2026-12-10).
    QCOMPARE(find<QLineEdit>(&tab, "nameA")->text(), QStringLiteral("内货"));
    QCOMPARE(find<QLineEdit>(&tab, "symbolA")->text(), QStringLiteral("元"));
    QCOMPARE(find<QLineEdit>(&tab, "nameB")->text(), QStringLiteral("外货1"));
    QCOMPARE(find<QLineEdit>(&tab, "symbolB")->text(), QStringLiteral("$"));
    QCOMPARE(find<QLineEdit>(&tab, "nameC")->text(), QStringLiteral("外货2"));
    QCOMPARE(find<QLineEdit>(&tab, "symbolC")->text(), QStringLiteral("RMB"));
    QVERIFY(tab.findChildren<QComboBox *>().isEmpty());
    QVERIFY(tab.findChildren<QSpinBox *>().isEmpty());

    // Each foreign currency has its own rates.
    const QString usd = m_services->currencies().second().code;
    find<QDateEdit>(&tab, "rateDateB")->setDate(QDate(2026, 11, 10));
    find<QLineEdit>(&tab, "rateB")->setText(QStringLiteral("not a rate"));
    find<QPushButton>(&tab, "saveRateB")->click();
    QVERIFY(m_services->currencies().rates(usd).isEmpty());
    QVERIFY(isShown(find<QLabel>(&tab, "message")));
    find<QLineEdit>(&tab, "rateB")->setText(QStringLiteral("32.45"));
    find<QPushButton>(&tab, "saveRateB")->click();
    QCOMPARE(m_services->currencies().rates(usd).size(), 1);
    QTableView *rates = find<QTableView>(&tab, "ratesTableB");
    QCOMPARE(rowCount(rates), 1);
    QCOMPARE(cellText(rates, 0, 1), QStringLiteral("1 外货1 = 32.45 内货"));
    QCOMPARE(rowCount(find<QTableView>(&tab, "ratesTableC")), 0);
    QVERIFY(!find<QPushButton>(&tab, "deleteRateC")->isEnabled());

    // Deleting asks first.
    rates->selectRow(0);
    m_answer = false;
    find<QPushButton>(&tab, "deleteRateB")->click();
    QCOMPARE(m_services->currencies().rates(usd).size(), 1);
    m_answer = true;
    find<QPushButton>(&tab, "deleteRateB")->click();
    QVERIFY(m_services->currencies().rates(usd).isEmpty());

    // Names and symbols can change; a name can't be empty.
    find<QLineEdit>(&tab, "nameB")->setText(QStringLiteral("Dollars"));
    find<QLineEdit>(&tab, "symbolB")->setText(QStringLiteral("US$"));
    find<QPushButton>(&tab, "saveCurrencies")->click();
    QCOMPARE(m_services->currencies().second().name, QStringLiteral("Dollars"));
    QCOMPARE(m_services->currencies().second().symbol, QStringLiteral("US$"));
    QCOMPARE(m_services->currencies().second().code, usd);
    QCOMPARE(find<QGroupBox>(&tab, "ratesB")->title(), QStringLiteral("Exchange rates of Dollars"));
    find<QLineEdit>(&tab, "nameC")->clear();
    find<QPushButton>(&tab, "saveCurrencies")->click();
    QCOMPARE(m_services->currencies().third().name, QStringLiteral("外货2"));
}

void TestScreens::listsTab()
{
    createAccount();
    ListsTab tab(*m_services);
    tab.show();
    chooseData(find<QComboBox>(&tab, "listKind"), int(ListKind::Location));
    QListWidget *items = find<QListWidget>(&tab, "items");
    QCOMPARE(items->count(), 4);

    QLineEdit *name = find<QLineEdit>(&tab, "name");
    name->setText(QStringLiteral("Walk-in cooler"));
    find<QPushButton>(&tab, "add")->click();
    QCOMPARE(items->count(), 5);
    QCOMPARE(items->currentItem()->text(), QStringLiteral("Walk-in cooler"));

    name->setText(QStringLiteral("Cold room"));
    find<QPushButton>(&tab, "rename")->click();
    QCOMPARE(items->currentItem()->text(), QStringLiteral("Cold room"));

    find<QPushButton>(&tab, "toggle")->click();
    QCOMPARE(items->currentItem()->text(), QStringLiteral("Cold room (inactive)"));
    QCOMPARE(m_services->lists().items(ListKind::Location).size(), 4);

    find<QPushButton>(&tab, "delete")->click();
    QCOMPARE(items->count(), 4);
    QCOMPARE(m_messages.size(), 1); // asked before deleting
}

void TestScreens::ingredientDialog()
{
    createAccount();
    IngredientDialog dialog(*m_services, 0);
    dialog.show();
    find<QLineEdit>(&dialog, "name")->setText(QStringLiteral("Chicken thigh"));
    chooseText(find<QComboBox>(&dialog, "category"), QStringLiteral("Meat"));
    chooseText(find<QComboBox>(&dialog, "location"), QStringLiteral("Fridge"));
    chooseData(find<QComboBox>(&dialog, "baseUnit"), int(BaseUnit::Gram));
    chooseData(find<QComboBox>(&dialog, "displayUnit"), QStringLiteral("kg"));
    QLineEdit *level = find<QLineEdit>(&dialog, "reorderLevel");
    level->setText(QStringLiteral("2.5"));
    // Switching the unit rewrites the amount, so it still means 2.5 kg.
    chooseData(find<QComboBox>(&dialog, "displayUnit"), QStringLiteral("g"));
    QCOMPARE(level->text(), QStringLiteral("2,500"));
    chooseData(find<QComboBox>(&dialog, "displayUnit"), QStringLiteral("kg"));
    QCOMPARE(level->text(), QStringLiteral("2.5"));
    find<QLineEdit>(&dialog, "reorderQuantity")->setText(QStringLiteral("lots"));
    find<QPushButton>(&dialog, "save")->click();
    QVERIFY(dialog.isVisible()); // "lots" isn't a quantity
    find<QLineEdit>(&dialog, "reorderQuantity")->setText(QStringLiteral("10"));
    find<QPushButton>(&dialog, "save")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));

    const Ingredient chicken = m_services->ingredients().get(dialog.ingredientId());
    QCOMPARE(chicken.categoryName, QStringLiteral("Meat"));
    QCOMPARE(chicken.locationName, QStringLiteral("Fridge"));
    QCOMPARE(chicken.reorderLevel, 2500000LL);
    QCOMPARE(chicken.reorderQuantity, 10 * kKg);

    // Once it has stock history, how it is measured can't change.
    m_services->stock().addOpeningStock(chicken.id, localToday(m_clock), kKg, 100, QString());
    IngredientDialog edit(*m_services, chicken.id);
    QVERIFY(!find<QComboBox>(&edit, "baseUnit")->isEnabled());
    QCOMPARE(find<QLineEdit>(&edit, "name")->text(), QStringLiteral("Chicken thigh"));
}

void TestScreens::ingredientsTab()
{
    createAccount();
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    makeIngredient(QStringLiteral("Rice noodles"));
    makeIngredient(QStringLiteral("Salt"));
    m_services->stock().addOpeningStock(rice, localToday(m_clock), 10 * kKg, 500, QString());

    IngredientsTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "ingredientsTable");
    QCOMPARE(rowCount(table), 3);
    QCOMPARE(cellText(table, 0, 3), QStringLiteral("10 kg"));
    QCOMPARE(cellText(table, 0, 4), QStringLiteral("NT$ 500"));
    QCOMPARE(cellText(table, 0, 5), QStringLiteral("NT$ 50 per kg"));

    find<QLineEdit>(&tab, "search")->setText(QStringLiteral("rice"));
    QCOMPARE(rowCount(table), 2);
    find<QLineEdit>(&tab, "search")->clear();

    // An ingredient with history can be deactivated but not deleted.
    table->selectRow(0);
    QVERIFY(!find<QPushButton>(&tab, "deleteIngredient")->isEnabled());
    find<QPushButton>(&tab, "toggleIngredient")->click();
    QVERIFY(!m_services->ingredients().get(rice).active);
    QCOMPARE(rowCount(table), 2);
    find<QCheckBox>(&tab, "showInactive")->setChecked(true);
    QCOMPARE(rowCount(table), 3);

    // One without history can be deleted, after a question.
    QVERIFY(selectRowWithText(table, 0, QStringLiteral("Salt")));
    QVERIFY(find<QPushButton>(&tab, "deleteIngredient")->isEnabled());
    find<QPushButton>(&tab, "deleteIngredient")->click();
    QCOMPARE(rowCount(table), 2);
    QCOMPARE(m_messages.size(), 1);
}

void TestScreens::stockEntryTab()
{
    createAccount();
    const qint64 pork = makeIngredient(QStringLiteral("Pork"));
    StockEntryTab tab(*m_services);
    tab.show();
    QComboBox *kind = find<QComboBox>(&tab, "kind");
    QLineEdit *quantity = find<QLineEdit>(&tab, "quantity");
    QPushButton *record = find<QPushButton>(&tab, "record");
    chooseData(find<QComboBox>(&tab, "ingredient"), pork);

    // Opening stock: 10 kg at NT$ 120 per kg.
    chooseData(kind, int(MovementKind::Opening));
    QVERIFY(isShown(find<QLineEdit>(&tab, "unitCost")));
    QVERIFY(!isShown(find<QComboBox>(&tab, "reason")));
    quantity->setText(QStringLiteral("10"));
    find<QLineEdit>(&tab, "unitCost")->setText(QStringLiteral("120"));
    record->click();
    Ingredient p = m_services->ingredients().get(pork);
    QCOMPARE(p.onHand, 10 * kKg);
    QCOMPARE(p.stockValue, qint64(1200));
    QVERIFY(quantity->text().isEmpty());

    // Waste of 1,500 g typed in grams although the ingredient is shown in kg.
    chooseData(kind, int(MovementKind::Waste));
    QVERIFY(isShown(find<QComboBox>(&tab, "reason")));
    chooseText(find<QComboBox>(&tab, "reason"), QStringLiteral("Expired"));
    quantity->setText(QStringLiteral("1500 g"));
    record->click();
    p = m_services->ingredients().get(pork);
    QCOMPARE(p.onHand, 8500000LL);
    QCOMPARE(p.stockValue, qint64(1020));

    // More than is on hand is refused with a message.
    quantity->setText(QStringLiteral("20"));
    record->click();
    QCOMPARE(m_services->ingredients().get(pork).onHand, 8500000LL);
    QVERIFY(find<QLabel>(&tab, "message")->text().contains(QStringLiteral("8.5 kg")));

    // The recent list shows both; the waste can be reversed.
    QTableView *recent = find<QTableView>(&tab, "recentTable");
    QCOMPARE(rowCount(recent), 2);
    QCOMPARE(cellText(recent, 0, 1), QStringLiteral("Waste"));
    recent->selectRow(0);
    QVERIFY(find<QPushButton>(&tab, "reverse")->isEnabled());
    find<QPushButton>(&tab, "reverse")->click();
    QCOMPARE(m_services->ingredients().get(pork).onHand, 10 * kKg);
    QCOMPARE(rowCount(recent), 3);
    QCOMPARE(cellText(recent, 0, 7), QStringLiteral("Reversal"));
    QCOMPARE(cellText(recent, 1, 7), QStringLiteral("Reversed"));
}

void TestScreens::countScreens()
{
    createAccount();
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    const qint64 salt = makeIngredient(QStringLiteral("Salt"));
    const QDate today = localToday(m_clock);
    m_services->stock().addOpeningStock(rice, today.addDays(-2), 10 * kKg, 500, QString());

    NewCountDialog start(*m_services);
    start.show();
    find<QDateEdit>(&start, "date")->setDate(today.addDays(-1));
    chooseData(find<QComboBox>(&start, "scope"), int(CountScope::All));
    QVERIFY(!find<QComboBox>(&start, "scopeItem")->isEnabled());
    find<QPushButton>(&start, "create")->click();
    QCOMPARE(start.result(), int(QDialog::Accepted));
    const qint64 countId = start.countId();
    QVERIFY(countId != 0);

    CountDialog sheet(*m_services, countId);
    sheet.show();
    QTableView *lines = find<QTableView>(&sheet, "linesTable");
    QCOMPARE(rowCount(lines), 2);
    QCOMPARE(cellText(lines, 0, 2), QStringLiteral("10")); // Rice expected, in kg
    QVERIFY(sheet.enterCounted(rice, QStringLiteral("9.5")));
    QCOMPARE(cellText(lines, 0, 4), QStringLiteral("-0.5 kg"));
    QCOMPARE(cellText(lines, 0, 5), QStringLiteral("NT$ -25"));
    QVERIFY(sheet.enterCounted(salt, QStringLiteral("abc")));
    QVERIFY(cellText(lines, 1, 3).isEmpty()); // not a quantity: put back
    QVERIFY(find<QLabel>(&sheet, "summary")->text().startsWith(QStringLiteral("1 of 2")));

    find<QPushButton>(&sheet, "post")->click();
    QVERIFY(m_messages.last().contains(QStringLiteral("1 of 2 ingredients are counted")));
    QVERIFY(m_services->counts().get(countId).posted);
    QCOMPARE(m_services->ingredients().get(rice).onHand, 9500000LL);
    QVERIFY(!find<QPushButton>(&sheet, "post")->isEnabled());

    CountsTab tab(*m_services);
    tab.show();
    QTableView *counts = find<QTableView>(&tab, "countsTable");
    QCOMPARE(rowCount(counts), 1);
    QCOMPARE(cellText(counts, 0, 2), QStringLiteral("Posted"));
    QVERIFY(find<QLabel>(&tab, "closedThrough")->text().contains(toDateText(today.addDays(-1))));
    counts->selectRow(0);
    QVERIFY(!find<QPushButton>(&tab, "deleteCount")->isEnabled());

    // A draft can be deleted.
    const qint64 draft = m_services->counts().create(today, CountScope::All, 0, QString());
    tab.refresh();
    QVERIFY(ui::selectId(counts, draft));
    QVERIFY(find<QPushButton>(&tab, "deleteCount")->isEnabled());
    find<QPushButton>(&tab, "deleteCount")->click();
    QCOMPARE(rowCount(counts), 1);
}

void TestScreens::movementsTab()
{
    createAccount();
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    const QDate today = localToday(m_clock);
    m_services->stock().addOpeningStock(rice, today.addDays(-40), 10 * kKg, 500, QString());
    m_services->stock().takeOut(rice, today, MovementKind::StaffMeal, kKg, 0, QStringLiteral("lunch"));

    MovementsTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "movementsTable");
    QCOMPARE(rowCount(table), 1); // the last 30 days by default
    QCOMPARE(cellText(table, 0, 3), QStringLiteral("-1 kg"));
    find<QDateEdit>(&tab, "from")->setDate(today.addDays(-60));
    QCOMPARE(rowCount(table), 2);
    chooseData(find<QComboBox>(&tab, "kindFilter"), int(MovementKind::Opening));
    QCOMPARE(rowCount(table), 1);

    const QString path = m_dir->filePath(QStringLiteral("movements.csv"));
    QString error;
    QVERIFY(tab.exportTo(path, &error));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray csv = file.readAll();
    QVERIFY(csv.startsWith("\xEF\xBB\xBF" "date,ingredient,type"));
    QCOMPARE(csv.count('\n'), 2); // header and the one opening stock line
}

void TestScreens::stockPage()
{
    createAccount();
    const qint64 oil = makeIngredient(QStringLiteral("Oil"));
    Ingredient i = m_services->ingredients().get(oil);
    i.reorderLevel = 5 * kKg;
    m_services->ingredients().update(i);

    MainWindow window(*m_services);
    window.show();
    window.showPage(MainWindow::PageStock);
    StockPage *page = qobject_cast<StockPage *>(window.page(MainWindow::PageStock));
    QVERIFY(page);
    for (int tab = 0; tab < page->tabs()->count(); ++tab) {
        page->tabs()->setCurrentIndex(tab);
        QVERIFY(page->tabs()->currentWidget()->isVisible());
    }
    page->tabs()->setCurrentIndex(StockPage::LowStockTabIndex);
    QCOMPARE(rowCount(find<QTableView>(page, "lowStockTable")), 1);

    window.showPage(MainWindow::PageSettings);
    QTabWidget *settings = find<QTabWidget>(&window, "settingsTabs");
    QCOMPARE(settings->count(), 8);
    for (int tab = 0; tab < settings->count(); ++tab) {
        settings->setCurrentIndex(tab);
        QVERIFY(settings->currentWidget()->isVisible());
    }
}

// --- Step 3 ---

void TestScreens::supplierDialogs()
{
    createAccount();
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));

    SupplierDialog add(*m_services, 0);
    add.show();
    find<QLineEdit>(&add, "name")->setText(QStringLiteral("Fresh Farm"));
    find<QLineEdit>(&add, "email")->setText(QStringLiteral("orders@farm.example"));
    find<QSpinBox>(&add, "terms")->setValue(14);
    chooseData(find<QComboBox>(&add, "rating"), 4);
    find<QPushButton>(&add, "save")->click();
    QCOMPARE(add.result(), int(QDialog::Accepted));
    const Supplier farm = m_services->suppliers().get(add.supplierId());
    QCOMPARE(farm.currency, QStringLiteral("TWD")); // the home currency by default
    QCOMPARE(farm.paymentTerms, 14);
    QCOMPARE(farm.rating, 4);

    SupplierItemDialog item(*m_services, farm.id, 0);
    item.show();
    chooseData(find<QComboBox>(&item, "ingredient"), flour);
    find<QLineEdit>(&item, "pack")->setText(QStringLiteral("Bag 25 kg"));
    find<QLineEdit>(&item, "packSize")->setText(QStringLiteral("lots"));
    find<QPushButton>(&item, "save")->click();
    QVERIFY(item.isVisible()); // "lots" isn't a quantity
    find<QLineEdit>(&item, "packSize")->setText(QStringLiteral("25"));
    find<QCheckBox>(&item, "hasPrice")->setChecked(true);
    find<QLineEdit>(&item, "price")->setText(QStringLiteral("900"));
    find<QPushButton>(&item, "save")->click();
    QCOMPARE(item.result(), int(QDialog::Accepted));
    const SupplierItem saved = m_services->suppliers().item(item.itemId());
    QCOMPARE(saved.packSize, 25 * kKg);
    QCOMPARE(saved.lastPrice, qint64(900));
    QCOMPARE(saved.lastPriceHome, qint64(900));

    // The ingredient dialog offers the supplier as its preferred supplier.
    IngredientDialog ingredient(*m_services, flour);
    chooseData(find<QComboBox>(&ingredient, "supplier"), farm.id);
    find<QPushButton>(&ingredient, "save")->click();
    QCOMPARE(m_services->ingredients().get(flour).supplierName, QStringLiteral("Fresh Farm"));
}

void TestScreens::suppliersPage()
{
    createAccount();
    const qint64 milk = makeIngredient(QStringLiteral("Milk"));
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    const qint64 dairy = makeSupplier(QStringLiteral("Dairy Co"));
    makeItem(farm, milk, 6 * kKg, 450);
    makeItem(dairy, milk, 10 * kKg, 700);

    SuppliersPage page(*m_services);
    page.show();
    QTableView *suppliers = find<QTableView>(&page, "suppliersTable");
    QCOMPARE(rowCount(suppliers), 2);
    QVERIFY(selectRowWithText(suppliers, 0, QStringLiteral("Fresh Farm")));
    QTableView *items = find<QTableView>(&page, "itemsTable");
    QCOMPARE(rowCount(items), 1);
    QCOMPARE(cellText(items, 0, 3), QStringLiteral("NT$ 450"));
    QCOMPARE(cellText(items, 0, 4), QStringLiteral("NT$ 75 per kg"));

    find<QPushButton>(&page, "toggleSupplier")->click();
    QCOMPARE(rowCount(suppliers), 1);
    find<QCheckBox>(&page, "showInactive")->setChecked(true);
    QCOMPARE(rowCount(suppliers), 2);

    // Price comparison: Dairy Co is cheaper per kg (70 against 75).
    page.tabs()->setCurrentIndex(1);
    QComboBox *ingredient = find<QComboBox>(&page, "ingredient");
    chooseData(ingredient, milk);
    QTableView *comparison = find<QTableView>(&page, "comparisonTable");
    QCOMPARE(rowCount(comparison), 2);
    QCOMPARE(cellText(comparison, 0, 0), QStringLiteral("Dairy Co"));
    QCOMPARE(cellText(comparison, 0, 4), QStringLiteral("NT$ 70 per kg"));
}

void TestScreens::receiptDialog()
{
    createAccount();
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    const qint64 bag = makeItem(farm, flour, 25 * kKg, 900);
    postDelivery(farm, bag, 1000, 900, 5); // an earlier price to compare with

    ReceiptDialog dialog(*m_services);
    dialog.show();
    QCOMPARE(find<QComboBox>(&dialog, "supplier")->currentData().toLongLong(), farm);
    QVERIFY(!find<QPushButton>(&dialog, "post")->isEnabled()); // nothing to post yet
    find<QLineEdit>(&dialog, "invoiceNumber")->setText(QStringLiteral("FF-1001"));
    QCOMPARE(find<QLineEdit>(&dialog, "newPrice")->text(), QStringLiteral("900")); // the last price
    find<QLineEdit>(&dialog, "newPacks")->setText(QStringLiteral("2"));
    find<QLineEdit>(&dialog, "newPrice")->setText(QStringLiteral("1,000"));
    find<QPushButton>(&dialog, "addLine")->click();
    QCOMPARE(dialog.lineCount(), 1);
    find<QLineEdit>(&dialog, "charges")->setText(QStringLiteral("50"));

    QTableWidget *lines = find<QTableWidget>(&dialog, "linesTable");
    QCOMPARE(lines->item(0, 3)->text(), QStringLiteral("2,000"));
    QCOMPARE(lines->item(0, 4)->text(), QStringLiteral("NT$ 2,050"));
    QCOMPARE(lines->item(0, 5)->text(), QStringLiteral("+11.11%")); // 1,000 against 900: above the 5% alert
    QVERIFY(find<QLabel>(&dialog, "totals")->text().contains(QStringLiteral("NT$ 2,050")));
    QVERIFY(find<QLabel>(&dialog, "totals")->text().contains(QStringLiteral("alert")));

    // A bad number stops posting until it is fixed.
    lines->item(0, 1)->setText(QStringLiteral("two"));
    QVERIFY(!find<QPushButton>(&dialog, "post")->isEnabled());
    lines->item(0, 1)->setText(QStringLiteral("2"));
    QVERIFY(find<QPushButton>(&dialog, "post")->isEnabled());

    find<QPushButton>(&dialog, "post")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    const Receipt r = m_services->receipts().get(dialog.receiptId());
    QCOMPARE(r.invoiceNumber, QStringLiteral("FF-1001"));
    QCOMPARE(r.total, qint64(2050));
    QCOMPARE(m_services->ingredients().get(flour).onHand, 75 * kKg);
}

void TestScreens::foreignReceiptSavesRate()
{
    createAccount();
    m_services->currencies().add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));
    const qint64 global = makeSupplier(QStringLiteral("Global Foods"), QStringLiteral("USD"));
    const qint64 bag = makeItem(global, flour, 25 * kKg);

    ReceiptDialog dialog(*m_services);
    dialog.show();
    QCOMPARE(find<QComboBox>(&dialog, "currency")->currentData().toString(), QStringLiteral("USD"));
    // FR-C6: no rate yet, so the form asks for one and offers to save it.
    QVERIFY(find<QLineEdit>(&dialog, "rate")->text().isEmpty());
    QVERIFY(isShown(find<QCheckBox>(&dialog, "saveRate")));
    QVERIFY(find<QCheckBox>(&dialog, "saveRate")->isChecked());
    dialog.addLine(bag, QStringLiteral("1"), QStringLiteral("30.00"));
    QVERIFY(!find<QPushButton>(&dialog, "post")->isEnabled());
    find<QLineEdit>(&dialog, "rate")->setText(QStringLiteral("32.5"));
    QVERIFY(find<QLabel>(&dialog, "totals")->text().contains(QStringLiteral("$ 30.00 | NT$ 975")));
    find<QPushButton>(&dialog, "post")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    ExchangeRate saved;
    QVERIFY(m_services->currencies().rateOn(QStringLiteral("USD"), localToday(m_clock), &saved));
    QCOMPARE(saved.rate, qint64(325000000000LL));

    // Next time the rate is filled in from the list.
    ReceiptDialog next(*m_services);
    QCOMPARE(find<QLineEdit>(&next, "rate")->text(), QStringLiteral("32.5"));
    QVERIFY(!find<QCheckBox>(&next, "saveRate")->isChecked());
}

void TestScreens::receiptView()
{
    createAccount();
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    const qint64 bag = makeItem(farm, flour, 25 * kKg);
    const qint64 id = postDelivery(farm, bag, 1000, 900);

    ReceiptsTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "receiptsTable");
    QCOMPARE(rowCount(table), 1);
    QCOMPARE(cellText(table, 0, 4), QStringLiteral("NT$ 900"));
    QCOMPARE(cellText(table, 0, 6), QStringLiteral("Posted"));

    ReceiptViewDialog view(*m_services, id);
    view.show();
    QCOMPARE(rowCount(find<QTableView>(&view, "linesTable")), 1);
    QVERIFY(find<QPushButton>(&view, "reverse")->isEnabled());
    find<QPushButton>(&view, "reverse")->click();
    QVERIFY(!m_services->receipts().get(id).reversed); // a reason is needed
    find<QLineEdit>(&view, "reason")->setText(QStringLiteral("Wrong supplier"));
    find<QPushButton>(&view, "reverse")->click();
    QVERIFY(m_services->receipts().get(id).reversed);
    QVERIFY(!find<QPushButton>(&view, "reverse")->isEnabled());
    QVERIFY(!find<QPushButton>(&view, "returnGoods")->isEnabled());
    QVERIFY(find<QLabel>(&view, "header")->text().contains(QStringLiteral("Wrong supplier")));
    tab.refresh();
    QCOMPARE(cellText(table, 0, 6), QStringLiteral("Reversed"));
}

void TestScreens::orderScreens()
{
    createAccount();
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    const qint64 bag = makeItem(farm, flour, 25 * kKg, 900);

    OrderDialog dialog(*m_services, 0);
    dialog.show();
    QCOMPARE(find<QLineEdit>(&dialog, "newPrice")->text(), QStringLiteral("900"));
    find<QLineEdit>(&dialog, "newPacks")->setText(QStringLiteral("4"));
    find<QPushButton>(&dialog, "addLine")->click();
    find<QLineEdit>(&dialog, "newPacks")->setText(QStringLiteral("1"));
    find<QPushButton>(&dialog, "addLine")->click(); // the same item again is refused
    QCOMPARE(dialog.lineCount(), 1);
    QCOMPARE(find<QLabel>(&dialog, "total")->text(), QStringLiteral("Total NT$ 3,600"));
    find<QCheckBox>(&dialog, "hasExpected")->setChecked(true);
    find<QLineEdit>(&dialog, "note")->setText(QStringLiteral("Morning delivery"));
    find<QPushButton>(&dialog, "save")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    const PurchaseOrder order = m_services->orders().get(dialog.orderId());
    QCOMPARE(order.lines.size(), 1);
    QCOMPARE(order.lines.first().itemId, bag);
    QVERIFY(order.expectedDate.isValid());

    OrdersTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "ordersTable");
    QCOMPARE(rowCount(table), 1);
    table->selectRow(0);
    QVERIFY(find<QPushButton>(&tab, "editOrder")->isEnabled());
    QVERIFY(!find<QPushButton>(&tab, "receive")->isEnabled());
    find<QPushButton>(&tab, "markSent")->click();
    QCOMPARE(m_services->orders().get(order.id).status, OrderStatus::Sent);
    QVERIFY(find<QPushButton>(&tab, "receive")->isEnabled());
    QVERIFY(!find<QPushButton>(&tab, "editOrder")->isEnabled());

    // The order as a PDF to send.
    const QString path = m_dir->filePath(QStringLiteral("order.pdf"));
    QString error;
    QVERIFY2(tab.exportPdf(order.id, path, &error), qPrintable(error));
    QFile pdf(path);
    QVERIFY(pdf.open(QIODevice::ReadOnly));
    QVERIFY(pdf.read(5) == "%PDF-");

    // Receiving starts from the order's outstanding lines.
    ReceiptDialog receive(*m_services, order.id);
    QCOMPARE(find<QComboBox>(&receive, "order")->currentData().toLongLong(), order.id);
    QCOMPARE(receive.lineCount(), 1);
    QTableWidget *lines = find<QTableWidget>(&receive, "linesTable");
    QCOMPARE(lines->item(0, 1)->text(), QStringLiteral("4"));
    lines->item(0, 1)->setText(QStringLiteral("3"));
    find<QPushButton>(&receive, "post")->click();
    QCOMPARE(receive.result(), int(QDialog::Accepted));
    QCOMPARE(m_services->orders().get(order.id).status, OrderStatus::PartlyReceived);

    tab.refresh();
    table->selectRow(0);
    find<QPushButton>(&tab, "cancelOrder")->click();
    QCOMPARE(m_services->orders().get(order.id).status, OrderStatus::Cancelled);
    QCOMPARE(rowCount(table), 0); // closed orders are hidden
    find<QCheckBox>(&tab, "showClosed")->setChecked(true);
    QCOMPARE(rowCount(table), 1);
}

void TestScreens::returnScreens()
{
    createAccount();
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    const qint64 bag = makeItem(farm, flour, 25 * kKg);
    const qint64 receiptId = postDelivery(farm, bag, 1000, 900);

    ReturnDialog dialog(*m_services, receiptId);
    dialog.show();
    QCOMPARE(find<QComboBox>(&dialog, "receipt")->currentData().toLongLong(), receiptId);
    QCOMPARE(find<QComboBox>(&dialog, "line")->count(), 1);
    find<QLineEdit>(&dialog, "quantity")->setText(QStringLiteral("5"));
    QCOMPARE(find<QLineEdit>(&dialog, "credit")->text(), QStringLiteral("180")); // 5 of 25 kg at 900
    find<QPushButton>(&dialog, "post")->click();
    QVERIFY(dialog.isVisible()); // a reason is needed
    find<QLineEdit>(&dialog, "reason")->setText(QStringLiteral("Bag torn"));
    find<QPushButton>(&dialog, "post")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(m_services->ingredients().get(flour).onHand, 20 * kKg);

    ReturnsTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "returnsTable");
    QCOMPARE(rowCount(table), 1);
    QCOMPARE(cellText(table, 0, 5), QStringLiteral("NT$ 180"));
    table->selectRow(0);
    find<QPushButton>(&tab, "reverseReturn")->click();
    QCOMPARE(cellText(table, 0, 7), QStringLiteral("Reversed"));
    QCOMPARE(m_services->ingredients().get(flour).onHand, 25 * kKg);

    // The price changes tab lists alerts.
    postDelivery(farm, bag, 1000, 1000);
    PriceChangesTab changes(*m_services);
    changes.show();
    QCOMPARE(rowCount(find<QTableView>(&changes, "changesTable")), 1);
    QCOMPARE(cellText(find<QTableView>(&changes, "changesTable"), 0, 4), QStringLiteral("+11.11%"));
}

void TestScreens::lowStockOrders()
{
    createAccount();
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));
    const qint64 salt = makeIngredient(QStringLiteral("Salt"));
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    makeItem(farm, flour, 25 * kKg, 900);
    for (qint64 id : { flour, salt }) {
        Ingredient i = m_services->ingredients().get(id);
        i.reorderLevel = 10 * kKg;
        if (id == flour)
            i.supplierId = farm;
        m_services->ingredients().update(i);
    }

    LowStockTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "lowStockTable");
    QCOMPARE(rowCount(table), 2);
    QCOMPARE(cellText(table, 0, 4), QStringLiteral("Fresh Farm"));
    find<QPushButton>(&tab, "createOrders")->click();
    const QString message = find<QLabel>(&tab, "message")->text();
    QVERIFY(message.contains(QStringLiteral("PO-")));
    QVERIFY(message.contains(QStringLiteral("Salt")));
    const QList<PurchaseOrder> orders = m_services->orders().list();
    QCOMPARE(orders.size(), 1);
    QCOMPARE(orders.first().lines.first().packs, qint64(1000)); // 20 kg suggested: one 25 kg bag
}

void TestScreens::priceAlertSetting()
{
    createAccount();
    SettingsPage page(*m_services);
    page.show();
    QLineEdit *alert = find<QLineEdit>(&page, "priceAlert");
    QCOMPARE(alert->text(), QStringLiteral("5"));
    alert->setText(QStringLiteral("2.5"));
    find<QPushButton>(&page, "savePriceAlert")->click();
    QCOMPARE(m_services->settings().priceAlertBasisPoints(), 250);
    alert->setText(QStringLiteral("0"));
    find<QPushButton>(&page, "savePriceAlert")->click();
    QCOMPARE(m_services->settings().priceAlertBasisPoints(), 250);
}

// --- Step 4 ---

void TestScreens::dishDialog()
{
    createAccount();
    const qint64 fish = makeIngredient(QStringLiteral("Fish"));
    m_services->stock().addOpeningStock(fish, localToday(m_clock).addDays(-1), 10 * kKg, 1000, QString()); // 100 per kg

    DishDialog dialog(*m_services, 0);
    dialog.show();
    find<QLineEdit>(&dialog, "name")->setText(QStringLiteral("Steamed fish"));
    chooseText(find<QComboBox>(&dialog, "category"), QStringLiteral("Mains"));
    find<QLineEdit>(&dialog, "price")->setText(QStringLiteral("100"));
    // 200 g at 80% yield uses 250 g: NT$ 25 a portion, 25% of the price.
    dialog.editor()->addLine(ComponentKind::Ingredient, fish, QStringLiteral("0.2"), QStringLiteral("80"));
    QLabel *costing = find<QLabel>(&dialog, "costing");
    QVERIFY2(costing->text().contains(QStringLiteral("Cost per portion: NT$ 25")), qPrintable(costing->text()));
    QVERIFY(costing->text().contains(QStringLiteral("Food cost: 25%")));
    QVERIFY(costing->text().contains(QStringLiteral("Gross margin: NT$ 75")));
    QVERIFY(!costing->text().contains(QStringLiteral("Above the target")));
    find<QLineEdit>(&dialog, "price")->setText(QStringLiteral("50"));
    QVERIFY(costing->text().contains(QStringLiteral("Above the target of 30%")));
    find<QLineEdit>(&dialog, "price")->setText(QStringLiteral("100"));

    // A quantity that isn't one is refused, and the dialog stays open.
    QTableWidget *table = find<QTableWidget>(&dialog, "recipeTable");
    table->item(0, 1)->setText(QStringLiteral("abc"));
    find<QPushButton>(&dialog, "save")->click();
    QVERIFY(dialog.isVisible());
    QVERIFY(isShown(find<QLabel>(&dialog, "message")));
    table->item(0, 1)->setText(QStringLiteral("200 g"));
    QCOMPARE(table->item(0, 4)->text(), QStringLiteral("0.25 kg"));
    find<QPushButton>(&dialog, "save")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));

    const Dish saved = m_services->menu().dish(dialog.dishId());
    QCOMPARE(saved.name, QStringLiteral("Steamed fish"));
    QCOMPARE(saved.price, 100LL);
    QCOMPARE(saved.categoryName, QStringLiteral("Mains"));
    QCOMPARE(saved.lines.size(), 1);
    QCOMPARE(saved.lines.first().quantity, 200000LL);
    QCOMPARE(saved.lines.first().yield, 8000);

    // Editing shows the recipe as saved.
    DishDialog edit(*m_services, saved.id);
    edit.show();
    QCOMPARE(edit.editor()->lineCount(), 1);
    QCOMPARE(find<QTableWidget>(&edit, "recipeTable")->item(0, 1)->text(), QStringLiteral("0.2"));
    QCOMPARE(find<QTableWidget>(&edit, "recipeTable")->item(0, 3)->text(), QStringLiteral("80"));
}

void TestScreens::prepDialog()
{
    createAccount();
    const qint64 tomato = makeIngredient(QStringLiteral("Tomatoes"));
    m_services->stock().addOpeningStock(tomato, localToday(m_clock).addDays(-1), 10 * kKg, 400, QString()); // 40 per kg

    PrepDialog dialog(*m_services, 0);
    dialog.show();
    find<QLineEdit>(&dialog, "name")->setText(QStringLiteral("Tomato sauce"));
    chooseData(find<QComboBox>(&dialog, "baseUnit"), int(BaseUnit::Millilitre));
    QCOMPARE(find<QComboBox>(&dialog, "displayUnit")->currentText(), QStringLiteral("L"));
    find<QLineEdit>(&dialog, "batchYield")->setText(QStringLiteral("2"));
    dialog.editor()->addLine(ComponentKind::Ingredient, tomato, QStringLiteral("1"));
    QLabel *costing = find<QLabel>(&dialog, "costing");
    QVERIFY2(costing->text().contains(QStringLiteral("Cost per batch: NT$ 40")), qPrintable(costing->text()));
    QVERIFY(costing->text().contains(QStringLiteral("Cost per L: NT$ 20")));
    find<QPushButton>(&dialog, "save")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    const PrepRecipe prep = m_services->menu().prep(dialog.prepId());
    QCOMPARE(prep.yieldQuantity, 2000000LL);
    QCOMPARE(prep.displayUnit, QStringLiteral("L"));

    // A dish can use it by volume; 100 ml of a NT$ 40 batch of 2 L is NT$ 2.
    DishDialog dish(*m_services, 0);
    dish.show();
    QComboBox *component = find<QComboBox>(&dish, "component");
    QVERIFY(component->findText(QStringLiteral("Tomato sauce (prep recipe)")) >= 0);
    find<QLineEdit>(&dish, "price")->setText(QStringLiteral("20"));
    dish.editor()->addLine(ComponentKind::Prep, prep.id, QStringLiteral("100 ml"));
    QVERIFY2(find<QLabel>(&dish, "costing")->text().contains(QStringLiteral("Cost per portion: NT$ 2 ")),
             qPrintable(find<QLabel>(&dish, "costing")->text()));

    // A prep recipe can't list itself, and how it is measured is fixed once it is used.
    PrepDialog edit(*m_services, prep.id);
    edit.show();
    QCOMPARE(find<QComboBox>(&edit, "component")->findText(QStringLiteral("Tomato sauce (prep recipe)")), -1);
    QVERIFY(find<QComboBox>(&edit, "baseUnit")->isEnabled());
    Dish pasta;
    pasta.name = QStringLiteral("Pasta");
    pasta.categoryId = m_services->menu().categories().first().id;
    pasta.price = 200;
    RecipeLine sauce;
    sauce.kind = ComponentKind::Prep;
    sauce.componentId = prep.id;
    sauce.quantity = 100000;
    pasta.lines << sauce;
    m_services->menu().createDish(pasta);
    PrepDialog used(*m_services, prep.id);
    used.show();
    QVERIFY(!find<QComboBox>(&used, "baseUnit")->isEnabled());

    PrepsTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "prepsTable");
    QCOMPARE(rowCount(table), 1);
    QCOMPARE(cellText(table, 0, 1), QStringLiteral("2 L"));
    QCOMPARE(cellText(table, 0, 2), QStringLiteral("NT$ 40"));
    QCOMPARE(cellText(table, 0, 3), QStringLiteral("NT$ 20 per L"));
    QCOMPARE(cellText(table, 0, 4), QStringLiteral("1 recipe"));
    table->selectRow(0);
    find<QPushButton>(&tab, "deletePrep")->click();
    QCOMPARE(rowCount(table), 1); // it is used, so it stays
}

void TestScreens::dishesTab()
{
    createAccount();
    const qint64 fish = makeIngredient(QStringLiteral("Fish"));
    m_services->stock().addOpeningStock(fish, localToday(m_clock).addDays(-1), 10 * kKg, 1000, QString());
    const qint64 mains = m_services->menu().categories().at(1).id;
    auto make = [&](const QString &name, qint64 price, qint64 grams) {
        Dish d;
        d.name = name;
        d.categoryId = mains;
        d.price = price;
        if (grams > 0) {
            RecipeLine line;
            line.componentId = fish;
            line.quantity = grams * 1000;
            d.lines << line;
        }
        return m_services->menu().createDish(d);
    };
    make(QStringLiteral("Fish soup"), 100, 200);    // 20%
    make(QStringLiteral("Grilled fish"), 100, 500); // 50%: above the target
    const qint64 rice = make(QStringLiteral("Rice"), 20, 0);

    DishesTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "dishesTable");
    QCOMPARE(rowCount(table), 3);
    QCOMPARE(cellText(table, 0, 0), QStringLiteral("Fish soup"));
    QCOMPARE(cellText(table, 0, 3), QStringLiteral("NT$ 20"));
    QCOMPARE(cellText(table, 0, 4), QStringLiteral("20%"));
    QCOMPARE(cellText(table, 0, 5), QStringLiteral("NT$ 80"));
    QCOMPARE(cellText(table, 1, 4), QStringLiteral("50%"));
    QVERIFY(cellText(table, 1, 6).contains(QStringLiteral("Above target")));
    QVERIFY(table->model()->index(1, 0).data(Qt::BackgroundRole).isValid());
    QVERIFY(!table->model()->index(0, 0).data(Qt::BackgroundRole).isValid());
    QCOMPARE(cellText(table, 2, 6), QStringLiteral("No recipe"));
    QVERIFY2(find<QLabel>(&tab, "summary")->text().contains(QStringLiteral("1 above the target food cost of 30%")),
             qPrintable(find<QLabel>(&tab, "summary")->text()));

    // Filter by category.
    QComboBox *filter = find<QComboBox>(&tab, "categoryFilter");
    chooseText(filter, QStringLiteral("Starters"));
    tab.refresh();
    QCOMPARE(rowCount(table), 0);
    chooseData(filter, 0);
    tab.refresh();
    QCOMPARE(rowCount(table), 3);

    // Deactivate, then delete a dish that was never sold.
    QVERIFY(ui::selectId(table, rice));
    find<QPushButton>(&tab, "toggleDish")->click();
    QVERIFY(!m_services->menu().dish(rice).active);
    QCOMPARE(rowCount(table), 2);
    find<QCheckBox>(&tab, "showInactive")->setChecked(true);
    QCOMPARE(rowCount(table), 3);
    QVERIFY(ui::selectId(table, rice));
    find<QPushButton>(&tab, "deleteDish")->click();
    QVERIFY(m_messages.last().contains(QStringLiteral("Delete Rice")));
    QCOMPARE(rowCount(table), 2);
}

void TestScreens::menuCategoriesTab()
{
    createAccount();
    MenuCategoriesTab tab(*m_services);
    tab.show();
    QListWidget *list = find<QListWidget>(&tab, "categories");
    QCOMPARE(list->count(), 4);
    QCOMPARE(list->item(0)->text(), QStringLiteral("Starters"));

    find<QLineEdit>(&tab, "name")->setText(QStringLiteral("Specials"));
    find<QPushButton>(&tab, "add")->click();
    QCOMPARE(list->count(), 5);
    QCOMPARE(list->currentItem()->text(), QStringLiteral("Specials"));
    find<QPushButton>(&tab, "moveUp")->click();
    QCOMPARE(list->item(3)->text(), QStringLiteral("Specials"));
    find<QLineEdit>(&tab, "name")->setText(QStringLiteral("Chef's specials"));
    find<QPushButton>(&tab, "rename")->click();
    QCOMPARE(list->item(3)->text(), QStringLiteral("Chef's specials"));

    // A category with dishes can only be deactivated.
    Dish d;
    d.name = QStringLiteral("Tea");
    d.categoryId = list->item(4)->data(Qt::UserRole).toLongLong(); // Drinks
    d.price = 30;
    m_services->menu().createDish(d);
    list->setCurrentRow(4);
    find<QPushButton>(&tab, "delete")->click();
    QCOMPARE(list->count(), 5);
    find<QPushButton>(&tab, "toggle")->click();
    QCOMPARE(list->item(4)->text(), QStringLiteral("Drinks (inactive)"));
    list->setCurrentRow(3);
    find<QPushButton>(&tab, "delete")->click();
    QCOMPARE(list->count(), 4);
}

void TestScreens::recipesPage()
{
    createAccount();
    RecipesPage page(*m_services);
    page.show();
    QCOMPARE(page.tabs()->count(), 3);
    for (int i = 0; i < page.tabs()->count(); ++i)
        page.tabs()->setCurrentIndex(i);
}

void TestScreens::billsTab()
{
    createAccount();
    const QDate today = localToday(m_clock);
    const qint64 noodles = makeIngredient(QStringLiteral("Noodles"));
    m_services->stock().addOpeningStock(noodles, today.addDays(-10), 10 * kKg, 1000, QString());
    Dish soup;
    soup.name = QStringLiteral("Noodle soup");
    soup.categoryId = m_services->menu().categories().at(1).id;
    soup.price = 150;
    RecipeLine line;
    line.componentId = noodles;
    line.quantity = 200000; // 200 g
    soup.lines << line;
    const qint64 soupId = m_services->menu().createDish(soup);
    Dish tea;
    tea.name = QStringLiteral("Tea");
    tea.categoryId = m_services->menu().categories().at(3).id;
    tea.price = 40;
    const qint64 teaId = m_services->menu().createDish(tea);
    const qint64 hall = m_services->rooms().addRoom(QStringLiteral("Main hall"));
    const qint64 table5 = m_services->rooms().addTable(hall, QStringLiteral("5"));

    SalesPage page(*m_services);
    page.show();
    BillsTab *tab = page.bills();
    QCOMPARE(tab->date(), today);
    QCOMPARE(find<QLabel>(tab, "billTitle")->text(), QStringLiteral("New bill 1"));
    QComboBox *dish = find<QComboBox>(tab, "dish");
    QSpinBox *quantity = find<QSpinBox>(tab, "quantity");
    QTableWidget *lines = find<QTableWidget>(tab, "billLines");

    // Dish, quantity, Enter: the line goes on, and the same dish again adds to it.
    chooseData(dish, soupId);
    quantity->setValue(3);
    QTest::keyClick(quantity, Qt::Key_Return);
    QCOMPARE(tab->lines().size(), 1);
    QCOMPARE(dish->currentData().toLongLong(), 0LL); // ready for the next dish
    chooseData(dish, soupId);
    find<QPushButton>(tab, "addLine")->click();
    QCOMPARE(tab->lines().first().quantity, 4LL);
    chooseData(dish, teaId);
    find<QPushButton>(tab, "addLine")->click();
    QCOMPARE(lines->rowCount(), 2);
    // Ctrl and +: one more of the line the cursor is on.
    lines->setCurrentCell(1, 0);
    QTest::keyClick(lines, Qt::Key_Plus, Qt::ControlModifier);
    QCOMPARE(tab->lines().at(1).quantity, 2LL);
    QCOMPARE(tab->totalText(), QStringLiteral("NT$ 680"));
    QCOMPARE(tab->owedText(), QStringLiteral("NT$ 680"));
    QVERIFY(tab->hasChanges());

    // FR-B4: unpaid, and no customer.
    QVERIFY(!tab->save());
    QVERIFY(tab->messageText().contains(QStringLiteral("isn't fully paid")));
    find<QPushButton>(tab, "allA")->click();
    QCOMPARE(find<QLineEdit>(tab, "paidA")->text(), QStringLiteral("680"));
    QCOMPARE(tab->owedText(), QStringLiteral("Nothing"));
    find<QPushButton>(tab, "saveBill")->click();
    QVERIFY2(tab->messageText().startsWith(QStringLiteral("Bill 1 saved")), qPrintable(tab->messageText()));
    const qint64 first = tab->billId();
    QVERIFY(first != 0);
    QVERIFY(!tab->hasChanges());
    QCOMPARE(m_services->ingredients().get(noodles).onHand, 10 * kKg - 800000);
    QTableView *list = find<QTableView>(tab, "billsTable");
    QCOMPARE(rowCount(list), 1);

    // Save and next: a bill at a table, then a new one is ready.
    tab->newBill();
    chooseData(find<QComboBox>(tab, "room"), hall);
    QComboBox *tables = find<QComboBox>(tab, "table");
    QCOMPARE(tables->count(), 2); // no table, and 5
    chooseData(tables, table5);
    chooseData(dish, teaId);
    find<QPushButton>(tab, "addLine")->click();
    find<QLineEdit>(tab, "paidA")->setText(QStringLiteral("40"));
    find<QPushButton>(tab, "saveNext")->click();
    QCOMPARE(rowCount(list), 2);
    QCOMPARE(cellText(list, 1, 1), QStringLiteral("Main hall, table 5"));
    QCOMPARE(tab->billId(), 0LL);
    QCOMPARE(find<QLabel>(tab, "billTitle")->text(), QStringLiteral("New bill 3"));

    // Clicking a bill in the list opens that bill, not the one chosen before.
    const qint64 second = m_services->bills().bills(today).at(1).id;
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualRect(list->model()->index(0, 1)).center());
    QCOMPARE(tab->billId(), first);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualRect(list->model()->index(1, 1)).center());
    QCOMPARE(tab->billId(), second);
    QCOMPARE(find<QLabel>(tab, "billTitle")->text(), QStringLiteral("Bill 2"));

    // Changing a bill: Delete takes off the line the cursor is on.
    QVERIFY(tab->openBill(first));
    QCOMPARE(tab->lines().size(), 2);
    lines->setCurrentCell(1, 0);
    QTest::keyClick(lines, Qt::Key_Delete);
    QCOMPARE(tab->lines().size(), 1);
    find<QLineEdit>(tab, "paidA")->setText(QStringLiteral("600"));
    QVERIFY(tab->save());
    QCOMPARE(m_services->sales().day(today).portions(), 5LL); // 4 soups and the other bill's tea

    // An extra charge: say what it is for and its price.
    tab->newBill();
    chooseData(dish, BillsTab::kExtraCharge);
    find<QPushButton>(tab, "addLine")->click();
    lines->item(0, 0)->setText(QStringLiteral("Room fee"));
    lines->item(0, 2)->setText(QStringLiteral("500"));
    QCOMPARE(tab->lines().first().description, QStringLiteral("Room fee"));
    QCOMPARE(tab->lines().first().priceA, 500LL);
    lines->item(0, 2)->setText(QStringLiteral("abc"));
    QVERIFY(!tab->save());
    lines->item(0, 2)->setText(QStringLiteral("500"));
    find<QLineEdit>(tab, "paidA")->setText(QStringLiteral("500"));
    QVERIFY(tab->save());
    QCOMPARE(m_services->sales().day(today).otherRevenue, 500LL);

    // Cancelling needs a reason.
    const qint64 fee = tab->billId();
    find<QPushButton>(tab, "cancelBill")->click();
    QVERIFY(!m_services->bills().bill(fee).cancelled);
    find<QLineEdit>(tab, "cancelReason")->setText(QStringLiteral("Not charged after all"));
    find<QPushButton>(tab, "cancelBill")->click();
    QVERIFY(m_services->bills().bill(fee).cancelled);
    QVERIFY(find<QLabel>(tab, "billTitle")->text().contains(QStringLiteral("cancelled")));
    QVERIFY(!find<QPushButton>(tab, "saveBill")->isEnabled());
    QCOMPARE(m_services->sales().day(today).otherRevenue, 0LL);
    QVERIFY(find<QLabel>(tab, "dayTotal")->text().startsWith(QStringLiteral("Day total, 2 bills")));

    // Leaving a bill with changes asks first.
    tab->newBill();
    chooseData(dish, teaId);
    find<QPushButton>(tab, "addLine")->click();
    m_answer = false;
    QVERIFY(!tab->goToDate(today.addDays(-1)));
    QCOMPARE(tab->date(), today);
    m_answer = true;
    QVERIFY(tab->goToDate(today.addDays(-1)));
    QCOMPARE(rowCount(list), 0);
}

void TestScreens::daySummary()
{
    createAccount();
    const QDate today = localToday(m_clock);
    Dish tea;
    tea.name = QStringLiteral("Tea");
    tea.categoryId = m_services->menu().categories().at(3).id;
    tea.price = 40;
    const qint64 teaId = m_services->menu().createDish(tea);
    const qint64 hall = m_services->rooms().addRoom(QStringLiteral("Main hall"));
    BillInput bill;
    bill.date = today.addDays(-2);
    bill.roomId = hall;
    bill.lines << m_services->bills().dishLine(teaId, 3);
    bill.paidNowA = 120;
    m_services->bills().save(bill);
    bill.roomId = 0;
    m_services->bills().save(bill);
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    m_services->stock().addOpeningStock(rice, today.addDays(-5), kKg, 100, QString());
    const qint64 count = m_services->counts().create(today.addDays(-1), CountScope::All, 0, QString());
    m_services->counts().post(count);

    SalesPage page(*m_services);
    page.show();
    DaySummaryTab *summary = page.summary();
    QVERIFY(summary);
    page.tabs()->setCurrentWidget(summary);
    summary->goToDate(today.addDays(-2));
    QTableWidget *table = find<QTableWidget>(summary, "salesTable");
    QCOMPARE(table->rowCount(), 2); // the category, and tea
    QCOMPARE(table->item(1, 1)->text(), QStringLiteral("6"));
    QCOMPARE(rowCount(find<QTableView>(summary, "roomTotals")), 2);
    QCOMPARE(summary->totalsText(), QStringLiteral("Portions: 6 | Dishes: NT$ 240 | Extra charges: NT$ 0 | Total: NT$ 240"));
    const QString status = find<QLabel>(summary, "status")->text();
    QVERIFY2(status.contains(QStringLiteral("Added up from 2 bills")), qPrintable(status));
    QVERIFY(status.contains(QStringLiteral("closes this day")));
    QCOMPARE(summary->calendar()->dateTextFormat(today.addDays(-2)).fontWeight(), int(QFont::Bold));

    // The bills of a closed day can be looked at, not changed.
    BillsTab *bills = page.bills();
    QVERIFY(bills->goToDate(today.addDays(-2)));
    QCOMPARE(rowCount(find<QTableView>(bills, "billsTable")), 2);
    QVERIFY(isShown(find<QLabel>(bills, "dayStatus")));
    QVERIFY(!find<QPushButton>(bills, "newBill")->isEnabled());
    QVERIFY(!find<QPushButton>(bills, "saveBill")->isEnabled());
    QVERIFY(bills->goToDate(today));
    QVERIFY(find<QPushButton>(bills, "saveBill")->isEnabled());
}

void TestScreens::countWarnsWithoutSales()
{
    createAccount();
    const QDate today = localToday(m_clock);
    makeIngredient(QStringLiteral("Rice"));
    NewCountDialog start(*m_services);
    start.show();
    QDateEdit *date = find<QDateEdit>(&start, "date");
    date->setDate(today.addDays(-1));
    QLabel *warning = find<QLabel>(&start, "salesWarning");
    QVERIFY(isShown(warning));
    QVERIFY(warning->text().contains(QStringLiteral("No sales have been entered")));

    SalesDayInput input;
    input.date = today.addDays(-1);
    m_services->sales().save(input);
    date->setDate(today.addDays(-2));
    date->setDate(today.addDays(-1));
    QVERIFY(!isShown(warning));

    const qint64 countId = m_services->counts().create(today, CountScope::All, 0, QString());
    CountDialog sheet(*m_services, countId);
    sheet.show();
    QVERIFY(isShown(find<QLabel>(&sheet, "salesWarning")));
    find<QPushButton>(&sheet, "post")->click();
    QVERIFY(m_messages.last().contains(QStringLiteral("No sales have been entered")));
    QVERIFY(!isShown(find<QLabel>(&sheet, "salesWarning"))); // posted
}

void TestScreens::targetFoodCostSetting()
{
    createAccount();
    SettingsPage page(*m_services);
    page.show();
    QLineEdit *target = find<QLineEdit>(&page, "targetFoodCost");
    QCOMPARE(target->text(), QStringLiteral("30"));
    target->setText(QStringLiteral("28.5"));
    find<QPushButton>(&page, "saveTargetFoodCost")->click();
    QCOMPARE(m_services->settings().targetFoodCostBasisPoints(), 2850);
    target->setText(QStringLiteral("abc"));
    find<QPushButton>(&page, "saveTargetFoodCost")->click();
    QCOMPARE(m_services->settings().targetFoodCostBasisPoints(), 2850);
}

// --- Step 5 ---

void TestScreens::paymentDialog()
{
    createAccount();
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    const qint64 bag = makeItem(farm, rice, 10 * kKg);
    const qint64 older = postDelivery(farm, bag, 1000, 900, 40);
    const qint64 newer = postDelivery(farm, bag, 1000, 600, 2);

    PaymentDialog dialog(*m_services, farm);
    dialog.show();
    QTableWidget *table = find<QTableWidget>(&dialog, "deliveriesTable");
    QCOMPARE(table->rowCount(), 2);
    QCOMPARE(table->item(0, 0)->text(), ReceiptService::number(older)); // oldest due first
    QVERIFY(table->item(0, 3)->text().contains(QStringLiteral("Overdue")));

    // The amount is spread oldest first as it is typed.
    find<QLineEdit>(&dialog, "amount")->setText(QStringLiteral("1,000"));
    QCOMPARE(table->item(0, 5)->text(), QStringLiteral("900"));
    QCOMPARE(table->item(1, 5)->text(), QStringLiteral("100"));
    QVERIFY2(dialog.summaryText().contains(QStringLiteral("Paid against deliveries: NT$ 1,000.")),
             qPrintable(dialog.summaryText()));

    // Chosen by hand: only the newer one, and the rest kept as credit.
    QVERIFY(dialog.setAllocation(older, QString()));
    QVERIFY(dialog.setAllocation(newer, QStringLiteral("600")));
    QVERIFY(dialog.summaryText().contains(QStringLiteral("Left as credit with the supplier: NT$ 400.")));
    find<QLineEdit>(&dialog, "amount")->setText(QStringLiteral("1,200")); // manual choices are kept
    QCOMPARE(table->item(1, 5)->text(), QStringLiteral("600"));
    find<QLineEdit>(&dialog, "amount")->setText(QStringLiteral("1,000"));
    chooseData(find<QComboBox>(&dialog, "method"), int(PaymentMethod::Cheque));
    find<QLineEdit>(&dialog, "reference")->setText(QStringLiteral("CHQ 1001"));
    find<QPushButton>(&dialog, "save")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));

    const Payment p = m_services->payments().get(dialog.paymentId());
    QCOMPARE(p.amount, 1000LL);
    QCOMPARE(p.method, PaymentMethod::Cheque);
    QCOMPARE(p.reference, QStringLiteral("CHQ 1001"));
    QCOMPARE(p.allocations.size(), 1);
    QCOMPARE(p.allocations.first().receiptId, newer);
    QCOMPARE(p.unallocated(), 400LL);

    // Too much against one delivery is refused, and the dialog stays open.
    PaymentDialog again(*m_services, farm);
    again.show();
    find<QLineEdit>(&again, "amount")->setText(QStringLiteral("5,000"));
    QVERIFY(again.setAllocation(older, QStringLiteral("5,000")));
    find<QPushButton>(&again, "save")->click();
    QVERIFY(again.isVisible());
    QVERIFY(isShown(find<QLabel>(&again, "message")));
}

void TestScreens::foreignPaymentDialog()
{
    createAccount();
    m_services->currencies().add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    qint64 rate = 0;
    parseRate(QStringLiteral("32"), &rate);
    m_services->currencies().saveRate(QStringLiteral("USD"), localToday(m_clock).addDays(-10), rate);
    const qint64 global = makeSupplier(QStringLiteral("Global Foods"), QStringLiteral("USD"));
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));
    const qint64 bag = makeItem(global, flour, 25 * kKg);
    postDelivery(global, bag, 1000, 10000, 3); // USD 100.00

    PaymentDialog dialog(*m_services, global);
    dialog.show();
    QCOMPARE(find<QComboBox>(&dialog, "currency")->currentData().toString(), QStringLiteral("USD"));
    QLineEdit *rateEdit = find<QLineEdit>(&dialog, "rate");
    QVERIFY(!rateEdit->isHidden() && isShown(rateEdit->parentWidget()));
    QCOMPARE(rateEdit->text(), QStringLiteral("32"));
    rateEdit->setText(QStringLiteral("31.5"));
    find<QCheckBox>(&dialog, "saveRate")->setChecked(true);
    find<QLineEdit>(&dialog, "amount")->setText(QStringLiteral("100"));
    find<QPushButton>(&dialog, "save")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    const Payment p = m_services->payments().get(dialog.paymentId());
    QCOMPARE(p.amount, 10000LL);
    QCOMPARE(p.amountHome, 3150LL);
    ExchangeRate saved;
    QVERIFY(m_services->currencies().rateOn(QStringLiteral("USD"), localToday(m_clock), &saved));
    QCOMPARE(saved.date, localToday(m_clock));

    // In the home currency there is no rate to enter.
    chooseData(find<QComboBox>(&dialog, "currency"), QStringLiteral("TWD"));
    QVERIFY(find<QLineEdit>(&dialog, "rate")->parentWidget()->isHidden());
}

void TestScreens::expenseDialog()
{
    createAccount();
    ExpenseDialog dialog(*m_services);
    dialog.show();
    chooseText(find<QComboBox>(&dialog, "category"), QStringLiteral("Utilities"));
    find<QLineEdit>(&dialog, "amount")->setText(QStringLiteral("2,500"));
    find<QPushButton>(&dialog, "save")->click();
    QVERIFY(dialog.isVisible()); // no description
    QVERIFY(isShown(find<QLabel>(&dialog, "message")));
    find<QLineEdit>(&dialog, "description")->setText(QStringLiteral("Electricity for October"));
    chooseData(find<QComboBox>(&dialog, "method"), int(PaymentMethod::BankTransfer));
    find<QPushButton>(&dialog, "save")->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    const Expense e = m_services->expenses().get(dialog.expenseId());
    QCOMPARE(e.categoryName, QStringLiteral("Utilities"));
    QCOMPARE(e.amount, 2500LL);
    QCOMPARE(e.method, PaymentMethod::BankTransfer);
    QCOMPARE(e.supplierId, 0LL);
}

void TestScreens::payablesTab()
{
    createAccount();
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    const qint64 bag = makeItem(farm, rice, 10 * kKg);
    const qint64 older = postDelivery(farm, bag, 1000, 900, 40);
    const qint64 newer = postDelivery(farm, bag, 1000, 600, 2);
    PaymentInput in;
    in.supplierId = farm;
    in.date = localToday(m_clock);
    in.currency = QStringLiteral("TWD");
    in.amount = 300;
    in.autoAllocate = false; // all credit
    m_services->payments().record(in);

    PayablesTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "payablesTable");
    QCOMPARE(rowCount(table), 2);
    QCOMPARE(cellText(table, 0, 0), ReceiptService::number(older));
    QCOMPARE(cellText(table, 0, 8), QStringLiteral("NT$ 900"));
    QVERIFY(cellText(table, 0, 9).startsWith(QStringLiteral("Overdue 10 day")));
    QVERIFY(table->model()->index(0, 0).data(Qt::BackgroundRole).isValid());
    QTableView *balances = find<QTableView>(&tab, "balancesTable");
    QCOMPARE(rowCount(balances), 1);
    QCOMPARE(cellText(balances, 0, 2), QStringLiteral("1,500"));
    QCOMPARE(cellText(balances, 0, 4), QStringLiteral("300"));
    QCOMPARE(cellText(balances, 0, 5), QStringLiteral("NT$ 1,200"));
    QVERIFY(find<QLabel>(&tab, "summary")->text().contains(QStringLiteral("1 overdue")));

    // Use the credit against the newer delivery.
    QVERIFY(ui::selectId(table, newer));
    find<QPushButton>(&tab, "useCredit")->click();
    QCOMPARE(m_services->payments().payable(newer).outstanding, 300LL);
    QCOMPARE(cellText(balances, 0, 4), QString());
    QVERIFY(find<QLabel>(&tab, "message")->text().contains(QStringLiteral("NT$ 300 of credit used")));
}

void TestScreens::paymentsTab()
{
    createAccount();
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    const qint64 bag = makeItem(farm, rice, 10 * kKg);
    const qint64 receipt = postDelivery(farm, bag, 1000, 900, 1);
    PaymentInput in;
    in.supplierId = farm;
    in.date = localToday(m_clock);
    in.currency = QStringLiteral("TWD");
    in.amount = 1000;
    const qint64 id = m_services->payments().record(in);

    PaymentsTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "paymentsTable");
    QCOMPARE(rowCount(table), 1);
    QCOMPARE(cellText(table, 0, 3), QStringLiteral("NT$ 1,000"));
    QCOMPARE(cellText(table, 0, 6), QStringLiteral("100"));
    table->selectRow(0);
    QVERIFY(find<QLabel>(&tab, "details")->text().contains(ReceiptService::number(receipt)));
    QVERIFY(find<QLabel>(&tab, "summary")->text().contains(QStringLiteral("Paid in the period: NT$ 1,000.")));

    // Voiding needs a reason.
    find<QPushButton>(&tab, "voidPayment")->click();
    QVERIFY(!m_services->payments().get(id).voided);
    find<QLineEdit>(&tab, "voidReason")->setText(QStringLiteral("Bank returned it"));
    QVERIFY(ui::selectId(table, id));
    find<QPushButton>(&tab, "voidPayment")->click();
    QVERIFY(m_messages.last().contains(QStringLiteral("Void PAY-00001")));
    QVERIFY(m_services->payments().get(id).voided);
    QCOMPARE(rowCount(table), 1); // still shown
    QVERIFY(cellText(table, 0, 7).contains(QStringLiteral("Voided: Bank returned it")));
    QVERIFY(find<QLabel>(&tab, "summary")->text().contains(QStringLiteral("Paid in the period: NT$ 0.")));
    find<QCheckBox>(&tab, "showVoided")->setChecked(false);
    QCOMPARE(rowCount(table), 0);
}

void TestScreens::expensesTab()
{
    createAccount();
    qint64 rent = 0;
    for (const ListItem &item : m_services->lists().items(ListKind::ExpenseCategory)) {
        if (item.name == QLatin1String("Rent"))
            rent = item.id;
    }
    ExpenseInput in;
    in.date = localToday(m_clock);
    in.categoryId = rent;
    in.description = QStringLiteral("Rent for November");
    in.currency = QStringLiteral("TWD");
    in.amount = 30000;
    const qint64 id = m_services->expenses().record(in);

    ExpensesTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "expensesTable");
    QCOMPARE(rowCount(table), 1);
    QCOMPARE(cellText(table, 0, 3), QStringLiteral("Rent for November"));
    QVERIFY(find<QLabel>(&tab, "summary")->text().contains(QStringLiteral("Rent NT$ 30,000")));
    table->selectRow(0);
    find<QLineEdit>(&tab, "voidReason")->setText(QStringLiteral("Entered twice"));
    find<QPushButton>(&tab, "voidExpense")->click();
    QVERIFY(m_services->expenses().get(id).voided);
    QCOMPARE(find<QLabel>(&tab, "summary")->text(), QStringLiteral("No expenses in the period."));
    chooseText(find<QComboBox>(&tab, "categoryFilter"), QStringLiteral("Wages"));
    tab.refresh();
    QCOMPARE(rowCount(table), 0);
}

void TestScreens::statementTab()
{
    createAccount();
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    const qint64 bag = makeItem(farm, rice, 10 * kKg);
    postDelivery(farm, bag, 1000, 900, 5);
    PaymentInput in;
    in.supplierId = farm;
    in.date = localToday(m_clock);
    in.currency = QStringLiteral("TWD");
    in.amount = 400;
    m_services->payments().record(in);

    StatementTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "statementTable");
    QCOMPARE(rowCount(table), 2);
    QCOMPARE(cellText(table, 0, 6), QStringLiteral("900"));
    QCOMPARE(cellText(table, 1, 6), QStringLiteral("500"));
    QVERIFY(find<QLabel>(&tab, "summary")->text().contains(QStringLiteral("Closing balance: NT$ 500.")));

    QString error;
    const QString csv = m_dir->filePath(QStringLiteral("statement.csv"));
    QVERIFY2(tab.exportCsv(csv, &error), qPrintable(error));
    QFile file(csv);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(file.readAll());
    QVERIFY(text.contains(QStringLiteral("Closing balance")));
    file.close();
    const QString pdf = m_dir->filePath(QStringLiteral("statement.pdf"));
    QVERIFY2(tab.exportPdf(pdf, &error), qPrintable(error));
    QVERIFY(QFileInfo(pdf).size() > 1000);
}

void TestScreens::financePage()
{
    createAccount();
    FinancePage page(*m_services);
    page.show();
    QCOMPARE(page.tabs()->count(), 4);
    for (int i = 0; i < page.tabs()->count(); ++i)
        page.tabs()->setCurrentIndex(i);
}

// --- Step 6 ---

void TestScreens::makeTradingDay()
{
    // A delivery that leaves flour low, a payable due soon, and two days of sales with a gap between.
    const QDate today = localToday(m_clock);
    const qint64 farm = makeSupplier(QStringLiteral("Fresh Farm"));
    Supplier s = m_services->suppliers().get(farm);
    s.paymentTerms = 5;
    m_services->suppliers().update(s);
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));
    Ingredient i = m_services->ingredients().get(flour);
    i.reorderLevel = 30 * kKg;
    m_services->ingredients().update(i);
    const qint64 bag = makeItem(farm, flour, 25 * kKg);
    postDelivery(farm, bag, 1000, 1000, 6);
    Dish bread;
    bread.name = QStringLiteral("Bread");
    bread.categoryId = m_services->menu().categories().first().id;
    bread.price = 50;
    RecipeLine line;
    line.componentId = flour;
    line.quantity = 100000; // 100 g: NT$ 4
    bread.lines << line;
    const qint64 breadId = m_services->menu().createDish(bread);
    for (int daysAgo : { 3, 1 }) {
        SalesDayInput in;
        in.date = today.addDays(-daysAgo);
        SalesLineInput sold;
        sold.dishId = breadId;
        sold.quantity = 10;
        sold.unitPrice = 50;
        in.lines << sold;
        m_services->sales().save(in);
    }
}

void TestScreens::homePage()
{
    createAccount();
    makeTradingDay();
    HomePage page(*m_services);
    page.show();
    QVERIFY2(ui::moneyText(find<QLabel>(&page, "revenueWeek")).contains(QStringLiteral("NT$")),
             qPrintable(ui::moneyText(find<QLabel>(&page, "revenueWeek"))));
    QCOMPARE(ui::moneyText(find<QLabel>(&page, "revenueToday")), QStringLiteral("NT$ 0"));
    QVERIFY(find<QLabel>(&page, "revenueTodayDetail")->text().startsWith(QStringLiteral("against NT$ 500 yesterday")));
    QCOMPARE(find<QLabel>(&page, "foodCost")->text(), QStringLiteral("8%"));
    QVERIFY2(find<QLabel>(&page, "foodCostDetail")->text().startsWith(QStringLiteral("of dish sales, target 30%")),
             qPrintable(find<QLabel>(&page, "foodCostDetail")->text()));
    QCOMPARE(rowCount(find<QTableView>(&page, "lowStock")), 1);
    QCOMPARE(rowCount(find<QTableView>(&page, "payablesDue")), 1);
    QVERIFY2(find<QLabel>(&page, "missingSales")->text().contains(toDateText(localToday(m_clock).addDays(-2))),
             qPrintable(find<QLabel>(&page, "missingSales")->text()));
    QVERIFY(find<QLabel>(&page, "drafts")->text().contains(QStringLiteral("Draft stock counts: 0")));

    QSignalSpy spy(&page, &HomePage::pageRequested);
    find<QPushButton>(&page, "goSales")->click();
    find<QPushButton>(&page, "goReports")->click();
    QCOMPARE(spy.count(), 2);
    QCOMPARE(spy.at(0).at(0).toInt(), int(MainWindow::PageDailySales));
    QCOMPARE(spy.at(1).at(0).toInt(), int(MainWindow::PageReports));
}

void TestScreens::reportsPage()
{
    createAccount();
    makeTradingDay();
    ReportsPage page(*m_services);
    page.show();
    QCOMPARE(page.currentReport(), ReportId::SalesSummary);
    QVERIFY(page.report().title.startsWith(QStringLiteral("RP-1")));
    QVERIFY(find<ChartView>(&page, "chart")->isVisible());
    QVERIFY(find<QTableView>(&page, "section0") != nullptr);

    // Every report opens.
    for (const ReportInfo &info : reportList()) {
        QVERIFY(page.selectReport(info.id));
        QCOMPARE(page.currentReport(), info.id);
        QVERIFY2(page.report().title.startsWith(info.code), qPrintable(info.title));
        QCOMPARE(find<QComboBox>(&page, "ingredient")->isVisible(), info.usesIngredient);
    }

    // The sales summary for a custom period, by week, exported.
    page.selectReport(ReportId::SalesSummary);
    page.setCustomPeriod(localToday(m_clock).addDays(-13), localToday(m_clock));
    page.setGrouping(Grouping::Week);
    QVERIFY(page.report().sections.first().rows.first().first().startsWith(QStringLiteral("Week of")));
    QCOMPARE(page.report().sections.first().rows.last().at(5), QStringLiteral("NT$ 1,000"));
    QString error;
    const QString csv = m_dir->filePath(QStringLiteral("report.csv"));
    QVERIFY2(page.exportCsv(csv, &error), qPrintable(error));
    QFile file(csv);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(QString::fromUtf8(file.readAll()).contains(QStringLiteral("RP-1 Sales summary")));
    file.close();
    const QString pdf = m_dir->filePath(QStringLiteral("report.pdf"));
    QVERIFY2(page.exportPdf(pdf, &error), qPrintable(error));
    QVERIFY(QFileInfo(pdf).size() > 1000);

    // A report that needs an ingredient.
    page.selectReport(ReportId::PriceComparison);
    QVERIFY(page.report().summary.first().contains(QStringLiteral("Choose an ingredient")));
    page.setIngredient(m_services->ingredients().list().first().id);
    QCOMPARE(page.report().sections.first().rows.size(), 1);

    // Every report can show its amounts in any of the three currencies, converted at the rate (2026-12-10).
    m_services->currencies().ensureFixedCurrencies();
    m_services->currencies().saveRate(m_services->currencies().second().code, localToday(m_clock).addDays(-30),
                                      320000000000LL); // 1 USD = 32 TWD
    page.refresh();
    page.selectReport(ReportId::SalesSummary);
    QPushButton *dollars = find<QPushButton>(&page, "currencyB");
    QVERIFY(dollars->isVisibleTo(&page));
    QCOMPARE(dollars->text(), QStringLiteral("外货1"));
    QCOMPARE(find<QPushButton>(&page, "currencyC")->text(), QStringLiteral("外货2"));
    QCOMPARE(page.report().sections.first().rows.last().at(5), QStringLiteral("1,000元"));
    dollars->click();
    QCOMPARE(page.currency(), 1);
    QCOMPARE(page.report().sections.first().rows.last().at(5), QStringLiteral("$ 31.25"));
    page.setCurrency(2); // 外货2 has no rate yet
    QVERIFY(page.report().notes.join(QLatin1Char(' ')).contains(QStringLiteral("no rate")));
}

void TestScreens::chartRendering()
{
    ReportChart chart;
    chart.kind = ReportChart::Bars;
    chart.title = QStringLiteral("Revenue");
    chart.labels << QStringLiteral("Mon") << QStringLiteral("Tue") << QStringLiteral("Wed");
    chart.seriesNames << QStringLiteral("This week") << QStringLiteral("Last week");
    chart.series << (QList<qint64>() << 1200 << -300 << 800) << (QList<qint64>() << 500 << ReportChart::kNoValue << 900);
    chart.unit = QStringLiteral("NT$");
    auto coloured = [](const QImage &image) {
        int count = 0;
        for (int y = 0; y < image.height(); y += 4) {
            for (int x = 0; x < image.width(); x += 4) {
                const QColor c = image.pixelColor(x, y);
                if (c.saturation() > 100)
                    ++count;
            }
        }
        return count;
    };
    const QImage bars = renderChart(chart, QSize(800, 300));
    QVERIFY(!bars.isNull());
    QVERIFY(coloured(bars) > 50);
    chart.kind = ReportChart::Lines;
    QVERIFY(coloured(renderChart(chart, QSize(800, 300))) > 10);
    // Nothing to chart draws only the message.
    ReportChart empty;
    empty.kind = ReportChart::Bars;
    QCOMPARE(coloured(renderChart(empty, QSize(400, 200))), 0);

    ChartView view;
    view.setChart(chart);
    view.resize(600, 240);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QVERIFY(!view.grab().isNull());
}

void TestScreens::tiersTab()
{
    createAccount();
    makeTradingDay();
    SupplierTiersTab tab(*m_services);
    tab.show();
    QTableWidget *table = find<QTableWidget>(&tab, "tiersTable");
    QCOMPARE(table->rowCount(), 3);
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("Gold"));
    QCOMPARE(table->item(0, 1)->text(), QStringLiteral("30"));
    QVERIFY(find<QLabel>(&tab, "currentTiers")->text().contains(QStringLiteral("Fresh Farm: Gold")));

    table->item(2, 1)->setText(QStringLiteral("abc"));
    find<QPushButton>(&tab, "saveTiers")->click();
    QVERIFY(isShown(find<QLabel>(&tab, "message")));
    QCOMPARE(m_services->reports().tiers().size(), 3);
    table->item(2, 1)->setText(QStringLiteral("30")); // the same as Gold
    find<QPushButton>(&tab, "saveTiers")->click();
    QVERIFY(find<QLabel>(&tab, "message")->text().contains(QStringLiteral("Two tiers start at 30%")));

    table->item(2, 1)->setText(QStringLiteral("5"));
    find<QPushButton>(&tab, "addTier")->click();
    QCOMPARE(table->rowCount(), 4);
    table->item(3, 0)->setText(QStringLiteral("Platinum"));
    table->item(3, 1)->setText(QStringLiteral("60"));
    find<QPushButton>(&tab, "saveTiers")->click();
    const QList<SupplierTier> tiers = m_services->reports().tiers();
    QCOMPARE(tiers.size(), 4);
    QCOMPARE(tiers.first().name, QStringLiteral("Platinum"));
    QCOMPARE(tiers.first().minShare, 6000);
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("Platinum")); // reloaded, highest first
    QVERIFY(find<QLabel>(&tab, "currentTiers")->text().contains(QStringLiteral("Fresh Farm: Platinum")));

    table->setCurrentCell(0, 0);
    find<QPushButton>(&tab, "removeTier")->click();
    QCOMPARE(table->rowCount(), 3);

    // The supplier list shows the tier too.
    SuppliersTab suppliers(*m_services);
    suppliers.show();
    QCOMPARE(cellText(find<QTableView>(&suppliers, "suppliersTable"), 0, 6), QStringLiteral("Platinum"));
}

// --- Step 7 ---

void TestScreens::backupTab()
{
    createAccount();
    makeIngredient(QStringLiteral("Rice"));
    m_services->backup().makeDailyBackup();
    BackupTab tab(*m_services);
    tab.show();
    QCOMPARE(rowCount(find<QTableView>(&tab, "backupsTable")), 1);
    QVERIFY(find<QLabel>(&tab, "backupFolder")->text().contains(QStringLiteral("last 30 are kept")));

    const QString folder = m_dir->filePath(QStringLiteral("usb"));
    QVERIFY(!tab.backUpTo(folder)); // no such folder yet
    QDir().mkpath(folder);
    QVERIFY(tab.backUpTo(folder));
    const QStringList made = QDir(folder).entryList(QStringList() << QStringLiteral("*.db"));
    QCOMPARE(made.size(), 1);
    const QString backup = QDir(folder).filePath(made.first());

    // A file that isn't a backup can't be restored.
    const QString junk = m_dir->filePath(QStringLiteral("junk.db"));
    QFile file(junk);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(1000, 'x'));
    file.close();
    QVERIFY(!tab.checkFile(junk));
    QVERIFY(find<QLabel>(&tab, "checkResult")->text().startsWith(QStringLiteral("This backup can't be restored")));
    QVERIFY(!find<QPushButton>(&tab, "restore")->isEnabled());
    QVERIFY(!tab.restore(kPassword));

    QVERIFY(tab.checkFile(backup));
    QVERIFY(find<QLabel>(&tab, "checkResult")->text().contains(QStringLiteral("Golden Dragon, signed in as manager")));
    QVERIFY(find<QPushButton>(&tab, "restore")->isEnabled());
    QSignalSpy spy(&tab, &BackupTab::restoreStaged);
    QVERIFY(!tab.restore(QStringLiteral("wrong password")));
    QCOMPARE(spy.count(), 0);
    m_answer = false; // the manager changes their mind
    QVERIFY(!tab.restore(kPassword));
    QVERIFY(!m_services->backup().hasStagedRestore());
    m_answer = true;
    QVERIFY(tab.restore(kPassword));
    QCOMPARE(spy.count(), 1);
    QVERIFY(m_services->backup().hasStagedRestore());
    QVERIFY(m_messages.last().contains(QStringLiteral("Replace all the data on this PC")));

    // In the main window, a staged restore asks the app to start again.
    MainWindow window(*m_services);
    QSignalSpy restart(&window, &MainWindow::restartRequested);
    BackupTab *inWindow = window.findChild<BackupTab *>();
    QVERIFY(inWindow);
    QVERIFY(inWindow->checkFile(backup));
    QVERIFY(inWindow->restore(kPassword));
    QCOMPARE(restart.count(), 1);
}

void TestScreens::demoDataButton()
{
    createAccount();
    BackupTab tab(*m_services);
    tab.show();
    QPushButton *demo = find<QPushButton>(&tab, "loadDemo");
    QVERIFY(demo->isEnabled());
    demo->click();
    QCOMPARE(m_services->ingredients().list().size(), 12);
    QVERIFY(!demo->isEnabled()); // only into an empty database

    // The home page and reports have something to show.
    HomePage home(*m_services);
    home.show();
    QVERIFY(rowCount(find<QTableView>(&home, "payablesDue")) > 0);
    ReportsPage reports(*m_services);
    reports.show();
    reports.selectReport(ReportId::DishPerformance);
    reports.setPeriod(PeriodPreset::ThisYear);
    QCOMPARE(reports.report().sections.first().rows.size(), 10); // nine dishes and the total
}

void TestScreens::auditTab()
{
    createAccount();
    makeIngredient(QStringLiteral("Brown sugar"));
    AuditTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "auditTable");
    QVERIFY(rowCount(table) >= 2);
    QCOMPARE(cellText(table, 0, 1), kUser); // who
    QCOMPARE(cellText(table, 0, 2), QStringLiteral("Ingredient added"));
    chooseData(find<QComboBox>(&tab, "action"), QString::fromLatin1(audit::FirstRun));
    QCOMPARE(rowCount(table), 1);
    QCOMPARE(cellText(table, 0, 2), QStringLiteral("First run"));
    chooseData(find<QComboBox>(&tab, "action"), QString());
    find<QLineEdit>(&tab, "search")->setText(QStringLiteral("sugar"));
    QCOMPARE(rowCount(table), 1);
    find<QLineEdit>(&tab, "search")->setText(QStringLiteral("nothing like this"));
    QCOMPARE(rowCount(table), 0);
    QCOMPARE(find<QLabel>(&tab, "summary")->text(), QStringLiteral("0 entries."));
}

// --- Step 8 ---

void TestScreens::themeFonts()
{
    // The built-in theme: two styles and three sizes (FR-T2).
    QCOMPARE(ui::themeFont(ui::FontStyle::Text, ui::FontSize::Normal).pointSizeF(), 10.0);
    QCOMPARE(ui::themeFont(ui::FontStyle::Heading, ui::FontSize::Large).pointSizeF(), 14.0);
    QCOMPARE(ui::themeFont(ui::FontStyle::Heading, ui::FontSize::Normal).weight(), int(QFont::Bold));
    QCOMPARE(ui::themeFont(ui::FontStyle::Text, ui::FontSize::Small).weight(), int(QFont::Normal));
    QCOMPARE(ui::headingLabel(QStringLiteral("x"))->font().pointSizeF(), 14.0);
    QCOMPARE(ui::hintLabel(QStringLiteral("x"))->font().pointSizeF(), 9.0);

    // One change in a theme.json beside the program changes every screen element that uses it.
    QTemporaryDir dir;
    QFile file(dir.filePath(QStringLiteral("theme.json")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{ \"fonts\": { \"heading\": { \"family\": \"Arial\", \"weight\": \"demibold\" } }, "
               "\"sizes\": { \"large\": 18 } }");
    file.close();
    QVERIFY(ui::loadTheme(dir.path()).isEmpty());
    const QFont heading = ui::headingLabel(QStringLiteral("x"))->font();
    QCOMPARE(heading.pointSizeF(), 18.0);
    QCOMPARE(heading.family(), QStringLiteral("Arial"));
    QCOMPARE(heading.weight(), int(QFont::DemiBold));
    QCOMPARE(ui::themeFont(ui::FontStyle::Text, ui::FontSize::Normal).pointSizeF(), 10.0); // the rest stays

    // Back to the built-in values, for the other tests.
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("{ \"fonts\": { \"heading\": { \"family\": \"Segoe UI\", \"weight\": \"bold\" } }, \"sizes\": { \"large\": 14 } }");
    file.close();
    ui::loadTheme(dir.path());
    QCOMPARE(ui::headingLabel(QStringLiteral("x"))->font().pointSizeF(), 14.0);
}

// --- Step 9 ---

void TestScreens::searchableLists()
{
    QWidget window;
    QVBoxLayout *layout = new QVBoxLayout(&window);
    QComboBox *combo = new QComboBox;
    combo->addItems(QStringList() << QStringLiteral("Fried rice") << QStringLiteral("Rice noodles")
                                  << QStringLiteral("Oolong tea") << QStringLiteral("Mango pudding"));
    QLineEdit *other = new QLineEdit;
    layout->addWidget(combo);
    layout->addWidget(other);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    // Every list becomes a search box when it is first shown (FR-X1).
    QVERIFY(combo->isEditable());
    QCompleter *completer = combo->completer();
    completer->setCompletionPrefix(QStringLiteral("RICE"));
    QCOMPARE(completer->completionCount(), 2); // anywhere in the name, ignoring capitals
    completer->setCompletionPrefix(QStringLiteral("tea"));
    QCOMPARE(completer->completionCount(), 1);

    QSignalSpy activated(combo, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated));
    // Typing part of one item and moving on chooses it.
    combo->lineEdit()->setText(QStringLiteral("pudd"));
    emit combo->lineEdit()->editingFinished();
    QCOMPARE(combo->currentIndex(), 3);
    QCOMPARE(activated.count(), 1);
    // Text that is no item puts back the chosen one.
    combo->lineEdit()->setText(QStringLiteral("pizza"));
    emit combo->lineEdit()->editingFinished();
    QCOMPARE(combo->currentIndex(), 3);
    QCOMPARE(combo->currentText(), QStringLiteral("Mango pudding"));
    // So does text that fits more than one item.
    combo->lineEdit()->setText(QStringLiteral("rice"));
    emit combo->lineEdit()->editingFinished();
    QCOMPARE(combo->currentIndex(), 3);
    // Choosing from the list.
    emit completer->activated(QStringLiteral("Oolong tea"));
    QCOMPARE(combo->currentIndex(), 2);
    QVERIFY(activated.count() >= 2);

    // Clicking into the box selects what it shows, so typing replaces the old choice instead of mixing with it.
    other->setFocus();
    QCoreApplication::processEvents();
    QTest::mouseClick(combo->lineEdit(), Qt::LeftButton, Qt::NoModifier, QPoint(30, 8));
    QCoreApplication::processEvents();
    QCOMPARE(combo->lineEdit()->selectedText(), QStringLiteral("Oolong tea"));
    QTest::keyClicks(combo->lineEdit(), QStringLiteral("mango"));
    QCOMPARE(combo->lineEdit()->text(), QStringLiteral("mango"));

    // The pickers used on every page are searchable too.
    createAccount();
    makeIngredient(QStringLiteral("Jasmine rice"));
    PriceComparisonTab tab(*m_services);
    tab.show();
    QVERIFY(find<QComboBox>(&tab, "ingredient")->isEditable());
}

void TestScreens::stepNumbers()
{
    using ui::InputHelper;
    QCOMPARE(InputHelper::stepNumber(QStringLiteral("2"), 1), QStringLiteral("3"));
    QCOMPARE(InputHelper::stepNumber(QStringLiteral(""), 1), QStringLiteral("1"));
    QCOMPARE(InputHelper::stepNumber(QStringLiteral(""), -1), QStringLiteral("0"));
    QCOMPARE(InputHelper::stepNumber(QStringLiteral("0"), -1), QStringLiteral("0")); // never below 0
    QCOMPARE(InputHelper::stepNumber(QStringLiteral("1.5"), 1), QStringLiteral("2.5"));
    QCOMPARE(InputHelper::stepNumber(QStringLiteral("0.5"), -1), QStringLiteral("0"));
    QCOMPARE(InputHelper::stepNumber(QStringLiteral("1.5 kg"), 1), QStringLiteral("2.5 kg"));
    QCOMPARE(InputHelper::stepNumber(QStringLiteral("250g"), -1), QStringLiteral("249g"));
    QCOMPARE(InputHelper::stepNumber(QStringLiteral("1,999"), 1), QStringLiteral("2,000"));
    QVERIFY(InputHelper::stepNumber(QStringLiteral("Fried rice"), 1).isNull());
}

void TestScreens::ctrlPlusMinus()
{
    QWidget window;
    QVBoxLayout *layout = new QVBoxLayout(&window);
    QLineEdit *quantity = new QLineEdit(QStringLiteral("2"));
    QSpinBox *spin = new QSpinBox;
    spin->setValue(5);
    QTableWidget *table = new QTableWidget(1, 1);
    table->setItem(0, 0, new QTableWidgetItem(QStringLiteral("3")));
    layout->addWidget(quantity);
    layout->addWidget(spin);
    layout->addWidget(table);
    window.show();
    QApplication::setActiveWindow(&window);
    QVERIFY(QTest::qWaitForWindowActive(&window));

    quantity->setFocus();
    QTest::keyClick(quantity, Qt::Key_Equal, Qt::ControlModifier);
    QCOMPARE(quantity->text(), QStringLiteral("3"));
    QTest::keyClick(quantity, Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(quantity->text(), QStringLiteral("4"));
    QTest::keyClick(quantity, Qt::Key_Minus, Qt::ControlModifier);
    QCOMPARE(quantity->text(), QStringLiteral("3"));

    spin->setFocus();
    QTest::keyClick(spin, Qt::Key_Equal, Qt::ControlModifier);
    QCOMPARE(spin->value(), 6);

    table->setFocus();
    table->setCurrentCell(0, 0);
    QTest::keyClick(table, Qt::Key_Minus, Qt::ControlModifier);
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("2"));
}

namespace {

// For the F5 hotkey: counts calls of refresh().
class RefreshCounter : public QWidget
{
    Q_OBJECT

public:
    int count = 0;

public slots:
    void refresh() { ++count; }
};

} // namespace

void TestScreens::hotkeys()
{
    QWidget window;
    QVBoxLayout *layout = new QVBoxLayout(&window);
    QPushButton *newThing = new QPushButton(QStringLiteral("New"));
    newThing->setObjectName(QStringLiteral("newThing"));
    QPushButton *saveThing = new QPushButton(QStringLiteral("Save"));
    saveThing->setObjectName(QStringLiteral("saveThing"));
    QPushButton *pdf = new QPushButton(QStringLiteral("PDF"));
    pdf->setObjectName(QStringLiteral("savePdf"));
    QPushButton *print = new QPushButton(QStringLiteral("Print"));
    print->setObjectName(QStringLiteral("print"));
    QLineEdit *search = new QLineEdit;
    search->setObjectName(QStringLiteral("search"));
    RefreshCounter *page = new RefreshCounter;
    QWidget *const widgets[] = { newThing, saveThing, pdf, print, search, page };
    for (QWidget *w : widgets)
        layout->addWidget(w);
    window.show();
    QApplication::setActiveWindow(&window);
    QVERIFY(QTest::qWaitForWindowActive(&window));
    QSignalSpy news(newThing, &QPushButton::clicked);
    QSignalSpy saves(saveThing, &QPushButton::clicked);
    QSignalSpy pdfs(pdf, &QPushButton::clicked);
    QSignalSpy prints(print, &QPushButton::clicked);

    // Buttons show their hotkey.
    QVERIFY(newThing->toolTip().contains(QStringLiteral("Ctrl+N")));
    QVERIFY(saveThing->toolTip().contains(QStringLiteral("Ctrl+S")));
    QVERIFY(!pdf->toolTip().contains(QStringLiteral("Ctrl+S")));

    // Keys go where the cursor is, as when typed.
    page->setFocusPolicy(Qt::StrongFocus);
    page->setFocus();
    QTest::keyClick(page, Qt::Key_N, Qt::ControlModifier);
    QCOMPARE(news.count(), 1);
    QTest::keyClick(page, Qt::Key_S, Qt::ControlModifier);
    QCOMPARE(saves.count(), 1);
    QCOMPARE(pdfs.count(), 0);
    QTest::keyClick(page, Qt::Key_P, Qt::ControlModifier);
    QCOMPARE(prints.count(), 1);
    QTest::keyClick(page, Qt::Key_F, Qt::ControlModifier);
    QCOMPARE(QApplication::focusWidget(), static_cast<QWidget *>(search));
    QTest::keyClick(search, Qt::Key_F5);
    QCOMPARE(page->count, 1);
    // A hidden button isn't clicked.
    newThing->hide();
    QVERIFY(!ui::InputHelper::runHotkey(ui::InputHelper::Hotkey::New, &window));

    // In a dialog, its Save button wins.
    createAccount();
    SupplierDialog dialog(*m_services, 0);
    dialog.show();
    find<QLineEdit>(&dialog, "name")->setText(QStringLiteral("Hotkey Foods"));
    QVERIFY(ui::InputHelper::runHotkey(ui::InputHelper::Hotkey::Save, &dialog));
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(m_services->suppliers().list().size(), 1);

    // On a real page: Ctrl+N starts a new item, without opening a window here.
    SuppliersPage suppliers(*m_services);
    suppliers.show();
    QVERIFY(find<QPushButton>(&suppliers, "newSupplier")->toolTip().contains(QStringLiteral("Ctrl+N")));
}

void TestScreens::hotkeyGuide()
{
    ui::HotkeyGuide guide;
    guide.show();
    QVERIFY(guide.rowCount() >= 13);
    QTableWidget *table = find<QTableWidget>(&guide, "hotkeys");
    bool hasSave = false;
    for (int row = 0; row < table->rowCount(); ++row)
        hasSave = hasSave || (table->item(row, 0) && table->item(row, 0)->text() == QStringLiteral("Ctrl+S"));
    QVERIFY(hasSave);
    createAccount();
    MainWindow window(*m_services);
    QVERIFY(find<QPushButton>(&window, "hotkeysButton") != nullptr);
}

void TestScreens::themeLook()
{
    // Every colour the style sheet names is in theme.json.
    const QString qss = ui::styleSheet();
    QVERIFY(qss.contains(QStringLiteral("QPushButton")));
    QVERIFY2(!qss.contains(QLatin1Char('@')), "style.qss names a colour that theme.json lacks");
    QCOMPARE(ui::themeColor(QStringLiteral("primary")), QColor(QStringLiteral("#E8590C")));
    QCOMPARE(ui::themeColor(QStringLiteral("no such colour")), ui::themeColor(QStringLiteral("text")));
    QVERIFY(ui::chartColor(0).isValid());
    QVERIFY(!ui::themeIcon(QStringLiteral("home")).isNull());
    QVERIFY(ui::themeIcon(QStringLiteral("no such icon")).isNull());
    QCOMPARE(ui::logoPixmap(32).width(), 32);

    QCOMPARE(ui::buttonVariant(QStringLiteral("saveBill")), QStringLiteral("primary"));
    QCOMPARE(ui::buttonVariant(QStringLiteral("newCustomer")), QStringLiteral("primary"));
    QCOMPARE(ui::buttonVariant(QStringLiteral("savePdf")), QString());
    QCOMPARE(ui::buttonVariant(QStringLiteral("deleteRoom")), QStringLiteral("danger"));
    QCOMPARE(ui::buttonVariant(QStringLiteral("voidPayment")), QStringLiteral("danger"));
    QCOMPARE(ui::buttonVariant(QStringLiteral("lockButton")), QStringLiteral("ghost"));
    QCOMPARE(ui::buttonVariant(QStringLiteral("addCustomer")), QString());
    QCOMPARE(ui::buttonVariant(QStringLiteral("edit")), QString());

    // Buttons get their look as they are shown, even when named late; messages show as errors or successes.
    QWidget form;
    QVBoxLayout *layout = new QVBoxLayout(&form);
    QPushButton *save = new QPushButton(QStringLiteral("Save"));
    layout->addWidget(save);
    save->ensurePolished();
    save->setObjectName(QStringLiteral("save"));
    QPushButton *remove = new QPushButton(QStringLiteral("Delete"));
    remove->setObjectName(QStringLiteral("deleteDish"));
    layout->addWidget(remove);
    QLabel *message = ui::messageLabel();
    layout->addWidget(message);
    form.show();
    QCoreApplication::processEvents();
    QCOMPARE(save->property("variant").toString(), QStringLiteral("primary"));
    QCOMPARE(remove->property("variant").toString(), QStringLiteral("danger"));
    ui::setMessage(message, QStringLiteral("Wrong"));
    QCOMPARE(message->property("kind").toString(), QStringLiteral("error"));
    ui::setMessage(message, QStringLiteral("Saved"), false);
    QCOMPARE(message->property("kind").toString(), QStringLiteral("success"));

    // A label with an Alt key is given the box beside it, so the "&" shows as an underline, not as itself.
    QWidget row;
    QHBoxLayout *rowLayout = new QHBoxLayout(&row);
    QLabel *label = ui::plainLabel(QStringLiteral("Target &food cost:"));
    QLineEdit *box = new QLineEdit;
    rowLayout->addWidget(label);
    rowLayout->addWidget(box);
    row.show();
    QCoreApplication::processEvents();
    QCOMPARE(label->buddy(), static_cast<QWidget *>(box));

    // Each page has its icon in the sidebar.
    createAccount();
    MainWindow window(*m_services);
    QListWidget *navigation = find<QListWidget>(&window, "navigation");
    for (int row = 0; row < navigation->count(); ++row)
        QVERIFY(!navigation->item(row)->icon().isNull());
}

// --- Step 10 ---

void TestScreens::usersTab()
{
    createAccount();
    UsersTab tab(*m_services);
    tab.show();
    QTableView *table = find<QTableView>(&tab, "usersTable");
    QCOMPARE(rowCount(table), 1);
    QCOMPARE(cellText(table, 0, 1), QStringLiteral("Admin"));

    UserDialog add(*m_services, 0);
    add.show();
    find<QLineEdit>(&add, "username")->setText(QStringLiteral("mary"));
    chooseData(find<QComboBox>(&add, "role"), int(Role::Clerk));
    find<QLineEdit>(&add, "password")->setText(QStringLiteral("noodles 123"));
    find<QLineEdit>(&add, "passwordAgain")->setText(QStringLiteral("noodles 12"));
    find<QPushButton>(&add, "save")->click();
    QVERIFY(add.isVisible()); // the two passwords differ
    find<QLineEdit>(&add, "passwordAgain")->setText(QStringLiteral("noodles 123"));
    find<QPushButton>(&add, "save")->click();
    QCOMPARE(add.result(), int(QDialog::Accepted));
    tab.refresh();
    QCOMPARE(rowCount(table), 2);
    QVERIFY(ui::selectId(table, add.userId()));
    QCOMPARE(cellText(table, 1, 1), QStringLiteral("Clerk"));

    find<QPushButton>(&tab, "changeRole")->click();
    QCOMPARE(m_services->account().user(add.userId()).role, Role::Admin);
    QVERIFY(ui::selectId(table, add.userId()));
    find<QPushButton>(&tab, "toggleUser")->click();
    QVERIFY(!m_services->account().user(add.userId()).active);
    // The signed-in admin can't take away their own access.
    QVERIFY(ui::selectId(table, m_services->account().currentUser().id));
    find<QPushButton>(&tab, "toggleUser")->click();
    QVERIFY(find<QLabel>(&tab, "message")->text().contains(QStringLiteral("your own account")));

    UserDialog password(*m_services, add.userId());
    password.show();
    find<QLineEdit>(&password, "password")->setText(QStringLiteral("rice bowl 1"));
    find<QLineEdit>(&password, "passwordAgain")->setText(QStringLiteral("rice bowl 1"));
    find<QPushButton>(&password, "save")->click();
    QCOMPARE(password.result(), int(QDialog::Accepted));

    // What clerks can use: the default is ticked, and an admin changes it.
    QVERIFY(find<QCheckBox>(&tab, "access_sales")->isChecked());
    QVERIFY(find<QCheckBox>(&tab, "access_customers")->isChecked());
    QVERIFY(!find<QCheckBox>(&tab, "access_reports")->isChecked());
    QVERIFY(!find<QCheckBox>(&tab, "access_change_prices")->isChecked());
    find<QCheckBox>(&tab, "access_customers")->setChecked(false);
    find<QCheckBox>(&tab, "access_reports")->setChecked(true);
    find<QCheckBox>(&tab, "access_change_prices")->setChecked(true);
    find<QPushButton>(&tab, "saveClerkAccess")->click();
    QCOMPARE(m_services->account().clerkAccess(), QStringList() << QStringLiteral("sales") << QStringLiteral("reports")
                                                                << QStringLiteral("change_prices"));
    // Not without a page.
    for (const QString &page : AccountService::clerkPages())
        find<QCheckBox>(&tab, qPrintable(QStringLiteral("access_") + page))->setChecked(false);
    find<QPushButton>(&tab, "saveClerkAccess")->click();
    QVERIFY(find<QLabel>(&tab, "message")->text().contains(QStringLiteral("at least one page")));
    QVERIFY(find<QCheckBox>(&tab, "access_reports")->isChecked()); // as saved
}

void TestScreens::clerkWindow()
{
    createAccount();
    m_services->account().addUser(QStringLiteral("mary"), Role::Clerk, QStringLiteral("noodles 123"),
                                  QStringLiteral("noodles 123"));
    m_services->account().signOut();
    int wait = 0;
    QCOMPARE(m_services->account().signIn(QStringLiteral("mary"), QStringLiteral("noodles 123"), &wait),
             AccountService::Result::Ok);

    MainWindow window(*m_services);
    window.show();
    // FR-U4: a clerk only sees the pages for bills and customers.
    QListWidget *navigation = find<QListWidget>(&window, "navigation");
    QCOMPARE(window.currentPage(), int(MainWindow::PageDailySales));
    for (int page = 0; page < MainWindow::PageCount; ++page) {
        const bool allowed = page == MainWindow::PageDailySales || page == MainWindow::PageCustomers;
        QCOMPARE(window.canSee(page), allowed);
        QCOMPARE(navigation->isRowHidden(page), !allowed);
    }
    window.showPage(MainWindow::PageReports);
    QCOMPARE(window.currentPage(), int(MainWindow::PageDailySales));
    QVERIFY(window.findChild<ReportsPage *>() == nullptr); // not even built
    QVERIFY(window.findChild<FinancePage *>() == nullptr);
    QCOMPARE(window.findChild<UsersTab *>(), static_cast<UsersTab *>(nullptr));
    // No day summary for a clerk, and no voiding of customer payments.
    SalesPage *sales = qobject_cast<SalesPage *>(window.page(MainWindow::PageDailySales));
    QVERIFY(sales);
    QCOMPARE(sales->tabs()->count(), 1);
    QVERIFY(sales->summary() == nullptr);
    QVERIFY(!isShown(find<QPushButton>(window.page(MainWindow::PageCustomers), "voidPayment")));
}

void TestScreens::clerkAccessChosen()
{
    createAccount();
    m_services->account().addUser(QStringLiteral("mary"), Role::Clerk, QStringLiteral("noodles 123"),
                                  QStringLiteral("noodles 123"));
    m_services->account().setClerkAccess(QStringList() << QStringLiteral("customers") << QStringLiteral("reports")
                                                       << QStringLiteral("void_payments"));
    m_services->account().signOut();
    int wait = 0;
    QCOMPARE(m_services->account().signIn(QStringLiteral("mary"), QStringLiteral("noodles 123"), &wait),
             AccountService::Result::Ok);
    MainWindow window(*m_services);
    window.show();
    // The pages the admin chose, starting at the first of them; never Settings.
    QCOMPARE(window.currentPage(), int(MainWindow::PageCustomers));
    for (int page = 0; page < MainWindow::PageCount; ++page)
        QCOMPARE(window.canSee(page), page == MainWindow::PageCustomers || page == MainWindow::PageReports);
    QVERIFY(window.findChild<ReportsPage *>() != nullptr);
    QVERIFY(window.findChild<SalesPage *>() == nullptr);
    QVERIFY(isShown(find<QPushButton>(window.page(MainWindow::PageCustomers), "voidPayment")));

    QSignalSpy signOut(&window, &MainWindow::signOutRequested);
    find<QPushButton>(&window, "signOutButton")->click();
    QCOMPARE(signOut.count(), 1);
}

// --- Step 11 ---

void TestScreens::secondCurrency()
{
    createAccount();
    m_services->currencies().ensureFixedCurrencies();
    const QString usd = m_services->currencies().second().code;
    const QString cny = m_services->currencies().third().code;

    // Without today's rates, the home screen asks for them (FR-M4).
    {
        HomePage home(*m_services);
        home.show();
        QVERIFY(find<QLabel>(&home, "message")->text().contains(QStringLiteral("外货1 and 外货2")));
    }

    // A dish has a price in each of the three currencies (FR-M2).
    DishDialog dish(*m_services, 0);
    dish.show();
    find<QLineEdit>(&dish, "name")->setText(QStringLiteral("Fried rice"));
    chooseText(find<QComboBox>(&dish, "category"), QStringLiteral("Mains"));
    find<QLineEdit>(&dish, "price")->setText(QStringLiteral("150"));
    find<QPushButton>(&dish, "save")->click();
    QVERIFY(dish.isVisible()); // no price in 外货1
    QVERIFY(find<QLabel>(&dish, "message")->text().contains(QStringLiteral("外货1")));
    find<QLineEdit>(&dish, "priceB")->setText(QStringLiteral("5.00"));
    find<QLineEdit>(&dish, "priceC")->setText(QStringLiteral("x"));
    find<QPushButton>(&dish, "save")->click();
    QVERIFY(find<QLabel>(&dish, "message")->text().contains(QStringLiteral("外货2")));
    find<QLineEdit>(&dish, "priceC")->setText(QStringLiteral("35.50"));
    find<QPushButton>(&dish, "save")->click();
    QCOMPARE(dish.result(), int(QDialog::Accepted));
    QCOMPARE(m_services->menu().dish(dish.dishId()).priceB, 500LL);
    QCOMPARE(m_services->menu().dish(dish.dishId()).priceC, 3550LL);

    m_services->currencies().saveRate(usd, localToday(m_clock), 320000000000LL); // 1 USD = 32 TWD
    {
        HomePage home(*m_services);
        home.show();
        const QString message = find<QLabel>(&home, "message")->text();
        QVERIFY(message.contains(QStringLiteral("外货2")));
        QVERIFY(!message.contains(QStringLiteral("外货1")));
    }
    m_services->currencies().saveRate(cny, localToday(m_clock), 45000000000LL); // 1 CNY = 4.5 TWD
    HomePage home(*m_services);
    home.show();
    QVERIFY(!isShown(find<QLabel>(&home, "message")));
}

// --- Step 12 ---

void TestScreens::roomsTab()
{
    createAccount();
    RoomsTab tab(*m_services);
    tab.show();
    QListWidget *rooms = find<QListWidget>(&tab, "rooms");
    QListWidget *tables = find<QListWidget>(&tab, "tables");
    find<QLineEdit>(&tab, "roomName")->setText(QStringLiteral("Main hall"));
    find<QPushButton>(&tab, "addRoom")->click();
    find<QLineEdit>(&tab, "roomName")->setText(QStringLiteral("Room 8"));
    find<QPushButton>(&tab, "addRoom")->click();
    QCOMPARE(rooms->count(), 2);
    QCOMPARE(rooms->currentItem()->text(), QStringLiteral("Room 8"));

    find<QLineEdit>(&tab, "tableName")->setText(QStringLiteral("A1"));
    find<QSpinBox>(&tab, "seats")->setValue(4);
    find<QPushButton>(&tab, "addTable")->click();
    find<QLineEdit>(&tab, "tableName")->setText(QStringLiteral("A2"));
    find<QSpinBox>(&tab, "seats")->setValue(0);
    find<QPushButton>(&tab, "addTable")->click();
    QCOMPARE(tables->count(), 2);
    QCOMPARE(tables->item(0)->text(), QStringLiteral("A1 (4 seats)"));
    find<QPushButton>(&tab, "tableUp")->click(); // A2 is chosen
    QCOMPARE(tables->item(0)->text(), QStringLiteral("A2"));
    find<QLineEdit>(&tab, "tableName")->setText(QStringLiteral("a1"));
    find<QPushButton>(&tab, "changeTable")->click();
    QVERIFY(find<QLabel>(&tab, "message")->text().contains(QStringLiteral("already has a table")));
    find<QPushButton>(&tab, "toggleTable")->click();
    QVERIFY(tables->item(0)->text().contains(QStringLiteral("inactive")));
    find<QPushButton>(&tab, "deleteTable")->click();
    QCOMPARE(tables->count(), 1);

    find<QPushButton>(&tab, "roomUp")->click();
    QCOMPARE(m_services->rooms().rooms().first().name, QStringLiteral("Room 8"));
    m_answer = false;
    find<QPushButton>(&tab, "deleteRoom")->click();
    QCOMPARE(rooms->count(), 2);
    m_answer = true;
    find<QPushButton>(&tab, "deleteRoom")->click();
    QCOMPARE(rooms->count(), 1);
    QCOMPARE(m_services->rooms().rooms().size(), 1);
}

void TestScreens::customersPage()
{
    createAccount();
    Dish tea;
    tea.name = QStringLiteral("Tea");
    tea.categoryId = m_services->menu().categories().at(3).id;
    tea.price = 40;
    const qint64 teaId = m_services->menu().createDish(tea);

    CustomerDialog add(*m_services, 0);
    add.show();
    find<QPushButton>(&add, "save")->click();
    QVERIFY(add.isVisible()); // no name
    find<QLineEdit>(&add, "name")->setText(QStringLiteral("Mr Chen"));
    find<QLineEdit>(&add, "phone")->setText(QStringLiteral("0912 345 678"));
    find<QPushButton>(&add, "save")->click();
    QCOMPARE(add.result(), int(QDialog::Accepted));
    const qint64 chen = add.customerId();

    BillInput bill;
    bill.date = localToday(m_clock);
    bill.customerId = chen;
    bill.lines << m_services->bills().dishLine(teaId, 5); // 200, unpaid
    m_services->bills().save(bill);

    CustomersPage page(*m_services);
    page.show();
    QTableView *table = find<QTableView>(&page, "customersTable");
    QCOMPARE(rowCount(table), 1);
    QCOMPARE(cellText(table, 0, 2), QStringLiteral("NT$ 200"));
    QVERIFY(page.selectCustomer(chen));
    QCOMPARE(rowCount(find<QTableView>(&page, "unpaidBills")), 1);
    find<QLineEdit>(&page, "customerFilter")->setText(QStringLiteral("lin"));
    QVERIFY(table->isRowHidden(0));
    find<QLineEdit>(&page, "customerFilter")->clear();

    // Taking a payment shows what it pays and what is left as credit.
    CustomerPaymentDialog pay(*m_services, chen);
    pay.show();
    QTableWidget *bills = find<QTableWidget>(&pay, "billsToPay");
    QCOMPARE(bills->rowCount(), 1);
    find<QLineEdit>(&pay, "amountA")->setText(QStringLiteral("250"));
    QCOMPARE(bills->item(0, 3)->text(), QStringLiteral("NT$ 200"));
    QVERIFY2(pay.previewText().contains(QStringLiteral("Left over as credit: NT$ 50")), qPrintable(pay.previewText()));
    find<QLineEdit>(&pay, "amountA")->setText(QStringLiteral("abc"));
    find<QPushButton>(&pay, "save")->click();
    QVERIFY(pay.isVisible());
    find<QLineEdit>(&pay, "amountA")->setText(QStringLiteral("250"));
    find<QPushButton>(&pay, "save")->click();
    QCOMPARE(pay.result(), int(QDialog::Accepted));
    page.refresh();
    QCOMPARE(cellText(table, 0, 2), QString());
    QCOMPARE(cellText(table, 0, 3), QStringLiteral("NT$ 50"));
    QTableView *payments = find<QTableView>(&page, "customerPayments");
    QCOMPARE(rowCount(payments), 1);

    // The statement.
    StatementDialog statement(*m_services, chen);
    statement.show();
    QTableView *lines = find<QTableView>(&statement, "section0");
    QVERIFY(lines);
    QCOMPARE(rowCount(lines), 4); // brought forward, the bill, the payment, the end
    QCOMPARE(cellText(lines, 3, 5), QStringLiteral("NT$ 50"));

    // Voiding needs a reason; then the bill is owed again.
    QVERIFY(ui::selectId(payments, pay.paymentId()));
    find<QPushButton>(&page, "voidPayment")->click();
    QVERIFY(!m_services->customers().payment(pay.paymentId()).voided);
    find<QLineEdit>(&page, "voidReason")->setText(QStringLiteral("Cheque bounced"));
    QVERIFY(ui::selectId(payments, pay.paymentId()));
    find<QPushButton>(&page, "voidPayment")->click();
    QVERIFY(m_services->customers().payment(pay.paymentId()).voided);
    QCOMPARE(cellText(table, 0, 2), QStringLiteral("NT$ 200"));

    find<QPushButton>(&page, "toggleCustomer")->click();
    QVERIFY(!m_services->customers().customer(chen).active);
    QCOMPARE(rowCount(table), 0);
    find<QCheckBox>(&page, "showInactive")->setChecked(true);
    QCOMPARE(rowCount(table), 1);

    // Clicking a customer shows that customer, not the one chosen before.
    Customer lin;
    lin.name = QStringLiteral("Mrs Lin");
    const qint64 linId = m_services->customers().add(lin);
    page.refresh();
    QCOMPARE(rowCount(table), 2); // Mr Chen, Mrs Lin
    QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, table->visualRect(table->model()->index(1, 0)).center());
    QCOMPARE(page.selectedCustomer(), linId);
    QCOMPARE(find<QLabel>(&page, "detailTitle")->text(), QStringLiteral("Mrs Lin"));
    QCOMPARE(rowCount(find<QTableView>(&page, "unpaidBills")), 0);
    QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, table->visualRect(table->model()->index(0, 0)).center());
    QCOMPARE(find<QLabel>(&page, "detailTitle")->text(), QStringLiteral("Mr Chen, 0912 345 678"));
    QCOMPARE(rowCount(find<QTableView>(&page, "unpaidBills")), 1);

    // The same statement on the Reports page (RC-2).
    ReportsPage reports(*m_services);
    reports.show();
    QVERIFY(reports.selectReport(ReportId::CustomerStatement));
    QVERIFY(isShown(find<QComboBox>(&reports, "customer")));
    reports.setCustomer(chen);
    QCOMPARE(reports.report().sections.size(), 1);
    QVERIFY(reports.report().subtitle.startsWith(QStringLiteral("Mr Chen, 0912 345 678")));
}

// --- Step 13 ---

void TestScreens::statisticsScreens()
{
    createAccount();
    Dish tea;
    tea.name = QStringLiteral("Tea");
    tea.categoryId = m_services->menu().categories().at(3).id;
    tea.price = 40;
    const qint64 teaId = m_services->menu().createDish(tea);
    Customer c;
    c.name = QStringLiteral("Mr Chen");
    const qint64 chen = m_services->customers().add(c);
    BillInput bill;
    bill.date = localToday(m_clock).addDays(-45);
    bill.customerId = chen;
    bill.lines << m_services->bills().dishLine(teaId, 2);
    m_services->bills().save(bill);

    HomePage home(*m_services);
    home.show();
    QTableView *overdue = find<QTableView>(&home, "overdueCustomers");
    QCOMPARE(rowCount(overdue), 1);
    QCOMPARE(cellText(overdue, 0, 4), QStringLiteral("45"));

    ReportsPage reports(*m_services);
    reports.show();
    reports.setPeriod(PeriodPreset::ThisYear);
    reports.setCustomPeriod(localToday(m_clock).addDays(-60), localToday(m_clock));
    for (ReportId id : { ReportId::SalesByRoom, ReportId::MoneyReceived, ReportId::CustomerBalances }) {
        QVERIFY(reports.selectReport(id));
        QVERIFY(!reports.report().sections.isEmpty());
        QVERIFY(find<QTableView>(&reports, "section0"));
    }
    QCOMPARE(reports.report().sections.first().rows.size(), 2); // Mr Chen, and the total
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
    // As in the program: every list is searchable and the hotkeys work in every screen these tests open.
    rm::ui::InputHelper inputHelper;
    TestScreens test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_screens.moc"
