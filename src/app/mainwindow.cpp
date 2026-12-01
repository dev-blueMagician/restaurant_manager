#include "mainwindow.h"
#include "texts.h"

#include "backuptab.h"
#include "currenciestab.h"
#include "error.h"
#include "financepage.h"
#include "homepage.h"
#include "inputhelper.h"
#include "liststab.h"
#include "reportspage.h"
#include "tierstab.h"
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
        T("mainwindow.home"),      T("mainwindow.daily_sales"), T("mainwindow.ingredients_stock"), T("mainwindow.recipes_menu"), T("mainwindow.suppliers"),
        T("mainwindow.purchasing"), T("mainwindow.finance"),     T("mainwindow.reports"),             T("mainwindow.settings"),
    };
    SettingsPage *settingsPage = nullptr;
    for (int i = 0; i < PageCount; ++i) {
        m_navigation->addItem(names[i]);
        QWidget *page = nullptr;
        if (i == PageHome) {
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
            settingsTabs->addTab(new ListsTab(services), T("mainwindow.lists"));
            settingsTabs->addTab(new SupplierTiersTab(services), T("mainwindow.supplier_tiers"));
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

        // Ctrl+1 to Ctrl+9 open the pages.
        QShortcut *shortcut = new QShortcut(QKeySequence(Qt::CTRL + Qt::Key_1 + i), this);
        connect(shortcut, &QShortcut::activated, this, [this, i]() { showPage(i); });
    }

    connect(m_navigation, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    connect(lockButton, &QPushButton::clicked, this, &MainWindow::lockRequested);
    connect(settingsPage, &SettingsPage::idleMinutesChanged, this, &MainWindow::idleMinutesChanged);
    connect(settingsPage, &SettingsPage::accountChanged, this, &MainWindow::refreshHeader);

    showPage(PageHome);
    refreshHeader();
    restoreWindowState();
}

MainWindow::~MainWindow()
{
}

void MainWindow::showPage(int page)
{
    if (page < 0 || page >= PageCount)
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
    m_user->setText(T("mainwindow.signed_in_as").arg(username));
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
