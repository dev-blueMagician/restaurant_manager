#include "ingredientstab.h"
#include "texts.h"

#include "currencies.h"
#include "error.h"
#include "ingredients.h"
#include "lists.h"
#include "pickers.h"
#include "services.h"
#include "uihelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

namespace {

// Fills a combo with "(none)" and the active items of a list, plus the current item if it has been deactivated.
void fillListCombo(QComboBox *combo, ListService &lists, ListKind kind, qint64 current, const QString &noneText)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    combo->addItem(noneText, qint64(0));
    for (const ListItem &item : lists.items(kind, true)) {
        if (item.active)
            combo->addItem(item.name, item.id);
        else if (item.id == current)
            combo->addItem(T("ingredientstab.inactive").arg(item.name), item.id);
    }
    ui::selectData(combo, current);
}

QString baseUnitText(BaseUnit base)
{
    switch (base) {
    case BaseUnit::Gram:
        return T("ingredientstab.weight_grams");
    case BaseUnit::Millilitre:
        return T("ingredientstab.volume_millilitres");
    case BaseUnit::Piece:
        return T("ingredientstab.pieces");
    }
    return QString();
}

} // namespace

IngredientDialog::IngredientDialog(Services &services, qint64 id, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_id(id)
{
    ui::prepareDialog(this);
    setWindowTitle(id == 0 ? T("ingredientstab.new_ingredient") : T("ingredientstab.edit_ingredient"));

    Ingredient ingredient;
    bool hasHistory = false;
    if (id != 0) {
        ingredient = services.ingredients().get(id);
        hasHistory = services.ingredients().hasHistory(id);
    }

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_name = new QLineEdit(ingredient.name);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(100);
    form->addRow(T("ingredientstab.name"), m_name);

    m_category = new QComboBox;
    m_category->setObjectName(QStringLiteral("category"));
    fillListCombo(m_category, services.lists(), ListKind::IngredientCategory, ingredient.categoryId, T("ingredientstab.none"));
    form->addRow(T("ingredientstab.category"), m_category);
    m_location = new QComboBox;
    m_location->setObjectName(QStringLiteral("location"));
    fillListCombo(m_location, services.lists(), ListKind::Location, ingredient.locationId, T("ingredientstab.none"));
    form->addRow(T("ingredientstab.storage_location"), m_location);
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplier"));
    ui::fillSuppliers(m_supplier, services.suppliers(), ingredient.supplierId, T("ingredientstab.none"));
    form->addRow(T("ingredientstab.preferred_supplier"), m_supplier);

    m_baseUnit = new QComboBox;
    m_baseUnit->setObjectName(QStringLiteral("baseUnit"));
    for (BaseUnit base : { BaseUnit::Gram, BaseUnit::Millilitre, BaseUnit::Piece })
        m_baseUnit->addItem(baseUnitText(base), int(base));
    ui::selectData(m_baseUnit, int(ingredient.baseUnit));
    m_baseUnit->setEnabled(!hasHistory);
    form->addRow(T("ingredientstab.measured_by"), m_baseUnit);
    m_displayUnit = new QComboBox;
    m_displayUnit->setObjectName(QStringLiteral("displayUnit"));
    fillUnits(ingredient.baseUnit, ingredient.displayUnit);
    form->addRow(T("ingredientstab.shown_in"), m_displayUnit);
    m_unit = currentUnit();

    m_reorderLevel = new QLineEdit;
    m_reorderLevel->setObjectName(QStringLiteral("reorderLevel"));
    m_levelUnit = ui::plainLabel();
    QHBoxLayout *levelRow = new QHBoxLayout;
    levelRow->addWidget(m_reorderLevel, 1);
    levelRow->addWidget(m_levelUnit);
    form->addRow(T("ingredientstab.reorder_level"), levelRow);
    m_reorderQuantity = new QLineEdit;
    m_reorderQuantity->setObjectName(QStringLiteral("reorderQuantity"));
    m_quantityUnit = ui::plainLabel();
    QHBoxLayout *quantityRow = new QHBoxLayout;
    quantityRow->addWidget(m_reorderQuantity, 1);
    quantityRow->addWidget(m_quantityUnit);
    form->addRow(T("ingredientstab.reorder_quantity"), quantityRow);
    if (ingredient.reorderLevel > 0)
        m_reorderLevel->setText(formatQuantity(ingredient.reorderLevel, m_unit, false));
    if (ingredient.reorderQuantity > 0)
        m_reorderQuantity->setText(formatQuantity(ingredient.reorderQuantity, m_unit, false));
    m_levelUnit->setText(m_unit.symbol);
    m_quantityUnit->setText(m_unit.symbol);

    m_notes = new QPlainTextEdit(ingredient.notes);
    m_notes->setObjectName(QStringLiteral("notes"));
    m_notes->setTabChangesFocus(true);
    m_notes->setFixedHeight(m_notes->fontMetrics().lineSpacing() * 3 + 12);
    form->addRow(T("ingredientstab.notes"), m_notes);
    m_active = new QCheckBox(T("ingredientstab.active"));
    m_active->setObjectName(QStringLiteral("active"));
    m_active->setChecked(ingredient.active);
    form->addRow(QString(), m_active);
    layout->addLayout(form);

    QLabel *help = ui::hintLabel(hasHistory ? T("ingredientstab.this_ingredient_has_stock_history")
                                             : T("ingredientstab.leave_reorder_level_empty_if"));
    help->setWordWrap(true);
    layout->addWidget(help);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    connect(buttons, &QDialogButtonBox::accepted, this, &IngredientDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_baseUnit, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &IngredientDialog::baseUnitChanged);
    connect(m_displayUnit, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &IngredientDialog::displayUnitChanged);
    resize(460, sizeHint().height());
}

BaseUnit IngredientDialog::currentBase() const
{
    return BaseUnit(m_baseUnit->currentData().toInt());
}

Unit IngredientDialog::currentUnit() const
{
    Unit unit;
    if (!findUnit(currentBase(), m_displayUnit->currentData().toString(), &unit))
        unit = baseUnit(currentBase());
    return unit;
}

void IngredientDialog::fillUnits(BaseUnit base, const QString &select)
{
    const QSignalBlocker blocker(m_displayUnit);
    m_displayUnit->clear();
    for (const Unit &unit : unitsFor(base))
        m_displayUnit->addItem(unit.symbol, unit.symbol);
    ui::selectData(m_displayUnit, select);
}

void IngredientDialog::baseUnitChanged()
{
    // Amounts in another kind of unit mean nothing, so they are cleared.
    const BaseUnit base = currentBase();
    fillUnits(base, unitsFor(base).last().symbol);
    m_reorderLevel->clear();
    m_reorderQuantity->clear();
    m_unit = currentUnit();
    m_levelUnit->setText(m_unit.symbol);
    m_quantityUnit->setText(m_unit.symbol);
}

void IngredientDialog::displayUnitChanged()
{
    // Rewrite the amounts in the new unit, so "2" kg becomes "2000" g rather than 2 g.
    const Unit next = currentUnit();
    for (QLineEdit *edit : { m_reorderLevel, m_reorderQuantity }) {
        qint64 quantity = 0;
        if (!edit->text().trimmed().isEmpty() && parseQuantity(edit->text(), m_unit.base, m_unit, &quantity))
            edit->setText(formatQuantity(quantity, next, false));
    }
    m_unit = next;
    m_levelUnit->setText(m_unit.symbol);
    m_quantityUnit->setText(m_unit.symbol);
}

void IngredientDialog::save()
{
    Ingredient i;
    if (m_id != 0) {
        try {
            i = m_services.ingredients().get(m_id);
        } catch (const Error &e) {
            ui::setMessage(m_message, e.message());
            return;
        }
    }
    i.name = m_name->text();
    i.categoryId = m_category->currentData().toLongLong();
    i.locationId = m_location->currentData().toLongLong();
    i.supplierId = m_supplier->currentData().toLongLong();
    i.baseUnit = currentBase();
    i.displayUnit = currentUnit().symbol;
    i.notes = m_notes->toPlainText();
    i.active = m_active->isChecked();

    const Unit unit = currentUnit();
    struct Field
    {
        QLineEdit *edit;
        qint64 *target;
        QString name;
    };
    const Field fields[] = {
        { m_reorderLevel, &i.reorderLevel, T("ingredientstab.reorder_level_2") },
        { m_reorderQuantity, &i.reorderQuantity, T("ingredientstab.reorder_quantity_2") },
    };
    for (const Field &field : fields) {
        *field.target = 0;
        if (field.edit->text().trimmed().isEmpty())
            continue;
        if (!parseQuantity(field.edit->text(), unit.base, unit, field.target)) {
            ui::setMessage(m_message, T("ingredientstab.isn_t_quantity_in_such").arg(field.name, unit.symbol));
            field.edit->setFocus();
            return;
        }
    }

    try {
        if (m_id == 0)
            m_id = m_services.ingredients().create(i);
        else
            m_services.ingredients().update(i);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

IngredientsTab::IngredientsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("ingredientsTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QHBoxLayout *filters = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setObjectName(QStringLiteral("search"));
    m_search->setPlaceholderText(T("ingredientstab.search_by_name"));
    m_search->setClearButtonEnabled(true);
    m_category = new QComboBox;
    m_category->setObjectName(QStringLiteral("categoryFilter"));
    m_location = new QComboBox;
    m_location->setObjectName(QStringLiteral("locationFilter"));
    m_showInactive = new QCheckBox(T("ingredientstab.show_inactive"));
    m_showInactive->setObjectName(QStringLiteral("showInactive"));
    QLabel *searchLabel = new QLabel(T("ingredientstab.find"));
    searchLabel->setBuddy(m_search);
    filters->addWidget(searchLabel);
    filters->addWidget(m_search, 2);
    filters->addWidget(m_category, 1);
    filters->addWidget(m_location, 1);
    filters->addWidget(m_showInactive);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("ingredientsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("ingredientstab.name_2") << T("ingredientstab.category_2") << T("ingredientstab.location") << T("ingredientstab.on_hand")
                                                     << T("ingredientstab.stock_value") << T("ingredientstab.average_cost") << T("ingredientstab.reorder_level_3")
                                                     << T("ingredientstab.status"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);

    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    layout->addWidget(m_summary);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(T("ingredientstab.new_ingredient_2"));
    add->setObjectName(QStringLiteral("newIngredient"));
    m_edit = new QPushButton(T("ingredientstab.edit"));
    m_edit->setObjectName(QStringLiteral("editIngredient"));
    m_toggle = new QPushButton(T("ingredientstab.deactivate"));
    m_toggle->setObjectName(QStringLiteral("toggleIngredient"));
    m_delete = new QPushButton(T("ingredientstab.delete"));
    m_delete->setObjectName(QStringLiteral("deleteIngredient"));
    buttons->addWidget(add);
    buttons->addWidget(m_edit);
    buttons->addWidget(m_toggle);
    buttons->addWidget(m_delete);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_search, &QLineEdit::textChanged, this, &IngredientsTab::refresh);
    connect(m_category, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &IngredientsTab::refresh);
    connect(m_location, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &IngredientsTab::refresh);
    connect(m_showInactive, &QCheckBox::toggled, this, &IngredientsTab::refresh);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &IngredientsTab::updateButtons);
    connect(m_table, &QTableView::activated, this, &IngredientsTab::editIngredient);
    connect(add, &QPushButton::clicked, this, &IngredientsTab::newIngredient);
    connect(m_edit, &QPushButton::clicked, this, &IngredientsTab::editIngredient);
    connect(m_toggle, &QPushButton::clicked, this, &IngredientsTab::toggleActive);
    connect(m_delete, &QPushButton::clicked, this, &IngredientsTab::deleteIngredient);

    refresh();
}

void IngredientsTab::fillFilters()
{
    const qint64 category = m_category->count() ? m_category->currentData().toLongLong() : 0;
    const qint64 location = m_location->count() ? m_location->currentData().toLongLong() : 0;
    fillListCombo(m_category, m_services.lists(), ListKind::IngredientCategory, category, T("ingredientstab.all_categories"));
    fillListCombo(m_location, m_services.lists(), ListKind::Location, location, T("ingredientstab.all_locations"));
}

void IngredientsTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    m_model->removeRows(0, m_model->rowCount());
    try {
        fillFilters();
        const Currency home = m_services.currencies().home();
        IngredientFilter filter;
        filter.search = m_search->text();
        filter.categoryId = m_category->currentData().toLongLong();
        filter.locationId = m_location->currentData().toLongLong();
        filter.includeInactive = m_showInactive->isChecked();
        qint64 total = 0;
        const QList<Ingredient> list = m_services.ingredients().list(filter);
        for (const Ingredient &i : list) {
            const Unit unit = i.unit();
            QString status;
            if (!i.active)
                status = T("ingredientstab.inactive_2");
            else if (i.onHand < 0)
                status = T("ingredientstab.below_zero");
            else if (i.isLow())
                status = T("ingredientstab.low");
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(i.name, false, i.id) << ui::cell(i.categoryName) << ui::cell(i.locationName)
                               << ui::cell(formatQuantity(i.onHand, unit), true)
                               << ui::cell(m_services.currencies().both(i.stockValue), true)
                               << ui::cell(i.hasCost() ? T("ingredientstab.per").arg(m_services.currencies().both(i.averageCostPerUnit()),
                                                                              unit.symbol)
                                                       : T("ingredientstab.no_cost_yet"),
                                           true)
                               << ui::cell(i.reorderLevel > 0 ? formatQuantity(i.reorderLevel, unit) : QString(), true)
                               << ui::cell(status));
            total += i.stockValue;
        }
        m_summary->setText(T("ingredientstab.ingredients_shown_stock_value").arg(list.size()).arg(m_services.currencies().both(total)));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    ui::selectId(m_table, keep);
    updateButtons();
}

void IngredientsTab::updateButtons()
{
    const qint64 id = ui::selectedId(m_table);
    m_edit->setEnabled(id != 0);
    m_toggle->setEnabled(id != 0);
    m_delete->setEnabled(id != 0);
    if (id == 0)
        return;
    try {
        const Ingredient i = m_services.ingredients().get(id);
        m_toggle->setText(i.active ? T("ingredientstab.deactivate") : T("ingredientstab.activate"));
        m_delete->setEnabled(!m_services.ingredients().hasHistory(id));
    } catch (const Error &) {
    }
}

void IngredientsTab::newIngredient()
{
    IngredientDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    ui::setMessage(m_message, QString());
    refresh();
    ui::selectId(m_table, dialog.ingredientId());
}

void IngredientsTab::editIngredient()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    IngredientDialog dialog(m_services, id, this);
    if (dialog.exec() == QDialog::Accepted) {
        ui::setMessage(m_message, QString());
        refresh();
    }
}

void IngredientsTab::toggleActive()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const Ingredient i = m_services.ingredients().get(id);
        m_services.ingredients().setActive(id, !i.active);
        ui::setMessage(m_message,
                       i.active ? T("ingredientstab.deactivated_its_history_is_kept").arg(i.name)
                                : T("ingredientstab.activated").arg(i.name),
                       false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void IngredientsTab::deleteIngredient()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const Ingredient i = m_services.ingredients().get(id);
        if (!ui::confirm(this, T("ingredientstab.delete_it_has_never_been").arg(i.name)))
            return;
        m_services.ingredients().remove(id);
        ui::setMessage(m_message, T("ingredientstab.deleted").arg(i.name), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

} // namespace rm
