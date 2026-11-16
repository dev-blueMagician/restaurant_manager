#include "tierstab.h"

#include "decimal.h"
#include "error.h"
#include "reports.h"
#include "services.h"
#include "suppliers.h"
#include "uihelpers.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rm {

SupplierTiersTab::SupplierTiersTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("tiersTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QLabel *help = ui::plainLabel(tr("A supplier is in the highest tier whose share of your spend over the last 12 months "
                                     "it reaches. These are the suppliers you buy most from, and so the ones to ask for "
                                     "a better price or credit. The tier is shown in the supplier list and the supplier "
                                     "ranking."));
    help->setWordWrap(true);
    layout->addWidget(help);
    m_table = new QTableWidget(0, 2);
    m_table->setObjectName(QStringLiteral("tiersTable"));
    m_table->setHorizontalHeaderLabels(QStringList() << tr("Tier") << tr("Share of spend, at least (%)"));
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setTabKeyNavigation(false);
    layout->addWidget(m_table, 1);
    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(tr("&Add tier"));
    add->setObjectName(QStringLiteral("addTier"));
    QPushButton *remove = new QPushButton(tr("&Remove tier"));
    remove->setObjectName(QStringLiteral("removeTier"));
    QPushButton *saveButton = new QPushButton(tr("&Save tiers"));
    saveButton->setObjectName(QStringLiteral("saveTiers"));
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch(1);
    buttons->addWidget(saveButton);
    layout->addLayout(buttons);
    m_current = ui::plainLabel();
    m_current->setObjectName(QStringLiteral("currentTiers"));
    m_current->setWordWrap(true);
    layout->addWidget(m_current);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(add, &QPushButton::clicked, this, &SupplierTiersTab::addTier);
    connect(remove, &QPushButton::clicked, this, &SupplierTiersTab::removeTier);
    connect(saveButton, &QPushButton::clicked, this, &SupplierTiersTab::save);
    refresh();
}

void SupplierTiersTab::refresh()
{
    m_table->setRowCount(0);
    try {
        for (const SupplierTier &t : m_services.reports().tiers()) {
            const int row = m_table->rowCount();
            m_table->insertRow(row);
            m_table->setItem(row, 0, new QTableWidgetItem(t.name));
            QTableWidgetItem *share = new QTableWidgetItem(formatScaled(t.minShare, 2, 0));
            share->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            m_table->setItem(row, 1, share);
        }
        // Where each supplier stands now.
        const QMap<qint64, QString> tiers = m_services.reports().supplierTiers();
        QStringList parts;
        for (auto it = tiers.constBegin(); it != tiers.constEnd(); ++it)
            parts << tr("%1: %2").arg(m_services.suppliers().get(it.key()).name, it.value());
        parts.sort(Qt::CaseInsensitive);
        m_current->setText(parts.isEmpty() ? tr("No supplier is in a tier yet.")
                                           : tr("Now: %1.").arg(parts.join(QStringLiteral("; "))));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
}

void SupplierTiersTab::addTier()
{
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    m_table->setItem(row, 0, new QTableWidgetItem(tr("New tier")));
    QTableWidgetItem *share = new QTableWidgetItem(QStringLiteral("1"));
    share->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_table->setItem(row, 1, share);
    m_table->setCurrentCell(row, 0);
}

void SupplierTiersTab::removeTier()
{
    const int row = m_table->currentRow();
    if (row >= 0)
        m_table->removeRow(row);
}

void SupplierTiersTab::save()
{
    QList<SupplierTier> tiers;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        SupplierTier t;
        t.name = m_table->item(row, 0) ? m_table->item(row, 0)->text() : QString();
        qint64 share = 0;
        const QString text = m_table->item(row, 1) ? m_table->item(row, 1)->text() : QString();
        if (!parseScaled(text, 2, &share)) {
            ui::setMessage(m_message, tr("Enter the share of %1 as a percentage, such as 15.").arg(t.name));
            return;
        }
        t.minShare = int(qBound<qint64>(-1, share, 1000000));
        tiers << t;
    }
    try {
        m_services.reports().setTiers(tiers);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    refresh();
    ui::setMessage(m_message, tr("Saved."), false);
}

} // namespace rm
