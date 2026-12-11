#include "stockentrytab.h"
#include "texts.h"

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
    QVBoxLayout *layout = new QVBoxLayout(ui::scrollingContent(this));

    QGroupBox *formBox = new QGroupBox(T("stockentrytab.record_stock"));
    QFormLayout *form = new QFormLayout(formBox);
    m_kind = new QComboBox;
    m_kind->setObjectName(QStringLiteral("kind"));
    for (MovementKind kind : manualKinds())
        m_kind->addItem(movementKindName(kind), int(kind));
    form->addRow(T("stockentrytab.type"), m_kind);
    m_date = ui::dateEdit(localToday(services.clock()));
    m_date->setObjectName(QStringLiteral("date"));
    form->addRow(T("stockentrytab.date"), m_date);
    m_ingredient = new QComboBox;
    m_ingredient->setObjectName(QStringLiteral("ingredient"));
    form->addRow(T("stockentrytab.ingredient"), m_ingredient);
    m_quantity = new QLineEdit;
    m_quantity->setObjectName(QStringLiteral("quantity"));
    m_quantityUnit = ui::plainLabel();
    QHBoxLayout *quantityRow = new QHBoxLayout;
    quantityRow->addWidget(m_quantity, 1);
    quantityRow->addWidget(m_quantityUnit);
    form->addRow(T("stockentrytab.quantity"), quantityRow);
    m_costLabel = new QLabel;
    m_unitCost = new QLineEdit;
    m_unitCost->setObjectName(QStringLiteral("unitCost"));
    m_costLabel->setBuddy(m_unitCost);
    form->addRow(m_costLabel, m_unitCost);
    m_reasonLabel = new QLabel(T("stockentrytab.reason"));
    m_reason = new QComboBox;
    m_reason->setObjectName(QStringLiteral("reason"));
    m_reasonLabel->setBuddy(m_reason);
    form->addRow(m_reasonLabel, m_reason);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(500);
    form->addRow(T("stockentrytab.note"), m_note);
    m_stockInfo = ui::plainLabel();
    m_stockInfo->setObjectName(QStringLiteral("stockInfo"));
    form->addRow(QString(), m_stockInfo);
    m_record = new QPushButton(T("stockentrytab.record"));
    m_record->setObjectName(QStringLiteral("record"));
    m_record->setDefault(true);
    form->addRow(QString(), m_record);
    layout->addWidget(formBox);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QGroupBox *recentBox = new QGroupBox(T("stockentrytab.recent_entries"));
    QVBoxLayout *recentLayout = new QVBoxLayout(recentBox);
    m_recent = ui::tableView();
    m_recent->setObjectName(QStringLiteral("recentTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("stockentrytab.date_2") << T("stockentrytab.type_2") << T("stockentrytab.ingredient_2") << T("stockentrytab.quantity_2")
                                                     << T("stockentrytab.value") << T("stockentrytab.reason_2") << T("stockentrytab.note_2") << T("stockentrytab.status"));
    m_recent->setModel(m_model);
    recentLayout->addWidget(m_recent);
    QHBoxLayout *recentButtons = new QHBoxLayout;
    m_reverse = new QPushButton(T("stockentrytab.reverse"));
    m_reverse->setObjectName(QStringLiteral("reverse"));
    recentButtons->addWidget(m_reverse);
    recentButtons->addWidget(ui::plainLabel(T("stockentrytab.entries_aren_t_edited_or")));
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
        m_stockInfo->setText(T("stockentrytab.add_ingredients_on_ingredients_tab"));
        return;
    }
    try {
        const Ingredient i = m_services.ingredients().get(id);
        const Currency home = m_services.currencies().home();
        const Unit unit = i.unit();
        m_quantityUnit->setText(unit.symbol);
        m_costLabel->setText(T("stockentrytab.cost_per").arg(unit.symbol, home.symbol));
        QString info = T("stockentrytab.on_hand_value").arg(formatQuantity(i.onHand, unit), m_services.currencies().both(i.stockValue));
        if (i.hasCost())
            info += QLatin1Char(' ')
                + T("stockentrytab.average_cost_per").arg(m_services.currencies().both(i.averageCostPerUnit()), unit.symbol);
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
            ui::setMessage(m_message, T("stockentrytab.enter_quantity_above_zero_such").arg(unit.symbol));
            m_quantity->setFocus();
            return;
        }
        QString done;
        if (kind == MovementKind::Opening) {
            qint64 unitCost = 0;
            if (!m_unitCost->text().trimmed().isEmpty() && !parseMoney(m_unitCost->text(), home, &unitCost)) {
                ui::setMessage(m_message, T("stockentrytab.enter_cost_per_as_amount")
                                              .arg(unit.symbol, home.name));
                m_unitCost->setFocus();
                return;
            }
            if (unitCost < 0) {
                ui::setMessage(m_message, T("stockentrytab.cost_can_t_be_below"));
                return;
            }
            // The cost is per display unit; the quantity is in thousandths of the base unit.
            const qint64 value = mulDiv(quantity, unitCost, powerOf10(kQuantityScale + unit.exponent));
            m_services.stock().addOpeningStock(id, m_date->date(), quantity, value, m_note->text());
            done = T("stockentrytab.recorded_opening_stock_of_value")
                       .arg(formatQuantity(quantity, unit), i.name, m_services.currencies().both(value));
        } else {
            m_services.stock().takeOut(id, m_date->date(), kind, quantity, m_reason->currentData().toLongLong(),
                                       m_note->text());
            done = T("stockentrytab.recorded").arg(movementKindName(kind).toLower(), formatQuantity(quantity, unit), i.name);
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
                status = T("stockentrytab.reversal");
            else if (m.reversedById)
                status = T("stockentrytab.reversed");
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(toDateText(m.date), false, m.id) << ui::cell(movementKindName(m.kind))
                               << ui::cell(m.ingredientName) << ui::cell(formatQuantity(m.quantity, m.unit), true)
                               << ui::cell(m_services.currencies().both(m.value, m.date), true) << ui::cell(m.reasonName)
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
        if (!ui::confirm(this, T("stockentrytab.reverse_this_of_on_new")
                                   .arg(movementKindName(m.kind).toLower(), formatQuantity(qAbs(m.quantity), m.unit),
                                        m.ingredientName, toDateText(m.date))))
            return;
        m_services.stock().reverse(id);
        ui::setMessage(m_message, T("stockentrytab.reversed_2"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    ingredientChanged();
    fillRecent();
}

} // namespace rm
