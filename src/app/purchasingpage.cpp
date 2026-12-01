#include "purchasingpage.h"
#include "texts.h"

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
    m_all = new QCheckBox(T("purchasingpage.show_all_changes"));
    m_all->setObjectName(QStringLiteral("showAll"));
    QLabel *fromLabel = new QLabel(T("purchasingpage.from"));
    fromLabel->setBuddy(m_from);
    QLabel *toLabel = new QLabel(T("purchasingpage.to"));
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
    m_model->setHorizontalHeaderLabels(QStringList() << T("purchasingpage.date") << T("purchasingpage.supplier") << T("purchasingpage.ingredient") << T("purchasingpage.item")
                                                     << T("purchasingpage.change") << T("purchasingpage.delivery"));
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
                               ? T("purchasingpage.every_price_compared_with_same")
                               : T("purchasingpage.prices_that_changed_by_more")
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
    layout->addWidget(ui::headingLabel(T("purchasingpage.purchasing")));
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("purchasingTabs"));
    m_tabs->addTab(new ReceiptsTab(services), T("purchasingpage.deliveries"));
    m_tabs->addTab(new OrdersTab(services), T("purchasingpage.purchase_orders"));
    m_tabs->addTab(new ReturnsTab(services), T("purchasingpage.returns"));
    m_tabs->addTab(new PriceChangesTab(services), T("purchasingpage.price_changes"));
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
