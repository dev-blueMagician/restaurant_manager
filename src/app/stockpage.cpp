#include "stockpage.h"
#include "texts.h"

#include "countstab.h"
#include "currencies.h"
#include "error.h"
#include "ingredientstab.h"
#include "movementstab.h"
#include "orders.h"
#include "services.h"
#include "stock.h"
#include "stockentrytab.h"
#include "uihelpers.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMetaObject>
#include <QPushButton>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

LowStockTab::LowStockTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("lowStockTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    layout->addWidget(m_summary);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("lowStockTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("stockpage.ingredient") << T("stockpage.on_hand") << T("stockpage.reorder_level")
                                                     << T("stockpage.suggested_order") << T("stockpage.preferred_supplier")
                                                     << T("stockpage.location"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    QLabel *note = ui::hintLabel(T("stockpage.suggested_order_is_ingredient_s"));
    note->setWordWrap(true);
    layout->addWidget(note);
    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *create = new QPushButton(T("stockpage.create_purchase_orders"));
    create->setObjectName(QStringLiteral("createOrders"));
    create->setToolTip(T("stockpage.one_draft_order_to_each"));
    buttons->addWidget(create);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    connect(create, &QPushButton::clicked, this, &LowStockTab::createOrders);
    refresh();
}

void LowStockTab::createOrders()
{
    try {
        const OrderService::FromLowStock made = m_services.orders().createFromLowStock();
        QStringList numbers;
        for (qint64 id : made.orders)
            numbers << OrderService::number(id);
        QString text = made.orders.isEmpty()
            ? T("stockpage.no_orders_were_made")
            : T("stockpage.draft_orders_made_check_them")
                  .arg(numbers.join(QStringLiteral(", ")));
        if (!made.skipped.isEmpty())
            text += QLatin1Char(' ')
                + T("stockpage.not_ordered_because_they_have")
                      .arg(made.skipped.join(QStringLiteral(", ")));
        ui::setMessage(m_message, text, made.orders.isEmpty());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void LowStockTab::refresh()
{
    m_model->removeRows(0, m_model->rowCount());
    try {
        const QList<StockService::LowStock> low = m_services.stock().lowStock();
        for (const StockService::LowStock &item : low) {
            const Ingredient &i = item.ingredient;
            const Unit unit = i.unit();
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(i.name, false, i.id) << ui::cell(formatQuantity(i.onHand, unit), true)
                               << ui::cell(formatQuantity(i.reorderLevel, unit), true)
                               << ui::cell(formatQuantity(item.suggested, unit), true) << ui::cell(i.supplierName)
                               << ui::cell(i.locationName));
        }
        m_summary->setText(low.isEmpty() ? T("stockpage.nothing_is_at_or_below")
                                         : T("stockpage.ingredients_are_at_or_below").arg(low.size()));
    } catch (const Error &e) {
        m_summary->setText(e.message());
    }
    m_table->resizeColumnsToContents();
}

StockPage::StockPage(Services &services, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("stockPage"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(ui::headingLabel(T("stockpage.ingredients_stock")));
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("stockTabs"));
    m_tabs->addTab(new IngredientsTab(services), T("stockpage.ingredients"));
    m_tabs->addTab(new StockEntryTab(services), T("stockpage.stock_in_out"));
    m_tabs->addTab(new CountsTab(services), T("stockpage.counts"));
    m_tabs->addTab(new MovementsTab(services), T("stockpage.movements"));
    m_tabs->addTab(new LowStockTab(services), T("stockpage.low_stock"));
    layout->addWidget(m_tabs, 1);
    connect(m_tabs, &QTabWidget::currentChanged, this, &StockPage::refreshCurrent);
}

void StockPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refreshCurrent();
}

void StockPage::refreshCurrent()
{
    // Every tab has a refresh() slot; what one tab changes, another shows next time it is opened.
    if (QWidget *tab = m_tabs->currentWidget())
        QMetaObject::invokeMethod(tab, "refresh");
}

} // namespace rm
