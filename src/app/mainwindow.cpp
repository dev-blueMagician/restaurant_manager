#include "mainwindow.h"
#include "texts.h"

#include "accountdialogs.h"
#include "backuptab.h"
#include "currenciestab.h"
#include "customerspage.h"
#include "error.h"
#include "financepage.h"
#include "homepage.h"
#include "inputhelper.h"
#include "liststab.h"
#include "reportspage.h"
#include "roomstab.h"
#include "tierstab.h"
#include "userstab.h"
#include "services.h"
#include "settingspage.h"
#include "stockpage.h"
#include "supplierspage.h"
#include "purchasingpage.h"
#include "recipespage.h"
#include "salespage.h"
#include "uihelpers.h"

#include <QMetaObject>
#include <QTabWidget>

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace rm {

MainWindow::MainWindow(Services &services, QWidget *parent)
    : QMainWindow(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("mainWindow"));
    setMinimumSize(960, 600);

    QWidget *central = new QWidget;
    QVBoxLayout *outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // Header: restaurant name on the left; who is signed in and the Lock button on the right.
    QWidget *header = new QWidget;
    header->setObjectName(QStringLiteral("header"));
    header->setAutoFillBackground(true);
    QPalette headerPalette = header->palette();
    headerPalette.setColor(QPalette::Window, headerPalette.color(QPalette::Window).darker(108));
    header->setPalette(headerPalette);
    QHBoxLayout *headerLayout = new QHBoxLayout(header);
    m_restaurant = ui::headingLabel(QString());
    m_restaurant->setObjectName(QStringLiteral("headerRestaurant"));
    headerLayout->addWidget(m_restaurant);
    headerLayout->addStretch(1);
    m_user = ui::plainLabel();
    headerLayout->addWidget(m_user);
    QPushButton *hotkeysButton = new QPushButton(T("mainwindow.hotkeys"));
    hotkeysButton->setObjectName(QStringLiteral("hotkeysButton"));
    hotkeysButton->setToolTip(T("mainwindow.hotkeys_tip"));
    hotkeysButton->setAutoDefault(false);
    connect(hotkeysButton, &QPushButton::clicked, this, [this]() {
        ui::HotkeyGuide guide(this);
        guide.exec();
    });
    headerLayout->addWidget(hotkeysButton);
    QPushButton *passwordButton = new QPushButton(T("mainwindow.password"));
    passwordButton->setObjectName(QStringLiteral("passwordButton"));
    passwordButton->setToolTip(T("mainwindow.password_tip"));
    passwordButton->setAutoDefault(false);
    connect(passwordButton, &QPushButton::clicked, this, &MainWindow::changePassword);
    headerLayout->addWidget(passwordButton);
    QPushButton *signOutButton = new QPushButton(T("mainwindow.sign_out"));
    signOutButton->setObjectName(QStringLiteral("signOutButton"));
    signOutButton->setToolTip(T("mainwindow.sign_out_tip"));
    signOutButton->setAutoDefault(false);
    connect(signOutButton, &QPushButton::clicked, this, &MainWindow::signOutRequested);
    headerLayout->addWidget(signOutButton);
    QPushButton *lockButton = new QPushButton(T("mainwindow.lock"));
    lockButton->setObjectName(QStringLiteral("lockButton"));
    lockButton->setToolTip(T("mainwindow.lock_screen_ctrl_l"));
    lockButton->setAutoDefault(false);
    headerLayout->addWidget(lockButton);
    outer->addWidget(header);

    QHBoxLayout *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    m_navigation = new QListWidget;
    m_navigation->setObjectName(QStringLiteral("navigation"));
    m_navigation->setFixedWidth(200);
    m_pages = new QStackedWidget;
    m_pages->setObjectName(QStringLiteral("pages"));
    body->addWidget(m_navigation);
    body->addWidget(m_pages, 1);
    outer->addLayout(body, 1);
    setCentralWidget(central);

    // The pages, in the order of the Page enum.
    const QString names[PageCount] = {
        T("mainwindow.home"),       T("mainwindow.daily_sales"), T("mainwindow.customers"), T("mainwindow.ingredients_stock"),
        T("mainwindow.recipes_menu"), T("mainwindow.suppliers"),   T("mainwindow.purchasing"), T("mainwindow.finance"),
        T("mainwindow.reports"),    T("mainwindow.settings"),
    };
    SettingsPage *settingsPage = nullptr;
    for (int i = 0; i < PageCount; ++i) {
        m_navigation->addItem(names[i]);
        QWidget *page = nullptr;
        if (!canSee(i)) {
            // FR-U4: a page the user may not see isn't even built, so its data is never read.
            page = new QWidget;
            m_navigation->setRowHidden(i, true);
        } else if (i == PageHome) {
            HomePage *home = new HomePage(services);
            connect(home, &HomePage::pageRequested, this, &MainWindow::showPage);
            page = home;
        } else if (i == PageReports) {
            page = new ReportsPage(services);
        } else if (i == PageSuppliers) {
            page = new SuppliersPage(services);
        } else if (i == PagePurchasing) {
            page = new PurchasingPage(services);
        } else if (i == PageDailySales) {
            page = new SalesPage(services);
        } else if (i == PageCustomers) {
            page = new CustomersPage(services);
        } else if (i == PageRecipes) {
            page = new RecipesPage(services);
        } else if (i == PageFinance) {
            page = new FinancePage(services);
        } else if (i == PageStock) {
            page = new StockPage(services);
        } else if (i == PageSettings) {
            settingsPage = new SettingsPage(services);
            QTabWidget *settingsTabs = new QTabWidget;
            settingsTabs->setObjectName(QStringLiteral("settingsTabs"));
            settingsTabs->addTab(settingsPage, T("mainwindow.general"));
            settingsTabs->addTab(new CurrenciesTab(services), T("mainwindow.currencies"));
            settingsTabs->addTab(new RoomsTab(services), T("mainwindow.rooms_tables"));
            settingsTabs->addTab(new ListsTab(services), T("mainwindow.lists"));
            settingsTabs->addTab(new SupplierTiersTab(services), T("mainwindow.supplier_tiers"));
            settingsTabs->addTab(new UsersTab(services), T("mainwindow.users"));
            BackupTab *backupTab = new BackupTab(services);
            connect(backupTab, &BackupTab::restoreStaged, this, &MainWindow::restartRequested);
            settingsTabs->addTab(backupTab, T("mainwindow.backup"));
            settingsTabs->addTab(new AuditTab(services), T("mainwindow.audit_log"));
            connect(settingsTabs, &QTabWidget::currentChanged, settingsTabs, [settingsTabs](int) {
                QMetaObject::invokeMethod(settingsTabs->currentWidget(), "refresh");
            });
            page = settingsTabs;
        }
        m_pages->addWidget(page);

        // Ctrl+1 to Ctrl+9, and Ctrl+0 for the tenth, open the pages.
        QShortcut *shortcut = new QShortcut(QKeySequence(Qt::CTRL + (i < 9 ? Qt::Key_1 + i : Qt::Key_0)), this);
        connect(shortcut, &QShortcut::activated, this, [this, i]() { showPage(i); });
    }

    connect(m_navigation, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    connect(lockButton, &QPushButton::clicked, this, &MainWindow::lockRequested);
    if (settingsPage) {
        connect(settingsPage, &SettingsPage::idleMinutesChanged, this, &MainWindow::idleMinutesChanged);
        connect(settingsPage, &SettingsPage::accountChanged, this, &MainWindow::refreshHeader);
    }

    showPage(canSee(PageHome) ? PageHome : PageDailySales);
    refreshHeader();
    restoreWindowState();
}

MainWindow::~MainWindow()
{
}

bool MainWindow::canSee(int page) const
{
    if (m_services.account().isAdmin())
        return true;
    return page == PageDailySales || page == PageCustomers;
}

void MainWindow::changePassword()
{
    ChangePasswordDialog dialog(m_services.account(), this);
    dialog.exec();
}

void MainWindow::showPage(int page)
{
    if (page < 0 || page >= PageCount || !canSee(page))
        return;
    m_navigation->setCurrentRow(page);
    m_pages->setCurrentIndex(page);
}

int MainWindow::currentPage() const
{
    return m_pages->currentIndex();
}

QWidget *MainWindow::page(int page) const
{
    return m_pages->widget(page);
}

void MainWindow::refreshHeader()
{
    QString restaurant, username;
    try {
        restaurant = m_services.settings().restaurantName();
        username = m_services.account().username();
    } catch (const Error &) {
    }
    m_restaurant->setText(restaurant);
    m_user->setText(T("mainwindow.signed_in_as").arg(username, roleName(m_services.account().currentUser().role)));
    setWindowTitle(restaurant.isEmpty() ? T("mainwindow.restaurant_manager")
                                        : T("mainwindow.restaurant_manager_2").arg(restaurant));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveWindowState();
    QMainWindow::closeEvent(event);
}

void MainWindow::restoreWindowState()
{
    QSettings state(m_services.uiStatePath(), QSettings::IniFormat);
    const QByteArray geometry = state.value(QStringLiteral("mainWindow/geometry")).toByteArray();
    if (geometry.isEmpty() || !restoreGeometry(geometry))
        resize(1200, 720);
}

void MainWindow::saveWindowState()
{
    QSettings state(m_services.uiStatePath(), QSettings::IniFormat);
    state.setValue(QStringLiteral("mainWindow/geometry"), saveGeometry());
}

} // namespace rm
