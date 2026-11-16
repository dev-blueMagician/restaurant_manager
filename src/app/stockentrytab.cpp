#include "stockentrytab.h"

#include "clock.h"
#include "currencies.h"
#include "decimal.h"
#include "error.h"
#include "ingredients.h"
#include "lists.h"
#include "services.h"
#include "stock.h"
#include "uihelpers.h"

#include <QComboBox>
#include <QDateEdit>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

namespace {

const int kRecentRows = 200;

QList<MovementKind> manualKinds()
{
    return QList<MovementKind>() << MovementKind::Opening << MovementKind::Waste << MovementKind::StaffMeal
                                 << MovementKind::KitchenUse;
}

} // namespace

StockEntryTab::StockEntryTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("stockEntryTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QGroupBox *formBox = new QGroupBox(tr("Record stock"));
    QFormLayout *form = new QFormLayout(formBox);
    m_kind = new QComboBox;
    m_kind->setObjectName(QStringLiteral("kind"));
    for (MovementKind kind : manualKinds())
        m_kind->addItem(movementKindName(kind), int(kind));
    form->addRow(tr("&Type:"), m_kind);
    m_date = ui::dateEdit(localToday(services.clock()));
    m_date->setObjectName(QStringLiteral("date"));
    form->addRow(tr("&Date:"), m_date);
    m_ingredient = new QComboBox;
    m_ingredient->setObjectName(QStringLiteral("ingredient"));
    form->addRow(tr("&Ingredient:"), m_ingredient);
    m_quantity = new QLineEdit;
    m_quantity->setObjectName(QStringLiteral("quantity"));
    m_quantityUnit = ui::plainLabel();
    QHBoxLayout *quantityRow = new QHBoxLayout;
    quantityRow->addWidget(m_quantity, 1);
    quantityRow->addWidget(m_quantityUnit);
    form->addRow(tr("&Quantity:"), quantityRow);
    m_costLabel = new QLabel;
    m_unitCost = new QLineEdit;
    m_unitCost->setObjectName(QStringLiteral("unitCost"));
    m_costLabel->setBuddy(m_unitCost);
    form->addRow(m_costLabel, m_unitCost);
    m_reasonLabel = new QLabel(tr("&Reason:"));
    m_reason = new QComboBox;
    m_reason->setObjectName(QStringLiteral("reason"));
    m_reasonLabel->setBuddy(m_reason);
    form->addRow(m_reasonLabel, m_reason);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(500);
    form->addRow(tr("N&ote:"), m_note);
    m_stockInfo = ui::plainLabel();
    m_stockInfo->setObjectName(QStringLiteral("stockInfo"));
    form->addRow(QString(), m_stockInfo);
    m_record = new QPushButton(tr("Re&cord"));
    m_record->setObjectName(QStringLiteral("record"));
    m_record->setDefault(true);
    form->addRow(QString(), m_record);
    layout->addWidget(formBox);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QGroupBox *recentBox = new QGroupBox(tr("Recent entries"));
    QVBoxLayout *recentLayout = new QVBoxLayout(recentBox);
    m_recent = ui::tableView();
    m_recent->setObjectName(QStringLiteral("recentTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Date") << tr("Type") << tr("Ingredient") << tr("Quantity")
                                                     << tr("Value") << tr("Reason") << tr("Note") << tr("Status"));
    m_recent->setModel(m_model);
    recentLayout->addWidget(m_recent);
    QHBoxLayout *recentButtons = new QHBoxLayout;
    m_reverse = new QPushButton(tr("Re&verse..."));
    m_reverse->setObjectName(QStringLiteral("reverse"));
    recentButtons->addWidget(m_reverse);
    recentButtons->addWidget(ui::plainLabel(tr("Entries aren't edited or deleted. A wrong one is reversed and entered "
                                               "again.")));
    recentButtons->addStretch(1);
    recentLayout->addLayout(recentButtons);
    layout->addWidget(recentBox, 1);

    connect(m_kind, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &StockEntryTab::kindChanged);
    connect(m_ingredient, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &StockEntryTab::ingredientChanged);
    connect(m_record, &QPushButton::clicked, this, &StockEntryTab::record);
    connect(m_quantity, &QLineEdit::returnPressed, this, &StockEntryTab::record);
    connect(m_unitCost, &QLineEdit::returnPressed, this, &StockEntryTab::record);
    connect(m_note, &QLineEdit::returnPressed, this, &StockEntryTab::record);
    connect(m_reverse, &QPushButton::clicked, this, &StockEntryTab::reverse);
    connect(m_recent->selectionModel(), &QItemSelectionModel::selectionChanged, this, &StockEntryTab::updateButtons);

    refresh();
}

