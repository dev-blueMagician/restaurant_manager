#include "homepage.h"
#include "texts.h"

#include "clock.h"
#include "currencies.h"
#include "currencyui.h"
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
    QLabel *label = ui::figureLabel();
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

// A revenue card: the figure, and under it what it is compared with.
void showRevenue(QLabel *figure, QLabel *detail, const QString &previousName, const RevenueComparison &c,
                 const CurrencyService &currencies)
{
    // FR-M4: revenue from bills shows what was charged in each currency, one under another, each in its colour.
    ui::setMoneyText(figure,
                     c.currentHasB ? currencies.bothNative(c.current, c.currentB, c.currentC) : currencies.both(c.current),
                     currencies, true);
    QString text = T("homepage.compared").arg(currencies.both(c.previous), previousName);
    if (c.previous > 0)
        text += QStringLiteral(" (%1)").arg(ui::percentText(mulDiv(c.current - c.previous, 10000, c.previous)));
    detail->setText(text);
}

} // namespace

HomePage::HomePage(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("homePage"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->addWidget(ui::headingLabel(T("homepage.home")));

    QHBoxLayout *figures = new QHBoxLayout;
    m_today = figureLabel();
    m_today->setObjectName(QStringLiteral("revenueToday"));
    m_week = figureLabel();
    m_week->setObjectName(QStringLiteral("revenueWeek"));
    m_month = figureLabel();
    m_month->setObjectName(QStringLiteral("revenueMonth"));
    m_foodCost = figureLabel();
    m_foodCost->setObjectName(QStringLiteral("foodCost"));
    m_todayDetail = ui::hintLabel(QString());
    m_todayDetail->setObjectName(QStringLiteral("revenueTodayDetail"));
    m_weekDetail = ui::hintLabel(QString());
    m_weekDetail->setObjectName(QStringLiteral("revenueWeekDetail"));
    m_monthDetail = ui::hintLabel(QString());
    m_monthDetail->setObjectName(QStringLiteral("revenueMonthDetail"));
    m_foodCostDetail = ui::hintLabel(QString());
    m_foodCostDetail->setObjectName(QStringLiteral("foodCostDetail"));
    const struct
    {
        QString title;
        QLabel *figure;
        QLabel *detail;
        const char *accent;
    } cards[] = { { T("homepage.revenue_today"), m_today, m_todayDetail, "primary" },
                  { T("homepage.this_week"), m_week, m_weekDetail, "teal" },
                  { T("homepage.this_month"), m_month, m_monthDetail, "info" },
                  { T("homepage.food_cost_this_month"), m_foodCost, m_foodCostDetail, "violet" } };
    for (const auto &card : cards) {
        QWidget *content = new QWidget;
        QVBoxLayout *contentLayout = new QVBoxLayout(content);
        contentLayout->setContentsMargins(0, 0, 0, 0);
        contentLayout->addWidget(card.figure);
        contentLayout->addWidget(card.detail);
        contentLayout->addStretch(1);
        QGroupBox *group = box(card.title, content);
        group->setProperty("accent", QLatin1String(card.accent));
        figures->addWidget(group, 1);
    }
    layout->addLayout(figures);

    QGridLayout *grid = new QGridLayout;
    m_lowStock = ui::tableView();
    m_lowStock->setObjectName(QStringLiteral("lowStock"));
    m_lowStockModel = new QStandardItemModel(this);
    m_lowStockModel->setHorizontalHeaderLabels(QStringList() << T("homepage.ingredient") << T("homepage.on_hand") << T("homepage.reorder_level")
                                                             << T("homepage.suggested_order"));
    m_lowStock->setModel(m_lowStockModel);
    grid->addWidget(box(T("homepage.low_stock"), m_lowStock, &m_lowStockTitle), 0, 0);
    m_payables = ui::tableView();
    m_payables->setObjectName(QStringLiteral("payablesDue"));
    m_payablesModel = new QStandardItemModel(this);
    m_payablesModel->setHorizontalHeaderLabels(QStringList() << T("homepage.supplier") << T("homepage.delivery") << T("homepage.due")
                                                             << T("homepage.still_owed") << T("homepage.status"));
    m_payables->setModel(m_payablesModel);
    grid->addWidget(box(T("homepage.payables_overdue_or_due_within"), m_payables, &m_payablesTitle), 0, 1);
    m_prices = ui::tableView();
    m_prices->setObjectName(QStringLiteral("priceRises"));
    m_pricesModel = new QStandardItemModel(this);
    m_pricesModel->setHorizontalHeaderLabels(QStringList() << T("homepage.date") << T("homepage.supplier") << T("homepage.ingredient")
                                                           << T("homepage.change"));
    m_prices->setModel(m_pricesModel);
    grid->addWidget(box(T("homepage.price_rises_in_last_30"), m_prices, &m_pricesTitle), 1, 0);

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
    QPushButton *sales = new QPushButton(T("homepage.enter_sales"));
    sales->setObjectName(QStringLiteral("goSales"));
    QPushButton *order = new QPushButton(T("homepage.order_stock"));
    order->setObjectName(QStringLiteral("goPurchasing"));
    QPushButton *pay = new QPushButton(T("homepage.pay_suppliers"));
    pay->setObjectName(QStringLiteral("goFinance"));
    QPushButton *reports = new QPushButton(T("homepage.reports"));
    reports->setObjectName(QStringLiteral("goReports"));
    buttons->addWidget(sales, 0, 0);
    buttons->addWidget(order, 0, 1);
    buttons->addWidget(pay, 1, 0);
    buttons->addWidget(reports, 1, 1);
    otherLayout->addLayout(buttons);
    otherLayout->addStretch(1);
    grid->addWidget(box(T("homepage.to_do"), other), 1, 1);
    m_customers = ui::tableView();
    m_customers->setObjectName(QStringLiteral("overdueCustomers"));
    m_customersModel = new QStandardItemModel(this);
    m_customersModel->setHorizontalHeaderLabels(QStringList() << T("homepage.customer") << T("homepage.phone")
                                                              << T("homepage.still_owed") << T("homepage.oldest_unpaid")
                                                              << T("homepage.days"));
    m_customers->setModel(m_customersModel);
    ui::colorMoney(m_customers, m_services.currencies());
    grid->addWidget(box(T("homepage.customers_owing_long"), m_customers, &m_customersTitle), 2, 0, 1, 2);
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
        showRevenue(m_today, m_todayDetail, T("homepage.yesterday"), d.today, m_services.currencies());
        showRevenue(m_week, m_weekDetail, T("homepage.same_days_last_week"), d.week, m_services.currencies());
        showRevenue(m_month, m_monthDetail, T("homepage.same_days_last_month"), d.month, m_services.currencies());
        const int target = m_services.settings().targetFoodCostBasisPoints();
        if (d.monthDishRevenue > 0) {
            const qint64 foodCost = mulDiv(d.monthFoodCost, 10000, d.monthDishRevenue);
            m_foodCost->setText(formatScaled(foodCost, 2, 0) + QLatin1Char('%'));
            m_foodCostDetail->setText(T("homepage.of_dish_sales_target")
                                          .arg(formatScaled(target, 2, 0) + QLatin1Char('%'),
                                               foodCost > target ? T("homepage.above_target") : QString()));
        } else {
            m_foodCost->setText(T("homepage.no_figure"));
            m_foodCostDetail->setText(T("homepage.no_dish_sales_this_month"));
        }

        for (const StockService::LowStock &l : d.lowStock) {
            const Ingredient &i = l.ingredient;
            m_lowStockModel->appendRow(QList<QStandardItem *>()
                                       << ui::cell(i.name, false, i.id) << ui::cell(formatQuantity(i.onHand, i.unit()), true)
                                       << ui::cell(formatQuantity(i.reorderLevel, i.unit()), true)
                                       << ui::cell(formatQuantity(l.suggested, i.unit()), true));
        }
        m_lowStockTitle->setText(d.lowStock.isEmpty()
                                     ? T("homepage.nothing_is_at_or_below")
                                     : T("homepage.ingredients_at_or_below_reorder", d.lowStock.size()));

        int overdue = 0;
        for (const Payable &p : d.payablesDue) {
            const Currency currency = m_services.currencies().find(p.currency);
            const int days = p.daysOverdue(today);
            if (days > 0)
                ++overdue;
            m_payablesModel->appendRow(
                QList<QStandardItem *>()
                << ui::cell(p.supplierName, false, p.receiptId) << ui::cell(p.number) << ui::cell(toDateText(p.dueDate))
                << ui::cell(formatMoney(p.outstanding, currency), true)
                << ui::cell(days > 0 ? T("homepage.overdue_days", days) : T("homepage.due_soon")));
        }
        m_payablesTitle->setText(d.payablesDue.isEmpty()
                                     ? T("homepage.nothing_is_overdue_or_due")
                                     : T("homepage.overdue_due_within_7_days").arg(overdue).arg(d.payablesDue.size() - overdue));

        m_customersModel->removeRows(0, m_customersModel->rowCount());
        for (const CustomerBalance &b : d.overdueCustomers) {
            m_customersModel->appendRow(QList<QStandardItem *>()
                                        << ui::cell(b.customer.name, false, b.customer.id) << ui::cell(b.customer.phone)
                                        << ui::cell(m_services.currencies().bothNative(b.owedA, b.owedB, b.owedC), true)
                                        << ui::cell(toDateText(b.oldestUnpaid))
                                        << ui::cell(QString::number(b.oldestUnpaid.daysTo(today)), true));
        }
        m_customersTitle->setText(d.overdueCustomers.isEmpty()
                                      ? T("homepage.no_customer_owes_long")
                                      : T("homepage.customers_owe_long", d.overdueCustomers.size()));
        m_customers->resizeColumnsToContents();

        for (const PriceChange &c : d.priceRises) {
            m_pricesModel->appendRow(QList<QStandardItem *>()
                                     << ui::cell(toDateText(c.date)) << ui::cell(c.supplierName)
                                     << ui::cell(c.ingredientName) << ui::cell(ui::percentText(c.priceChange), true));
        }
        m_pricesTitle->setText(d.priceRises.isEmpty()
                                   ? T("homepage.no_price_rose_by_more")
                                   : T("homepage.price_rises_above_alert", d.priceRises.size()));

        if (d.missingSalesDays.isEmpty()) {
            m_missingSales->setText(T("homepage.sales_have_been_entered_for"));
        } else {
            QStringList dates;
            for (const QDate &date : d.missingSalesDays)
                dates << toDateText(date);
            m_missingSales->setText(T("homepage.no_sales_entered_for_days", dates.size())
                                        .arg(dates.join(QStringLiteral(", "))));
        }
        m_drafts->setText(T("homepage.draft_stock_counts_draft_purchase")
                              .arg(d.draftCounts)
                              .arg(d.draftOrders)
                              .arg(d.openOrders));
        // FR-M4: without today's rates, amounts can't be shown in the other currencies.
        QStringList missing;
        for (int i = 1; i < 3; ++i) {
            const Currency c = m_services.currencies().atPlace(i);
            ExchangeRate rate;
            if (c.isValid() && !m_services.currencies().rateOn(c.code, today, &rate))
                missing << c.name;
        }
        ui::setMessage(m_message, missing.isEmpty() ? QString()
                                                    : T("homepage.enter_todays_rate")
                                                          .arg(missing.join(T("homepage.and"))));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_lowStock->resizeColumnsToContents();
    m_payables->resizeColumnsToContents();
    m_prices->resizeColumnsToContents();
}

} // namespace rm
