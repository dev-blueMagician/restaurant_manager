#include "homepage.h"

#include "clock.h"
#include "currencies.h"
#include "decimal.h"
#include "error.h"
#include "mainwindow.h"
#include "payments.h"
#include "pickers.h"
#include "reports.h"
#include "services.h"
#include "settings.h"
#include "uihelpers.h"

#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

namespace {

QLabel *figureLabel()
{
    QLabel *label = ui::plainLabel();
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * 1.2);
    label->setFont(font);
    label->setWordWrap(true);
    return label;
}

QGroupBox *box(const QString &title, QWidget *content, QLabel **titleLabel = nullptr)
{
    QGroupBox *group = new QGroupBox(title);
    QVBoxLayout *layout = new QVBoxLayout(group);
    if (titleLabel) {
        *titleLabel = ui::plainLabel();
        (*titleLabel)->setWordWrap(true);
        layout->addWidget(*titleLabel);
    }
    layout->addWidget(content);
    return group;
}

QString comparison(const QString &previousName, qint64 current, qint64 previous, const Currency &home)
{
    QString text = HomePage::tr("%1 against %2 %3").arg(ui::money(home, current), ui::money(home, previous), previousName);
    if (previous > 0)
        text += QStringLiteral(" (%1)").arg(ui::percentText(mulDiv(current - previous, 10000, previous)));
    return text;
}

} // namespace

HomePage::HomePage(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("homePage"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->addWidget(ui::headingLabel(tr("Home")));

    QHBoxLayout *figures = new QHBoxLayout;
    m_today = figureLabel();
    m_today->setObjectName(QStringLiteral("revenueToday"));
    m_week = figureLabel();
    m_week->setObjectName(QStringLiteral("revenueWeek"));
    m_month = figureLabel();
    m_month->setObjectName(QStringLiteral("revenueMonth"));
    m_foodCost = figureLabel();
    m_foodCost->setObjectName(QStringLiteral("foodCost"));
    figures->addWidget(box(tr("Revenue today"), m_today), 1);
    figures->addWidget(box(tr("This week"), m_week), 1);
    figures->addWidget(box(tr("This month"), m_month), 1);
    figures->addWidget(box(tr("Food cost this month"), m_foodCost), 1);
    layout->addLayout(figures);

    QGridLayout *grid = new QGridLayout;
    m_lowStock = ui::tableView();
    m_lowStock->setObjectName(QStringLiteral("lowStock"));
    m_lowStockModel = new QStandardItemModel(this);
    m_lowStockModel->setHorizontalHeaderLabels(QStringList() << tr("Ingredient") << tr("On hand") << tr("Reorder level")
                                                             << tr("Suggested order"));
    m_lowStock->setModel(m_lowStockModel);
    grid->addWidget(box(tr("Low stock"), m_lowStock, &m_lowStockTitle), 0, 0);
    m_payables = ui::tableView();
    m_payables->setObjectName(QStringLiteral("payablesDue"));
    m_payablesModel = new QStandardItemModel(this);
    m_payablesModel->setHorizontalHeaderLabels(QStringList() << tr("Supplier") << tr("Delivery") << tr("Due")
                                                             << tr("Still owed") << tr("Status"));
    m_payables->setModel(m_payablesModel);
    grid->addWidget(box(tr("Payables overdue or due within 7 days"), m_payables, &m_payablesTitle), 0, 1);
    m_prices = ui::tableView();
    m_prices->setObjectName(QStringLiteral("priceRises"));
    m_pricesModel = new QStandardItemModel(this);
    m_pricesModel->setHorizontalHeaderLabels(QStringList() << tr("Date") << tr("Supplier") << tr("Ingredient")
                                                           << tr("Change"));
    m_prices->setModel(m_pricesModel);
    grid->addWidget(box(tr("Price rises in the last 30 days"), m_prices, &m_pricesTitle), 1, 0);

    QWidget *other = new QWidget;
    QVBoxLayout *otherLayout = new QVBoxLayout(other);
    otherLayout->setContentsMargins(0, 0, 0, 0);
    m_missingSales = ui::plainLabel();
    m_missingSales->setObjectName(QStringLiteral("missingSales"));
    m_missingSales->setWordWrap(true);
    otherLayout->addWidget(m_missingSales);
    m_drafts = ui::plainLabel();
    m_drafts->setObjectName(QStringLiteral("drafts"));
    m_drafts->setWordWrap(true);
    otherLayout->addWidget(m_drafts);
    QGridLayout *buttons = new QGridLayout;
    QPushButton *sales = new QPushButton(tr("Enter &sales"));
    sales->setObjectName(QStringLiteral("goSales"));
    QPushButton *order = new QPushButton(tr("&Order stock"));
    order->setObjectName(QStringLiteral("goPurchasing"));
    QPushButton *pay = new QPushButton(tr("&Pay suppliers"));
    pay->setObjectName(QStringLiteral("goFinance"));
    QPushButton *reports = new QPushButton(tr("&Reports"));
    reports->setObjectName(QStringLiteral("goReports"));
    buttons->addWidget(sales, 0, 0);
    buttons->addWidget(order, 0, 1);
    buttons->addWidget(pay, 1, 0);
    buttons->addWidget(reports, 1, 1);
    otherLayout->addLayout(buttons);
    otherLayout->addStretch(1);
    grid->addWidget(box(tr("To do"), other), 1, 1);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    layout->addLayout(grid, 1);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(sales, &QPushButton::clicked, this, [this]() { emit pageRequested(MainWindow::PageDailySales); });
    connect(order, &QPushButton::clicked, this, [this]() { emit pageRequested(MainWindow::PagePurchasing); });
    connect(pay, &QPushButton::clicked, this, [this]() { emit pageRequested(MainWindow::PageFinance); });
    connect(reports, &QPushButton::clicked, this, [this]() { emit pageRequested(MainWindow::PageReports); });
    refresh();
}

void HomePage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
}

