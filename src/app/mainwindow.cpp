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
#include "theme.h"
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
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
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

    // Section 3 of UI-DESIGN.md: the sidebar down the left, with the header and the page to its right.
    QWidget *central = new QWidget;
    QHBoxLayout *outer = new QHBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    QWidget *sidebar = new QWidget;
    sidebar->setObjectName(QStringLiteral("sidebar"));
    sidebar->setAttribute(Qt::WA_StyledBackground, true);
    sidebar->setFixedWidth(220);
    QVBoxLayout *side = new QVBoxLayout(sidebar);
    side->setContentsMargins(0, 0, 0, 0);
    side->setSpacing(0);
    QWidget *brand = new QWidget;
    brand->setObjectName(QStringLiteral("brand"));
    QHBoxLayout *brandLayout = new QHBoxLayout(brand);
    brandLayout->setContentsMargins(16, 16, 16, 16);
    brandLayout->setSpacing(10);
    QLabel *logo = new QLabel;
    logo->setPixmap(ui::logoPixmap(32));
    brandLayout->addWidget(logo);
    brandLayout->addWidget(ui::titleLabel(T("mainwindow.restaurant_manager")), 1);
    side->addWidget(brand);
    m_navigation = new QListWidget;
    m_navigation->setObjectName(QStringLiteral("navigation"));
    m_navigation->setIconSize(QSize(20, 20));
    m_navigation->setFrameShape(QFrame::NoFrame);
    side->addWidget(m_navigation, 1);
    QLabel *version = ui::hintLabel(T("mainwindow.version").arg(QCoreApplication::applicationVersion()));
    version->setObjectName(QStringLiteral("version"));
    version->setContentsMargins(18, 8, 16, 12);
    side->addWidget(version);
    outer->addWidget(sidebar);

    QWidget *column = new QWidget;
    QVBoxLayout *columnLayout = new QVBoxLayout(column);
    columnLayout->setContentsMargins(0, 0, 0, 0);
    columnLayout->setSpacing(0);

    // Header: the restaurant's name on the left; who is signed in and the buttons on the right.
    QWidget *header = new QWidget;
    header->setObjectName(QStringLiteral("header"));
    header->setAttribute(Qt::WA_StyledBackground, true);
    QHBoxLayout *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(20, 10, 16, 10);
    headerLayout->setSpacing(6);
    m_restaurant = ui::headingLabel(QString());
    m_restaurant->setObjectName(QStringLiteral("headerRestaurant"));
    headerLayout->addWidget(m_restaurant);
    headerLayout->addStretch(1);
    m_user = ui::plainLabel();
    m_user->setObjectName(QStringLiteral("userChip"));
    headerLayout->addWidget(m_user);
    headerLayout->addSpacing(8);
    auto headerButton = [](const QString &text, const char *name, const char *icon, const QString &tip) {
        QPushButton *button = new QPushButton(text);
        button->setObjectName(QLatin1String(name));
        button->setIcon(ui::themeIcon(QLatin1String(icon)));
        button->setToolTip(tip);
        button->setAutoDefault(false);
        return button;
    };
    QPushButton *hotkeysButton = headerButton(T("mainwindow.hotkeys"), "hotkeysButton", "hotkeys", T("mainwindow.hotkeys_tip"));
    connect(hotkeysButton, &QPushButton::clicked, this, [this]() {
        ui::HotkeyGuide guide(this);
        guide.exec();
    });
    headerLayout->addWidget(hotkeysButton);
    QPushButton *passwordButton =
        headerButton(T("mainwindow.password"), "passwordButton", "password", T("mainwindow.password_tip"));
    connect(passwordButton, &QPushButton::clicked, this, &MainWindow::changePassword);
    headerLayout->addWidget(passwordButton);
    QPushButton *signOutButton =
        headerButton(T("mainwindow.sign_out"), "signOutButton", "signout", T("mainwindow.sign_out_tip"));
    connect(signOutButton, &QPushButton::clicked, this, &MainWindow::signOutRequested);
    headerLayout->addWidget(signOutButton);
    QPushButton *lockButton = headerButton(T("mainwindow.lock"), "lockButton", "lock", T("mainwindow.lock_screen_ctrl_l"));
    headerLayout->addWidget(lockButton);
    columnLayout->addWidget(header);

    m_pages = new QStackedWidget;
    m_pages->setObjectName(QStringLiteral("pages"));
    columnLayout->addWidget(m_pages, 1);
    outer->addWidget(column, 1);
    setCentralWidget(central);

    // The pages, in the order of the Page enum.
    const QString names[PageCount] = {
        T("mainwindow.home"),       T("mainwindow.daily_sales"), T("mainwindow.customers"), T("mainwindow.ingredients_stock"),
        T("mainwindow.recipes_menu"), T("mainwindow.suppliers"),   T("mainwindow.purchasing"), T("mainwindow.finance"),
        T("mainwindow.reports"),    T("mainwindow.settings"),
    };
    SettingsPage *settingsPage = nullptr;
    for (int i = 0; i < PageCount; ++i) {
        // Line icons drawn in the sidebar's colours: brighter for the page shown.
        const char *const icons[PageCount] = { "home",      "sales",      "customers", "stock",   "recipes",
                                               "suppliers", "purchasing", "finance",   "reports", "settings" };
        m_navigation->addItem(new QListWidgetItem(
            ui::themeIcon(QLatin1String(icons[i]), QStringLiteral("sidebarText"), QStringLiteral("sidebarTextActive")),
            names[i]));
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
        // A page that doesn't fit the window scrolls, rather than squeezing its tables and boxes over each other.
        ui::FitScroll *scroll = new ui::FitScroll(page);
        scroll->setObjectName(QStringLiteral("pageScroll"));
        m_pages->addWidget(scroll);
        m_pageWidgets << page;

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

    // The first page the user may see.
    int first = PageHome;
    while (first < PageCount - 1 && !canSee(first))
        ++first;
    showPage(first);
    refreshHeader();
    restoreWindowState();
}

MainWindow::~MainWindow()
{
}

bool MainWindow::canSee(int page) const
{
    if (page < 0 || page >= PageCount)
        return false;
    if (m_services.account().isAdmin())
        return true;
    // The codes AccountService uses for the pages, in the order of the Page enum. Settings has none: admins only.
    const char *const codes[PageCount] = { "home",      "sales",      "customers", "stock",   "recipes",
                                           "suppliers", "purchasing", "finance",   "reports", nullptr };
    return codes[page] && m_services.account().may(QLatin1String(codes[page]));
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
    return m_pageWidgets.value(page);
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
