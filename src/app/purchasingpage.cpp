#include "purchasingpage.h"

#include "clock.h"
#include "error.h"
#include "ordersui.h"
#include "pickers.h"
#include "receipts.h"
#include "receiptsui.h"
#include "returnsui.h"
#include "services.h"
#include "settings.h"
#include "uihelpers.h"

#include <QCheckBox>
#include <QDateEdit>
#include <QHBoxLayout>
#include <QLabel>
#include <QMetaObject>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

PriceChangesTab::PriceChangesTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("priceChangesTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *filters = new QHBoxLayout;
    const QDate today = localToday(services.clock());
    m_from = ui::dateEdit(today.addDays(-30));
    m_from->setObjectName(QStringLiteral("from"));
    m_to = ui::dateEdit(today);
    m_to->setObjectName(QStringLiteral("to"));
    m_all = new QCheckBox(tr("Show &all changes"));
    m_all->setObjectName(QStringLiteral("showAll"));
    QLabel *fromLabel = new QLabel(tr("&From:"));
    fromLabel->setBuddy(m_from);
    QLabel *toLabel = new QLabel(tr("&To:"));
    toLabel->setBuddy(m_to);
    filters->addWidget(fromLabel);
    filters->addWidget(m_from);
    filters->addWidget(toLabel);
    filters->addWidget(m_to);
    filters->addWidget(m_all);
    filters->addStretch(1);
    layout->addLayout(filters);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("changesTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Date") << tr("Supplier") << tr("Ingredient") << tr("Item")
                                                     << tr("Change") << tr("Delivery"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    layout->addWidget(m_summary);
    connect(m_from, &QDateEdit::dateChanged, this, &PriceChangesTab::refresh);
    connect(m_to, &QDateEdit::dateChanged, this, &PriceChangesTab::refresh);
    connect(m_all, &QCheckBox::toggled, this, &PriceChangesTab::refresh);
    refresh();
}

void PriceChangesTab::refresh()
{
    m_model->removeRows(0, m_model->rowCount());
    try {
        const QList<PriceChange> changes =
            m_services.receipts().priceChanges(m_from->date(), m_to->date(), !m_all->isChecked());
        for (const PriceChange &c : changes) {
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(toDateText(c.date), false, c.receiptId) << ui::cell(c.supplierName)
                               << ui::cell(c.ingredientName) << ui::cell(c.description)
                               << ui::cell(ui::percentText(c.priceChange), true)
                               << ui::cell(ReceiptService::number(c.receiptId)));
        }
        const QString level = ui::percentText(m_services.settings().priceAlertBasisPoints()).mid(1);
        m_summary->setText(m_all->isChecked()
                               ? tr("Every price compared with the same supplier's previous price for the ingredient.")
                               : tr("Prices that changed by more than %1 against the same supplier's previous price. The "
                                    "level is set in Settings.")
                                     .arg(level));
    } catch (const Error &e) {
        m_summary->setText(e.message());
    }
    m_table->resizeColumnsToContents();
}

PurchasingPage::PurchasingPage(Services &services, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("purchasingPage"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(ui::headingLabel(tr("Purchasing")));
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("purchasingTabs"));
    m_tabs->addTab(new ReceiptsTab(services), tr("&Deliveries"));
    m_tabs->addTab(new OrdersTab(services), tr("Purchase &orders"));
    m_tabs->addTab(new ReturnsTab(services), tr("&Returns"));
    m_tabs->addTab(new PriceChangesTab(services), tr("&Price changes"));
    layout->addWidget(m_tabs, 1);
    connect(m_tabs, &QTabWidget::currentChanged, this, &PurchasingPage::refreshCurrent);
}

void PurchasingPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refreshCurrent();
}

void PurchasingPage::refreshCurrent()
{
    if (QWidget *tab = m_tabs->currentWidget())
        QMetaObject::invokeMethod(tab, "refresh");
}

} // namespace rm