void HomePage::refresh()
{
    m_lowStockModel->removeRows(0, m_lowStockModel->rowCount());
    m_payablesModel->removeRows(0, m_payablesModel->rowCount());
    m_pricesModel->removeRows(0, m_pricesModel->rowCount());
    try {
        if (!m_services.currencies().hasHome())
            return;
        const Currency home = m_services.currencies().home();
        const Dashboard d = m_services.reports().dashboard();
        const QDate today = localToday(m_services.clock());
        m_today->setText(comparison(tr("yesterday"), d.today.current, d.today.previous, home));
        m_week->setText(comparison(tr("the same days last week"), d.week.current, d.week.previous, home));
        m_month->setText(comparison(tr("the same days last month"), d.month.current, d.month.previous, home));
        const int target = m_services.settings().targetFoodCostBasisPoints();
        if (d.monthDishRevenue > 0) {
            const qint64 foodCost = mulDiv(d.monthFoodCost, 10000, d.monthDishRevenue);
            m_foodCost->setText(tr("%1 of dish sales (target %2)%3")
                                    .arg(formatScaled(foodCost, 2, 0) + QLatin1Char('%'),
                                         formatScaled(target, 2, 0) + QLatin1Char('%'),
                                         foodCost > target ? tr(": above target") : QString()));
        } else {
            m_foodCost->setText(tr("No dish sales this month yet."));
        }

        for (const StockService::LowStock &l : d.lowStock) {
            const Ingredient &i = l.ingredient;
            m_lowStockModel->appendRow(QList<QStandardItem *>()
                                       << ui::cell(i.name, false, i.id) << ui::cell(formatQuantity(i.onHand, i.unit()), true)
                                       << ui::cell(formatQuantity(i.reorderLevel, i.unit()), true)
                                       << ui::cell(formatQuantity(l.suggested, i.unit()), true));
        }
        m_lowStockTitle->setText(d.lowStock.isEmpty()
                                     ? tr("Nothing is at or below its reorder level.")
                                     : tr("%n ingredient(s) at or below the reorder level.", nullptr, d.lowStock.size()));

        int overdue = 0;
        for (const Payable &p : d.payablesDue) {
            const Currency currency = m_services.currencies().find(p.currency);
            const int days = p.daysOverdue(today);
            if (days > 0)
                ++overdue;
            m_payablesModel->appendRow(
                QList<QStandardItem *>()
                << ui::cell(p.supplierName, false, p.receiptId) << ui::cell(p.number) << ui::cell(toDateText(p.dueDate))
                << ui::cell(formatMoney(p.outstanding, currency, MoneyLabel::Code), true)
                << ui::cell(days > 0 ? tr("Overdue %n day(s)", nullptr, days) : tr("Due soon")));
        }
        m_payablesTitle->setText(d.payablesDue.isEmpty()
                                     ? tr("Nothing is overdue or due within 7 days.")
                                     : tr("%1 overdue, %2 due within 7 days.").arg(overdue).arg(d.payablesDue.size() - overdue));

        for (const PriceChange &c : d.priceRises) {
            m_pricesModel->appendRow(QList<QStandardItem *>()
                                     << ui::cell(toDateText(c.date)) << ui::cell(c.supplierName)
                                     << ui::cell(c.ingredientName) << ui::cell(ui::percentText(c.priceChange), true));
        }
        m_pricesTitle->setText(d.priceRises.isEmpty()
                                   ? tr("No price rose by more than the alert threshold.")
                                   : tr("%n price rise(s) above the alert threshold.", nullptr, d.priceRises.size()));

        if (d.missingSalesDays.isEmpty()) {
            m_missingSales->setText(tr("Sales have been entered for every day in the last 30 days."));
        } else {
            QStringList dates;
            for (const QDate &date : d.missingSalesDays)
                dates << toDateText(date);
            m_missingSales->setText(tr("No sales entered for %n day(s): %1.", nullptr, dates.size())
                                        .arg(dates.join(QStringLiteral(", "))));
        }
        m_drafts->setText(tr("Draft stock counts: %1. Draft purchase orders: %2. Orders awaiting delivery: %3.")
                              .arg(d.draftCounts)
                              .arg(d.draftOrders)
                              .arg(d.openOrders));
        ui::setMessage(m_message, QString());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_lowStock->resizeColumnsToContents();
    m_payables->resizeColumnsToContents();
    m_prices->resizeColumnsToContents();
}

} // namespace rm
