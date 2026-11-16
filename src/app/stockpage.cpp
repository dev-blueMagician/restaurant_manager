#include "stockpage.h"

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
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Ingredient") << tr("On hand") << tr("Reorder level")
                                                     << tr("Suggested order") << tr("Preferred supplier")
                                                     << tr("Location"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    QLabel *note = ui::plainLabel(tr("The suggested order is the ingredient's reorder quantity, or enough to bring the "
                                     "stock to twice its reorder level if no reorder quantity is set."));
    note->setWordWrap(true);
    layout->addWidget(note);
    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *create = new QPushButton(tr("Create &purchase orders"));
    create->setObjectName(QStringLiteral("createOrders"));
    create->setToolTip(tr("One draft order to each preferred supplier, in whole packs"));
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
            ? tr("No orders were made.")
            : tr("Draft orders made: %1. Check them on the Purchasing page, then mark them as sent.")
                  .arg(numbers.join(QStringLiteral(", ")));
        if (!made.skipped.isEmpty())
            text += QLatin1Char(' ')
                + tr("Not ordered, because they have no preferred supplier or it doesn't sell them: %1.")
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
        m_summary->setText(low.isEmpty() ? tr("Nothing is at or below its reorder level.")
                                         : tr("%1 ingredients are at or below their reorder level.").arg(low.size()));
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
    layout->addWidget(ui::headingLabel(tr("Ingredients & stock")));
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("stockTabs"));
    m_tabs->addTab(new IngredientsTab(services), tr("&Ingredients"));
    m_tabs->addTab(new StockEntryTab(services), tr("Stock in && &out"));
    m_tabs->addTab(new CountsTab(services), tr("&Counts"));
    m_tabs->addTab(new MovementsTab(services), tr("&Movements"));
    m_tabs->addTab(new LowStockTab(services), tr("Lo&w stock"));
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