void StockEntryTab::refresh()
{
    try {
        fillIngredients();
        const qint64 reason = m_reason->currentData().toLongLong();
        {
            const QSignalBlocker blocker(m_reason);
            m_reason->clear();
            for (const ListItem &item : m_services.lists().items(ListKind::WasteReason))
                m_reason->addItem(item.name, item.id);
            ui::selectData(m_reason, reason);
        }
        m_date->setMaximumDate(localToday(m_services.clock()));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    kindChanged();
    fillRecent();
}

void StockEntryTab::fillIngredients()
{
    const qint64 keep = m_ingredient->currentData().toLongLong();
    const QSignalBlocker blocker(m_ingredient);
    m_ingredient->clear();
    for (const Ingredient &i : m_services.ingredients().list())
        m_ingredient->addItem(i.name, i.id);
    ui::selectData(m_ingredient, keep);
}

void StockEntryTab::kindChanged()
{
    const MovementKind kind = MovementKind(m_kind->currentData().toInt());
    const bool opening = kind == MovementKind::Opening;
    const bool waste = kind == MovementKind::Waste;
    m_costLabel->setVisible(opening);
    m_unitCost->setVisible(opening);
    m_reasonLabel->setVisible(waste);
    m_reason->setVisible(waste);
    ingredientChanged();
}

void StockEntryTab::ingredientChanged()
{
    const qint64 id = m_ingredient->currentData().toLongLong();
    m_record->setEnabled(id != 0);
    if (id == 0) {
        m_quantityUnit->clear();
        m_stockInfo->setText(tr("Add ingredients on the Ingredients tab first."));
        return;
    }
    try {
        const Ingredient i = m_services.ingredients().get(id);
        const Currency home = m_services.currencies().home();
        const Unit unit = i.unit();
        m_quantityUnit->setText(unit.symbol);
        m_costLabel->setText(tr("Cost &per %1 (%2):").arg(unit.symbol, home.symbol));
        QString info = tr("On hand: %1, value %2.").arg(formatQuantity(i.onHand, unit), ui::money(home, i.stockValue));
        if (i.hasCost())
            info += QLatin1Char(' ')
                + tr("Average cost %1 per %2.").arg(ui::money(home, i.averageCostPerUnit()), unit.symbol);
        m_stockInfo->setText(info);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void StockEntryTab::record()
{
    const qint64 id = m_ingredient->currentData().toLongLong();
    if (id == 0)
        return;
    const MovementKind kind = MovementKind(m_kind->currentData().toInt());
    try {
        const Ingredient i = m_services.ingredients().get(id);
        const Currency home = m_services.currencies().home();
        const Unit unit = i.unit();
        qint64 quantity = 0;
        if (!parseQuantity(m_quantity->text(), i.baseUnit, unit, &quantity) || quantity <= 0) {
            ui::setMessage(m_message, tr("Enter a quantity above zero, such as 2.5 (in %1) or 250 g.").arg(unit.symbol));
            m_quantity->setFocus();
            return;
        }
        QString done;
        if (kind == MovementKind::Opening) {
            qint64 unitCost = 0;
            if (!m_unitCost->text().trimmed().isEmpty() && !parseMoney(m_unitCost->text(), home, &unitCost)) {
                ui::setMessage(m_message, tr("Enter the cost per %1 as an amount in %2, or leave it empty if unknown.")
                                              .arg(unit.symbol, home.code));
                m_unitCost->setFocus();
                return;
            }
            if (unitCost < 0) {
                ui::setMessage(m_message, tr("The cost can't be below zero."));
                return;
            }
            // The cost is per display unit; the quantity is in thousandths of the base unit.
            const qint64 value = mulDiv(quantity, unitCost, powerOf10(kQuantityScale + unit.exponent));
            m_services.stock().addOpeningStock(id, m_date->date(), quantity, value, m_note->text());
            done = tr("Recorded opening stock of %1 %2, value %3.")
                       .arg(formatQuantity(quantity, unit), i.name, ui::money(home, value));
        } else {
            m_services.stock().takeOut(id, m_date->date(), kind, quantity, m_reason->currentData().toLongLong(),
                                       m_note->text());
            done = tr("Recorded %1: %2 %3.").arg(movementKindName(kind).toLower(), formatQuantity(quantity, unit), i.name);
        }
        m_quantity->clear();
        m_unitCost->clear();
        m_note->clear();
        ui::setMessage(m_message, done, false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    ingredientChanged();
    fillRecent();
    m_quantity->setFocus();
}

void StockEntryTab::fillRecent()
{
    const qint64 keep = ui::selectedId(m_recent);
    m_model->removeRows(0, m_model->rowCount());
    try {
        const Currency home = m_services.currencies().home();
        MovementFilter filter;
        filter.kinds = manualKinds();
        filter.limit = kRecentRows;
        for (const Movement &m : m_services.stock().movements(filter)) {
            QString status;
            if (m.reversesId)
                status = tr("Reversal");
            else if (m.reversedById)
                status = tr("Reversed");
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(toDateText(m.date), false, m.id) << ui::cell(movementKindName(m.kind))
                               << ui::cell(m.ingredientName) << ui::cell(formatQuantity(m.quantity, m.unit), true)
                               << ui::cell(ui::money(home, m.value), true) << ui::cell(m.reasonName)
                               << ui::cell(m.note) << ui::cell(status));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_recent->resizeColumnsToContents();
    ui::selectId(m_recent, keep);
    updateButtons();
}

void StockEntryTab::updateButtons()
{
    const qint64 id = ui::selectedId(m_recent);
    bool can = false;
    if (id != 0) {
        try {
            can = m_services.stock().canReverse(m_services.stock().movement(id));
        } catch (const Error &) {
        }
    }
    m_reverse->setEnabled(can);
}

void StockEntryTab::reverse()
{
    const qint64 id = ui::selectedId(m_recent);
    if (id == 0)
        return;
    try {
        const Movement m = m_services.stock().movement(id);
        if (!ui::confirm(this, tr("Reverse this %1 of %2 %3 on %4? A new entry that exactly undoes it is added, and both "
                                  "are kept.")
                                   .arg(movementKindName(m.kind).toLower(), formatQuantity(qAbs(m.quantity), m.unit),
                                        m.ingredientName, toDateText(m.date))))
            return;
        m_services.stock().reverse(id);
        ui::setMessage(m_message, tr("Reversed."), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    ingredientChanged();
    fillRecent();
}

} // namespace rm
