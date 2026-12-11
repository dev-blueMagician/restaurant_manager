#include "recipespage.h"
#include "texts.h"

#include "currencies.h"
#include "currencyui.h"
#include "decimal.h"
#include "error.h"
#include "menu.h"
#include "recipeeditor.h"
#include "services.h"
#include "settings.h"
#include "uihelpers.h"

#include <QBrush>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

namespace {

QPlainTextEdit *notesBox(const QString &text)
{
    QPlainTextEdit *edit = new QPlainTextEdit(text);
    edit->setObjectName(QStringLiteral("notes"));
    edit->setTabChangesFocus(true);
    edit->setFixedHeight(edit->fontMetrics().lineSpacing() * 2 + 12);
    return edit;
}

QDialogButtonBox *saveButtons(QDialog *dialog)
{
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

// "16.67%" from basis points.
QString percent(qint64 basisPoints)
{
    return formatScaled(basisPoints, 2, 0) + QLatin1Char('%');
}

// The cost of one display unit of a prep recipe, from the cost of a batch.
qint64 costPerUnit(qint64 batchCost, qint64 batchQuantity, const Unit &unit)
{
    if (batchQuantity <= 0)
        return 0;
    return mulDiv(batchCost, 1, batchQuantity, unit.exponent + kQuantityScale, 0);
}

QString missingText(const Costing &costing)
{
    return T("recipespage.no_cost_for").arg(costing.missing.join(QStringLiteral(", ")));
}

const QColor kAboveTarget(255, 228, 196);

} // namespace

// --- DishDialog ---

DishDialog::DishDialog(Services &services, qint64 id, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_id(id)
{
    ui::prepareDialog(this);
    setWindowTitle(id == 0 ? T("recipespage.new_dish") : T("recipespage.edit_dish"));
    Dish d;
    if (id != 0)
        d = services.menu().dish(id);
    const Currency home = services.currencies().home();

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_name = new QLineEdit(d.name);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(100);
    form->addRow(T("recipespage.name"), m_name);
    m_category = new QComboBox;
    m_category->setObjectName(QStringLiteral("category"));
    for (const MenuCategory &c : services.menu().categories(true)) {
        if (c.active || c.id == d.categoryId)
            m_category->addItem(c.active ? c.name : T("recipespage.inactive").arg(c.name), c.id);
    }
    ui::selectData(m_category, d.categoryId);
    form->addRow(T("recipespage.category"), m_category);
    m_price = new QLineEdit(id == 0 ? QString() : formatAmount(d.price, home));
    m_price->setObjectName(QStringLiteral("price"));
    // A price in each of the three currencies, set separately.
    QHBoxLayout *priceRow = new QHBoxLayout;
    priceRow->addWidget(ui::currencyLabel(0, home.name));
    priceRow->addWidget(m_price, 1);
    const qint64 prices[3] = { d.price, d.priceB, d.priceC };
    static const char *const priceNames[3] = { "price", "priceB", "priceC" };
    m_priceB = nullptr;
    m_priceC = nullptr;
    for (int i = 1; i < 3; ++i) {
        const Currency c = services.currencies().atPlace(i);
        if (!c.isValid())
            continue;
        QLineEdit *edit = new QLineEdit(id == 0 ? QString() : formatAmount(prices[i], c));
        edit->setObjectName(QLatin1String(priceNames[i]));
        priceRow->addSpacing(10);
        priceRow->addWidget(ui::currencyLabel(i, c.name));
        priceRow->addWidget(edit, 1);
        (i == 1 ? m_priceB : m_priceC) = edit;
    }
    form->addRow(T("recipespage.selling_price"), priceRow);
    m_notes = notesBox(d.notes);
    form->addRow(T("recipespage.notes"), m_notes);
    m_active = new QCheckBox(T("recipespage.active"));
    m_active->setObjectName(QStringLiteral("active"));
    m_active->setChecked(d.active);
    form->addRow(QString(), m_active);
    layout->addLayout(form);

    QGroupBox *recipeBox = new QGroupBox(T("recipespage.recipe_for_one_portion"));
    QVBoxLayout *recipeLayout = new QVBoxLayout(recipeBox);
    m_editor = new RecipeEditor(services, 0);
    recipeLayout->addWidget(m_editor);
    QLabel *help = ui::hintLabel(T("recipespage.stock_used_is_quantity_divided"));
    help->setWordWrap(true);
    recipeLayout->addWidget(help);
    layout->addWidget(recipeBox, 1);

    m_costing = ui::plainLabel();
    m_costing->setObjectName(QStringLiteral("costing"));
    m_costing->setWordWrap(true);
    layout->addWidget(m_costing);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = saveButtons(this);
    connect(buttons, &QDialogButtonBox::accepted, this, &DishDialog::save);
    layout->addWidget(buttons);

    m_editor->setLines(d.lines);
    connect(m_editor, &RecipeEditor::changed, this, &DishDialog::updateCosting);
    connect(m_price, &QLineEdit::textChanged, this, &DishDialog::updateCosting);
    updateCosting();
    resize(720, 600);
}

void DishDialog::updateCosting()
{
    QList<RecipeLine> lines;
    QString error;
    if (!m_editor->lines(&lines, &error)) {
        m_costing->setText(error);
        return;
    }
    try {
        const Currency home = m_services.currencies().home();
        Dish d;
        d.lines = lines;
        if (!parseMoney(m_price->text(), home, &d.price))
            d.price = 0;
        const DishCosting dc = m_services.menu().costDish(d);
        QStringList parts;
        if (!dc.hasRecipe) {
            parts << T("recipespage.no_recipe_this_dish_uses");
        } else {
            parts << T("recipespage.cost_per_portion").arg(m_services.currencies().both(dc.costing.cost));
            if (d.price > 0) {
                parts << T("recipespage.food_cost").arg(percent(dc.foodCost))
                      << T("recipespage.gross_margin").arg(m_services.currencies().both(dc.margin));
                if (dc.aboveTarget)
                    parts << T("recipespage.above_target_of")
                                 .arg(percent(m_services.settings().targetFoodCostBasisPoints()));
            }
            if (!dc.costing.complete)
                parts << missingText(dc.costing);
        }
        m_costing->setText(parts.join(QStringLiteral(" | ")));
    } catch (const Error &e) {
        m_costing->setText(e.message());
    }
}

void DishDialog::save()
{
    Dish d;
    try {
        if (m_id != 0)
            d = m_services.menu().dish(m_id);
        d.id = m_id;
        d.name = m_name->text();
        d.categoryId = m_category->currentData().toLongLong();
        QLineEdit *const others[3] = { nullptr, m_priceB, m_priceC };
        qint64 *const values[3] = { nullptr, &d.priceB, &d.priceC };
        for (int i = 1; i < 3; ++i) {
            const Currency c = m_services.currencies().atPlace(i);
            if (others[i] && !parseMoney(others[i]->text(), c, values[i])) {
                ui::setMessage(m_message, T("recipespage.enter_price_b").arg(c.name));
                others[i]->setFocus();
                return;
            }
        }
        if (!parseMoney(m_price->text(), m_services.currencies().home(), &d.price)) {
            ui::setMessage(m_message, T("recipespage.enter_selling_price_such_as"));
            return;
        }
        d.notes = m_notes->toPlainText();
        d.active = m_active->isChecked();
        QString error;
        if (!m_editor->lines(&d.lines, &error)) {
            ui::setMessage(m_message, error);
            return;
        }
        if (m_id == 0)
            m_id = m_services.menu().createDish(d);
        else
            m_services.menu().updateDish(d);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- PrepDialog ---

PrepDialog::PrepDialog(Services &services, qint64 id, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_id(id)
{
    ui::prepareDialog(this);
    setWindowTitle(id == 0 ? T("recipespage.new_prep_recipe") : T("recipespage.edit_prep_recipe"));
    PrepRecipe p;
    if (id != 0)
        p = services.menu().prep(id);

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_name = new QLineEdit(p.name);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(100);
    m_name->setPlaceholderText(T("recipespage.for_example_tomato_sauce"));
    form->addRow(T("recipespage.name"), m_name);
    m_baseUnit = new QComboBox;
    m_baseUnit->setObjectName(QStringLiteral("baseUnit"));
    m_baseUnit->addItem(T("recipespage.by_weight_g_kg"), int(BaseUnit::Gram));
    m_baseUnit->addItem(T("recipespage.by_volume_ml_l"), int(BaseUnit::Millilitre));
    m_baseUnit->addItem(T("recipespage.by_piece_pcs"), int(BaseUnit::Piece));
    ui::selectData(m_baseUnit, int(p.baseUnit));
    if (id != 0 && services.menu().prepUseCount(id) > 0) {
        m_baseUnit->setEnabled(false);
        m_baseUnit->setToolTip(T("recipespage.other_recipes_use_this_one"));
    }
    form->addRow(T("recipespage.measured"), m_baseUnit);
    m_yield = new QLineEdit;
    m_yield->setObjectName(QStringLiteral("batchYield"));
    m_displayUnit = new QComboBox;
    m_displayUnit->setObjectName(QStringLiteral("displayUnit"));
    QHBoxLayout *yieldRow = new QHBoxLayout;
    yieldRow->addWidget(m_yield, 1);
    yieldRow->addWidget(m_displayUnit);
    form->addRow(T("recipespage.one_batch_makes"), yieldRow);
    m_notes = notesBox(p.notes);
    form->addRow(T("recipespage.notes"), m_notes);
    m_active = new QCheckBox(T("recipespage.active"));
    m_active->setObjectName(QStringLiteral("active"));
    m_active->setChecked(p.active);
    form->addRow(QString(), m_active);
    layout->addLayout(form);

    QGroupBox *recipeBox = new QGroupBox(T("recipespage.what_goes_into_one_batch"));
    QVBoxLayout *recipeLayout = new QVBoxLayout(recipeBox);
    m_editor = new RecipeEditor(services, id);
    recipeLayout->addWidget(m_editor);
    QLabel *help = ui::hintLabel(T("recipespage.prep_recipes_aren_t_kept"));
    help->setWordWrap(true);
    recipeLayout->addWidget(help);
    layout->addWidget(recipeBox, 1);

    m_costing = ui::plainLabel();
    m_costing->setObjectName(QStringLiteral("costing"));
    m_costing->setWordWrap(true);
    layout->addWidget(m_costing);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = saveButtons(this);
    connect(buttons, &QDialogButtonBox::accepted, this, &PrepDialog::save);
    layout->addWidget(buttons);

    baseUnitChanged();
    ui::selectData(m_displayUnit, p.displayUnit);
    if (id != 0)
        m_yield->setText(formatQuantity(p.yieldQuantity, p.unit(), false));
    m_editor->setLines(p.lines);
    connect(m_baseUnit, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &PrepDialog::baseUnitChanged);
    connect(m_displayUnit, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &PrepDialog::updateCosting);
    connect(m_yield, &QLineEdit::textChanged, this, &PrepDialog::updateCosting);
    connect(m_editor, &RecipeEditor::changed, this, &PrepDialog::updateCosting);
    updateCosting();
    resize(720, 600);
}

void PrepDialog::baseUnitChanged()
{
    const BaseUnit base = BaseUnit(m_baseUnit->currentData().toInt());
    m_displayUnit->blockSignals(true);
    m_displayUnit->clear();
    for (const Unit &unit : unitsFor(base))
        m_displayUnit->addItem(unit.symbol, unit.symbol);
    // A batch is usually measured in the larger unit: L, kg.
    if (base != BaseUnit::Piece)
        m_displayUnit->setCurrentIndex(m_displayUnit->count() - 1);
    m_displayUnit->blockSignals(false);
    updateCosting();
}

bool PrepDialog::readYield(qint64 *quantity) const
{
    const BaseUnit base = BaseUnit(m_baseUnit->currentData().toInt());
    Unit unit;
    if (!findUnit(base, m_displayUnit->currentData().toString(), &unit))
        unit = baseUnit(base);
    return parseQuantity(m_yield->text(), base, unit, quantity) && *quantity > 0;
}

void PrepDialog::updateCosting()
{
    QList<RecipeLine> lines;
    QString error;
    if (!m_editor->lines(&lines, &error)) {
        m_costing->setText(error);
        return;
    }
    try {
        const Currency home = m_services.currencies().home();
        const Costing costing = m_services.menu().cost(lines);
        QStringList parts;
        parts << T("recipespage.cost_per_batch").arg(m_services.currencies().both(costing.cost));
        qint64 quantity = 0;
        if (readYield(&quantity)) {
            const BaseUnit base = BaseUnit(m_baseUnit->currentData().toInt());
            Unit unit;
            if (!findUnit(base, m_displayUnit->currentData().toString(), &unit))
                unit = baseUnit(base);
            parts << T("recipespage.cost_per").arg(unit.symbol, m_services.currencies().both(costPerUnit(costing.cost, quantity, unit)));
        }
        if (!costing.complete)
            parts << missingText(costing);
        m_costing->setText(parts.join(QStringLiteral(" | ")));
    } catch (const Error &e) {
        m_costing->setText(e.message());
    }
}

void PrepDialog::save()
{
    PrepRecipe p;
    try {
        if (m_id != 0)
            p = m_services.menu().prep(m_id);
        p.id = m_id;
        p.name = m_name->text();
        p.baseUnit = BaseUnit(m_baseUnit->currentData().toInt());
        p.displayUnit = m_displayUnit->currentData().toString();
        if (!readYield(&p.yieldQuantity)) {
            ui::setMessage(m_message, T("recipespage.enter_how_much_one_batch").arg(p.displayUnit));
            return;
        }
        p.notes = m_notes->toPlainText();
        p.active = m_active->isChecked();
        QString error;
        if (!m_editor->lines(&p.lines, &error)) {
            ui::setMessage(m_message, error);
            return;
        }
        if (m_id == 0)
            m_id = m_services.menu().createPrep(p);
        else
            m_services.menu().updatePrep(p);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- DishesTab ---

DishesTab::DishesTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("dishesTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *filters = new QHBoxLayout;
    m_category = new QComboBox;
    m_category->setObjectName(QStringLiteral("categoryFilter"));
    QLabel *categoryLabel = new QLabel(T("recipespage.category"));
    categoryLabel->setBuddy(m_category);
    m_showInactive = new QCheckBox(T("recipespage.show_inactive"));
    m_showInactive->setObjectName(QStringLiteral("showInactive"));
    filters->addWidget(categoryLabel);
    filters->addWidget(m_category);
    filters->addWidget(m_showInactive);
    filters->addStretch(1);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("dishesTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("recipespage.dish") << T("recipespage.category_2") << T("recipespage.price")
                                                     << T("recipespage.cost_per_portion_2") << T("recipespage.food_cost_2") << T("recipespage.gross_margin_2")
                                                     << T("recipespage.notes_2"));
    m_table->setModel(m_model);
    ui::colorMoney(m_table, m_services.currencies());
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    layout->addWidget(m_summary);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(T("recipespage.new_dish_2"));
    add->setObjectName(QStringLiteral("newDish"));
    QPushButton *edit = new QPushButton(T("recipespage.edit"));
    edit->setObjectName(QStringLiteral("editDish"));
    m_toggle = new QPushButton(T("recipespage.deactivate"));
    m_toggle->setObjectName(QStringLiteral("toggleDish"));
    QPushButton *remove = new QPushButton(T("recipespage.delete"));
    remove->setObjectName(QStringLiteral("deleteDish"));
    buttons->addWidget(add);
    buttons->addWidget(edit);
    buttons->addWidget(m_toggle);
    buttons->addWidget(remove);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_category, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, &DishesTab::refresh);
    connect(m_showInactive, &QCheckBox::toggled, this, &DishesTab::refresh);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &DishesTab::selectionChanged);
    connect(m_table, &QTableView::activated, this, &DishesTab::editDish);
    connect(add, &QPushButton::clicked, this, &DishesTab::newDish);
    connect(edit, &QPushButton::clicked, this, &DishesTab::editDish);
    connect(m_toggle, &QPushButton::clicked, this, &DishesTab::toggleDish);
    connect(remove, &QPushButton::clicked, this, &DishesTab::deleteDish);
    refresh();
}

void DishesTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    const qint64 category = m_category->currentData().toLongLong();
    m_model->removeRows(0, m_model->rowCount());
    try {
        m_category->clear();
        m_category->addItem(T("recipespage.all_categories"), 0);
        for (const MenuCategory &c : m_services.menu().categories(true))
            m_category->addItem(c.name, c.id);
        ui::selectData(m_category, category);

        const Currency home = m_services.currencies().home();
        int above = 0, count = 0;
        for (const Dish &d : m_services.menu().dishes(m_showInactive->isChecked(), category)) {
            const DishCosting dc = m_services.menu().costDish(d);
            QStringList notes;
            if (!d.active)
                notes << T("recipespage.inactive_2");
            if (!dc.hasRecipe)
                notes << T("recipespage.no_recipe");
            if (!dc.costing.complete)
                notes << missingText(dc.costing);
            if (dc.aboveTarget)
                notes << T("recipespage.above_target");
            const bool costed = dc.hasRecipe;
            QList<QStandardItem *> row;
            row << ui::cell(d.name, false, d.id) << ui::cell(d.categoryName)
                << ui::cell(m_services.currencies().bothNative(d.price, d.priceB, d.priceC), true)
                << ui::cell(costed ? m_services.currencies().both(dc.costing.cost) : QString(), true)
                << ui::cell(costed && d.price > 0 ? percent(dc.foodCost) : QString(), true)
                << ui::cell(costed ? m_services.currencies().both(dc.margin) : QString(), true)
                << ui::cell(notes.join(QStringLiteral("; ")));
            if (dc.aboveTarget) {
                ++above;
                for (QStandardItem *item : row)
                    item->setBackground(kAboveTarget);
            }
            m_model->appendRow(row);
            ++count;
        }
        const QString target = percent(m_services.settings().targetFoodCostBasisPoints());
        m_summary->setText(above == 0 ? T("recipespage.dishes_none_above_target", count).arg(target)
                                      : T("recipespage.dishes_above_target", count)
                                            .arg(above)
                                            .arg(target));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    if (!ui::selectId(m_table, keep) && m_model->rowCount() > 0)
        m_table->selectRow(0);
    selectionChanged();
}

void DishesTab::selectionChanged()
{
    const qint64 id = ui::selectedId(m_table);
    bool active = true;
    if (id != 0) {
        try {
            active = m_services.menu().dish(id).active;
        } catch (const Error &) {
        }
    }
    m_toggle->setText(active ? T("recipespage.deactivate") : T("recipespage.activate"));
}

void DishesTab::newDish()
{
    DishDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_table, dialog.dishId());
}

void DishesTab::editDish()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        DishDialog dialog(m_services, id, this);
        if (dialog.exec() == QDialog::Accepted)
            refresh();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void DishesTab::toggleDish()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const Dish d = m_services.menu().dish(id);
        m_services.menu().setDishActive(id, !d.active);
        ui::setMessage(m_message, d.active ? T("recipespage.deactivated_it_is_no_longer").arg(d.name)
                                           : T("recipespage.activated").arg(d.name),
                       false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void DishesTab::deleteDish()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const Dish d = m_services.menu().dish(id);
        if (m_services.menu().isDishUsed(id)) {
            ui::setMessage(m_message, T("recipespage.has_been_sold_so_it").arg(d.name));
            return;
        }
        if (!ui::confirm(this, T("recipespage.delete_and_its_recipe").arg(d.name)))
            return;
        m_services.menu().removeDish(id);
        ui::setMessage(m_message, T("recipespage.deleted").arg(d.name), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

// --- PrepsTab ---

PrepsTab::PrepsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("prepsTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    m_showInactive = new QCheckBox(T("recipespage.show_inactive"));
    m_showInactive->setObjectName(QStringLiteral("showInactive"));
    layout->addWidget(m_showInactive);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("prepsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("recipespage.prep_recipe") << T("recipespage.one_batch_makes_2")
                                                     << T("recipespage.cost_per_batch_2") << T("recipespage.cost_per_unit") << T("recipespage.used_in")
                                                     << T("recipespage.notes_2"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(T("recipespage.new_prep_recipe_2"));
    add->setObjectName(QStringLiteral("newPrep"));
    QPushButton *edit = new QPushButton(T("recipespage.edit"));
    edit->setObjectName(QStringLiteral("editPrep"));
    m_toggle = new QPushButton(T("recipespage.deactivate"));
    m_toggle->setObjectName(QStringLiteral("togglePrep"));
    QPushButton *remove = new QPushButton(T("recipespage.delete"));
    remove->setObjectName(QStringLiteral("deletePrep"));
    buttons->addWidget(add);
    buttons->addWidget(edit);
    buttons->addWidget(m_toggle);
    buttons->addWidget(remove);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_showInactive, &QCheckBox::toggled, this, &PrepsTab::refresh);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PrepsTab::selectionChanged);
    connect(m_table, &QTableView::activated, this, &PrepsTab::editPrep);
    connect(add, &QPushButton::clicked, this, &PrepsTab::newPrep);
    connect(edit, &QPushButton::clicked, this, &PrepsTab::editPrep);
    connect(m_toggle, &QPushButton::clicked, this, &PrepsTab::togglePrep);
    connect(remove, &QPushButton::clicked, this, &PrepsTab::deletePrep);
    refresh();
}

void PrepsTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    m_model->removeRows(0, m_model->rowCount());
    try {
        const Currency home = m_services.currencies().home();
        for (const PrepRecipe &p : m_services.menu().preps(m_showInactive->isChecked())) {
            const Costing costing = m_services.menu().costPrep(p);
            const Unit unit = p.unit();
            QStringList notes;
            if (!p.active)
                notes << T("recipespage.inactive_2");
            if (!costing.complete)
                notes << missingText(costing);
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(p.name, false, p.id) << ui::cell(formatQuantity(p.yieldQuantity, unit), true)
                               << ui::cell(m_services.currencies().both(costing.cost), true)
                               << ui::cell(T("recipespage.per")
                                               .arg(m_services.currencies().both(costPerUnit(costing.cost, p.yieldQuantity, unit)),
                                                    unit.symbol),
                                           true)
                               << ui::cell(T("recipespage.recipes", m_services.menu().prepUseCount(p.id)), true)
                               << ui::cell(notes.join(QStringLiteral("; "))));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    if (!ui::selectId(m_table, keep) && m_model->rowCount() > 0)
        m_table->selectRow(0);
    selectionChanged();
}

void PrepsTab::selectionChanged()
{
    const qint64 id = ui::selectedId(m_table);
    bool active = true;
    if (id != 0) {
        try {
            active = m_services.menu().prep(id).active;
        } catch (const Error &) {
        }
    }
    m_toggle->setText(active ? T("recipespage.deactivate") : T("recipespage.activate"));
}

void PrepsTab::newPrep()
{
    PrepDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_table, dialog.prepId());
}

void PrepsTab::editPrep()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        PrepDialog dialog(m_services, id, this);
        if (dialog.exec() == QDialog::Accepted)
            refresh();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void PrepsTab::togglePrep()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const PrepRecipe p = m_services.menu().prep(id);
        m_services.menu().setPrepActive(id, !p.active);
        ui::setMessage(m_message, p.active ? T("recipespage.deactivated_recipes_that_use_it").arg(p.name)
                                           : T("recipespage.activated").arg(p.name),
                       false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void PrepsTab::deletePrep()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const PrepRecipe p = m_services.menu().prep(id);
        if (m_services.menu().prepUseCount(id) > 0) {
            ui::setMessage(m_message,
                           T("recipespage.is_used_in_other_recipes").arg(p.name));
            return;
        }
        if (!ui::confirm(this, T("recipespage.delete_2").arg(p.name)))
            return;
        m_services.menu().removePrep(id);
        ui::setMessage(m_message, T("recipespage.deleted").arg(p.name), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

// --- MenuCategoriesTab ---

MenuCategoriesTab::MenuCategoriesTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("menuCategoriesTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(ui::plainLabel(T("recipespage.categories_appear_on_sales_sheet")));
    m_items = new QListWidget;
    m_items->setObjectName(QStringLiteral("categories"));
    layout->addWidget(m_items, 1);

    QHBoxLayout *editRow = new QHBoxLayout;
    m_name = new QLineEdit;
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(60);
    QLabel *nameLabel = new QLabel(T("recipespage.name"));
    nameLabel->setBuddy(m_name);
    QPushButton *addButton = new QPushButton(T("recipespage.add"));
    addButton->setObjectName(QStringLiteral("add"));
    QPushButton *renameButton = new QPushButton(T("recipespage.rename"));
    renameButton->setObjectName(QStringLiteral("rename"));
    QPushButton *upButton = new QPushButton(T("recipespage.move_up"));
    upButton->setObjectName(QStringLiteral("moveUp"));
    QPushButton *downButton = new QPushButton(T("recipespage.move_down"));
    downButton->setObjectName(QStringLiteral("moveDown"));
    m_toggle = new QPushButton(T("recipespage.deactivate"));
    m_toggle->setObjectName(QStringLiteral("toggle"));
    QPushButton *deleteButton = new QPushButton(T("recipespage.delete_3"));
    deleteButton->setObjectName(QStringLiteral("delete"));
    editRow->addWidget(nameLabel);
    editRow->addWidget(m_name, 1);
    editRow->addWidget(addButton);
    editRow->addWidget(renameButton);
    editRow->addWidget(upButton);
    editRow->addWidget(downButton);
    editRow->addWidget(m_toggle);
    editRow->addWidget(deleteButton);
    layout->addLayout(editRow);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_items, &QListWidget::currentRowChanged, this, &MenuCategoriesTab::selectionChanged);
    connect(addButton, &QPushButton::clicked, this, &MenuCategoriesTab::add);
    connect(m_name, &QLineEdit::returnPressed, this, &MenuCategoriesTab::add);
    connect(renameButton, &QPushButton::clicked, this, &MenuCategoriesTab::rename);
    connect(upButton, &QPushButton::clicked, this, &MenuCategoriesTab::moveUp);
    connect(downButton, &QPushButton::clicked, this, &MenuCategoriesTab::moveDown);
    connect(m_toggle, &QPushButton::clicked, this, &MenuCategoriesTab::toggleActive);
    connect(deleteButton, &QPushButton::clicked, this, &MenuCategoriesTab::remove);
    refresh();
}

qint64 MenuCategoriesTab::selectedId() const
{
    QListWidgetItem *item = m_items->currentItem();
    return item ? item->data(Qt::UserRole).toLongLong() : 0;
}

void MenuCategoriesTab::refresh()
{
    const qint64 keep = selectedId();
    m_items->clear();
    try {
        for (const MenuCategory &c : m_services.menu().categories(true)) {
            QListWidgetItem *row = new QListWidgetItem(c.active ? c.name : T("recipespage.inactive").arg(c.name));
            row->setData(Qt::UserRole, c.id);
            row->setData(Qt::UserRole + 1, c.active);
            row->setData(Qt::UserRole + 2, c.name);
            if (!c.active)
                row->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
            m_items->addItem(row);
            if (c.id == keep)
                m_items->setCurrentItem(row);
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    selectionChanged();
}

void MenuCategoriesTab::selectionChanged()
{
    QListWidgetItem *item = m_items->currentItem();
    const bool active = !item || item->data(Qt::UserRole + 1).toBool();
    m_toggle->setText(active ? T("recipespage.deactivate") : T("recipespage.activate"));
    if (item)
        m_name->setText(item->data(Qt::UserRole + 2).toString());
}

void MenuCategoriesTab::add()
{
    try {
        const qint64 id = m_services.menu().addCategory(m_name->text());
        ui::setMessage(m_message, T("recipespage.added"), false);
        refresh();
        for (int i = 0; i < m_items->count(); ++i) {
            if (m_items->item(i)->data(Qt::UserRole).toLongLong() == id)
                m_items->setCurrentRow(i);
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void MenuCategoriesTab::rename()
{
    const qint64 id = selectedId();
    if (id == 0) {
        ui::setMessage(m_message, T("recipespage.choose_category_to_rename"));
        return;
    }
    try {
        m_services.menu().renameCategory(id, m_name->text());
        ui::setMessage(m_message, T("recipespage.renamed"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    refresh();
}

void MenuCategoriesTab::moveUp()
{
    move(-1);
}

void MenuCategoriesTab::moveDown()
{
    move(1);
}

void MenuCategoriesTab::move(int delta)
{
    const qint64 id = selectedId();
    if (id == 0)
        return;
    try {
        m_services.menu().moveCategory(id, delta);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    refresh();
}

void MenuCategoriesTab::toggleActive()
{
    QListWidgetItem *item = m_items->currentItem();
    if (!item)
        return;
    const bool active = item->data(Qt::UserRole + 1).toBool();
    try {
        m_services.menu().setCategoryActive(selectedId(), !active);
        ui::setMessage(m_message, active ? T("recipespage.deactivated_its_dishes_stay_on")
                                         : T("recipespage.activated_2"),
                       false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    refresh();
}

void MenuCategoriesTab::remove()
{
    QListWidgetItem *item = m_items->currentItem();
    if (!item)
        return;
    const qint64 id = selectedId();
    const QString name = item->data(Qt::UserRole + 2).toString();
    try {
        if (m_services.menu().isCategoryUsed(id)) {
            ui::setMessage(m_message, T("recipespage.has_dishes_so_it_can").arg(name));
            return;
        }
        if (!ui::confirm(this, T("recipespage.delete_4").arg(name)))
            return;
        m_services.menu().removeCategory(id);
        ui::setMessage(m_message, T("recipespage.deleted_2"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    refresh();
}

// --- RecipesPage ---

RecipesPage::RecipesPage(Services &services, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("recipesPage"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(ui::headingLabel(T("recipespage.recipes_menu")));
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("recipesTabs"));
    m_tabs->addTab(new DishesTab(services), T("recipespage.dishes"));
    m_tabs->addTab(new PrepsTab(services), T("recipespage.prep_recipes"));
    m_tabs->addTab(new MenuCategoriesTab(services), T("recipespage.menu_categories"));
    layout->addWidget(m_tabs, 1);
    connect(m_tabs, &QTabWidget::currentChanged, this, &RecipesPage::refreshCurrent);
}

void RecipesPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refreshCurrent();
}

void RecipesPage::refreshCurrent()
{
    if (QWidget *tab = m_tabs->currentWidget())
        QMetaObject::invokeMethod(tab, "refresh");
}

} // namespace rm
