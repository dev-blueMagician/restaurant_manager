#include "recipespage.h"

#include "currencies.h"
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
    return MenuService::tr("No cost for: %1").arg(costing.missing.join(QStringLiteral(", ")));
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
    setWindowTitle(id == 0 ? tr("New dish") : tr("Edit dish"));
    Dish d;
    if (id != 0)
        d = services.menu().dish(id);
    const Currency home = services.currencies().home();

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_name = new QLineEdit(d.name);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(100);
    form->addRow(tr("&Name:"), m_name);
    m_category = new QComboBox;
    m_category->setObjectName(QStringLiteral("category"));
    for (const MenuCategory &c : services.menu().categories(true)) {
        if (c.active || c.id == d.categoryId)
            m_category->addItem(c.active ? c.name : tr("%1 (inactive)").arg(c.name), c.id);
    }
    ui::selectData(m_category, d.categoryId);
    form->addRow(tr("&Category:"), m_category);
    m_price = new QLineEdit(id == 0 ? QString() : formatAmount(d.price, home));
    m_price->setObjectName(QStringLiteral("price"));
    QHBoxLayout *priceRow = new QHBoxLayout;
    priceRow->addWidget(m_price, 1);
    priceRow->addWidget(ui::plainLabel(home.code));
    form->addRow(tr("Selling &price:"), priceRow);
    m_notes = notesBox(d.notes);
    form->addRow(tr("N&otes:"), m_notes);
    m_active = new QCheckBox(tr("Acti&ve"));
    m_active->setObjectName(QStringLiteral("active"));
    m_active->setChecked(d.active);
    form->addRow(QString(), m_active);
    layout->addLayout(form);

    QGroupBox *recipeBox = new QGroupBox(tr("Recipe for one portion"));
    QVBoxLayout *recipeLayout = new QVBoxLayout(recipeBox);
    m_editor = new RecipeEditor(services, 0);
    recipeLayout->addWidget(m_editor);
    QLabel *help = ui::plainLabel(tr("The stock used is the quantity divided by the yield: 200 g of fish at 80% yield "
                                     "uses 250 g. A dish with no recipe can still be sold; it uses no stock."));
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
            parts << tr("No recipe: this dish uses no stock.");
        } else {
            parts << tr("Cost per portion: %1").arg(ui::money(home, dc.costing.cost));
            if (d.price > 0) {
                parts << tr("Food cost: %1").arg(percent(dc.foodCost))
                      << tr("Gross margin: %1").arg(ui::money(home, dc.margin));
                if (dc.aboveTarget)
                    parts << tr("Above the target of %1")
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
        if (!parseMoney(m_price->text(), m_services.currencies().home(), &d.price)) {
            ui::setMessage(m_message, tr("Enter the selling price, such as 120."));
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
    setWindowTitle(id == 0 ? tr("New prep recipe") : tr("Edit prep recipe"));
    PrepRecipe p;
    if (id != 0)
        p = services.menu().prep(id);

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_name = new QLineEdit(p.name);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(100);
    m_name->setPlaceholderText(tr("For example: Tomato sauce"));
    form->addRow(tr("&Name:"), m_name);
    m_baseUnit = new QComboBox;
    m_baseUnit->setObjectName(QStringLiteral("baseUnit"));
    m_baseUnit->addItem(tr("By weight (g, kg)"), int(BaseUnit::Gram));
    m_baseUnit->addItem(tr("By volume (ml, L)"), int(BaseUnit::Millilitre));
    m_baseUnit->addItem(tr("By the piece (pcs)"), int(BaseUnit::Piece));
    ui::selectData(m_baseUnit, int(p.baseUnit));
    if (id != 0 && services.menu().prepUseCount(id) > 0) {
        m_baseUnit->setEnabled(false);
        m_baseUnit->setToolTip(tr("Other recipes use this one, so how it is measured can't change."));
    }
    form->addRow(tr("&Measured:"), m_baseUnit);
    m_yield = new QLineEdit;
    m_yield->setObjectName(QStringLiteral("batchYield"));
    m_displayUnit = new QComboBox;
    m_displayUnit->setObjectName(QStringLiteral("displayUnit"));
    QHBoxLayout *yieldRow = new QHBoxLayout;
    yieldRow->addWidget(m_yield, 1);
    yieldRow->addWidget(m_displayUnit);
    form->addRow(tr("One &batch makes:"), yieldRow);
    m_notes = notesBox(p.notes);
    form->addRow(tr("N&otes:"), m_notes);
    m_active = new QCheckBox(tr("Acti&ve"));
    m_active->setObjectName(QStringLiteral("active"));
    m_active->setChecked(p.active);
    form->addRow(QString(), m_active);
    layout->addLayout(form);

    QGroupBox *recipeBox = new QGroupBox(tr("What goes into one batch"));
    QVBoxLayout *recipeLayout = new QVBoxLayout(recipeBox);
    m_editor = new RecipeEditor(services, id);
    recipeLayout->addWidget(m_editor);
    QLabel *help = ui::plainLabel(tr("Prep recipes aren't kept as stock. When sales are saved, they are broken down into "
                                     "their raw ingredients."));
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
        parts << tr("Cost per batch: %1").arg(ui::money(home, costing.cost));
        qint64 quantity = 0;
        if (readYield(&quantity)) {
            const BaseUnit base = BaseUnit(m_baseUnit->currentData().toInt());
            Unit unit;
            if (!findUnit(base, m_displayUnit->currentData().toString(), &unit))
                unit = baseUnit(base);
            parts << tr("Cost per %1: %2").arg(unit.symbol, ui::money(home, costPerUnit(costing.cost, quantity, unit)));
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
            ui::setMessage(m_message, tr("Enter how much one batch makes, such as 2 (in %1).").arg(p.displayUnit));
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
    QLabel *categoryLabel = new QLabel(tr("&Category:"));
    categoryLabel->setBuddy(m_category);
    m_showInactive = new QCheckBox(tr("Show &inactive"));
    m_showInactive->setObjectName(QStringLiteral("showInactive"));
    filters->addWidget(categoryLabel);
    filters->addWidget(m_category);
    filters->addWidget(m_showInactive);
    filters->addStretch(1);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("dishesTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Dish") << tr("Category") << tr("Price")
                                                     << tr("Cost per portion") << tr("Food cost") << tr("Gross margin")
                                                     << tr("Notes"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    layout->addWidget(m_summary);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(tr("&New dish..."));
    add->setObjectName(QStringLiteral("newDish"));
    QPushButton *edit = new QPushButton(tr("&Edit..."));
    edit->setObjectName(QStringLiteral("editDish"));
    m_toggle = new QPushButton(tr("&Deactivate"));
    m_toggle->setObjectName(QStringLiteral("toggleDish"));
    QPushButton *remove = new QPushButton(tr("De&lete"));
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
        m_category->addItem(tr("All categories"), 0);
        for (const MenuCategory &c : m_services.menu().categories(true))
            m_category->addItem(c.name, c.id);
        ui::selectData(m_category, category);

        const Currency home = m_services.currencies().home();
        int above = 0, count = 0;
        for (const Dish &d : m_services.menu().dishes(m_showInactive->isChecked(), category)) {
            const DishCosting dc = m_services.menu().costDish(d);
            QStringList notes;
            if (!d.active)
                notes << tr("Inactive");
            if (!dc.hasRecipe)
                notes << tr("No recipe");
            if (!dc.costing.complete)
                notes << missingText(dc.costing);
            if (dc.aboveTarget)
                notes << tr("Above target");
            const bool costed = dc.hasRecipe;
            QList<QStandardItem *> row;
            row << ui::cell(d.name, false, d.id) << ui::cell(d.categoryName)
                << ui::cell(ui::money(home, d.price), true)
                << ui::cell(costed ? ui::money(home, dc.costing.cost) : QString(), true)
                << ui::cell(costed && d.price > 0 ? percent(dc.foodCost) : QString(), true)
                << ui::cell(costed ? ui::money(home, dc.margin) : QString(), true)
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
        m_summary->setText(above == 0 ? tr("%n dish(es). None is above the target food cost of %1.", nullptr, count).arg(target)
                                      : tr("%n dish(es). %1 above the target food cost of %2 (highlighted).", nullptr, count)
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
    m_toggle->setText(active ? tr("&Deactivate") : tr("Ac&tivate"));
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
        ui::setMessage(m_message, d.active ? tr("%1 deactivated. It is no longer on the sales sheet.").arg(d.name)
                                           : tr("%1 activated.").arg(d.name),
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
            ui::setMessage(m_message, tr("%1 has been sold, so it can only be deactivated.").arg(d.name));
            return;
        }
        if (!ui::confirm(this, tr("Delete %1 and its recipe?").arg(d.name)))
            return;
        m_services.menu().removeDish(id);
        ui::setMessage(m_message, tr("%1 deleted.").arg(d.name), false);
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
    m_showInactive = new QCheckBox(tr("Show &inactive"));
    m_showInactive->setObjectName(QStringLiteral("showInactive"));
    layout->addWidget(m_showInactive);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("prepsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Prep recipe") << tr("One batch makes")
                                                     << tr("Cost per batch") << tr("Cost per unit") << tr("Used in")
                                                     << tr("Notes"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(tr("&New prep recipe..."));
    add->setObjectName(QStringLiteral("newPrep"));
    QPushButton *edit = new QPushButton(tr("&Edit..."));
    edit->setObjectName(QStringLiteral("editPrep"));
    m_toggle = new QPushButton(tr("&Deactivate"));
    m_toggle->setObjectName(QStringLiteral("togglePrep"));
    QPushButton *remove = new QPushButton(tr("De&lete"));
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
                notes << tr("Inactive");
            if (!costing.complete)
                notes << missingText(costing);
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(p.name, false, p.id) << ui::cell(formatQuantity(p.yieldQuantity, unit), true)
                               << ui::cell(ui::money(home, costing.cost), true)
                               << ui::cell(tr("%1 per %2")
                                               .arg(ui::money(home, costPerUnit(costing.cost, p.yieldQuantity, unit)),
                                                    unit.symbol),
                                           true)
                               << ui::cell(tr("%n recipe(s)", nullptr, m_services.menu().prepUseCount(p.id)), true)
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
    m_toggle->setText(active ? tr("&Deactivate") : tr("Ac&tivate"));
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
        ui::setMessage(m_message, p.active ? tr("%1 deactivated. Recipes that use it still work.").arg(p.name)
                                           : tr("%1 activated.").arg(p.name),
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
                           tr("%1 is used in other recipes. Take it out of them first, or deactivate it.").arg(p.name));
            return;
        }
        if (!ui::confirm(this, tr("Delete %1?").arg(p.name)))
            return;
        m_services.menu().removePrep(id);
        ui::setMessage(m_message, tr("%1 deleted.").arg(p.name), false);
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
    layout->addWidget(ui::plainLabel(tr("Categories appear on the sales sheet and in reports in this order.")));
    m_items = new QListWidget;
    m_items->setObjectName(QStringLiteral("categories"));
    layout->addWidget(m_items, 1);

    QHBoxLayout *editRow = new QHBoxLayout;
    m_name = new QLineEdit;
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(60);
    QLabel *nameLabel = new QLabel(tr("&Name:"));
    nameLabel->setBuddy(m_name);
    QPushButton *addButton = new QPushButton(tr("&Add"));
    addButton->setObjectName(QStringLiteral("add"));
    QPushButton *renameButton = new QPushButton(tr("&Rename"));
    renameButton->setObjectName(QStringLiteral("rename"));
    QPushButton *upButton = new QPushButton(tr("Move &up"));
    upButton->setObjectName(QStringLiteral("moveUp"));
    QPushButton *downButton = new QPushButton(tr("Move do&wn"));
    downButton->setObjectName(QStringLiteral("moveDown"));
    m_toggle = new QPushButton(tr("&Deactivate"));
    m_toggle->setObjectName(QStringLiteral("toggle"));
    QPushButton *deleteButton = new QPushButton(tr("D&elete"));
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
            QListWidgetItem *row = new QListWidgetItem(c.active ? c.name : tr("%1 (inactive)").arg(c.name));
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
    m_toggle->setText(active ? tr("&Deactivate") : tr("Ac&tivate"));
    if (item)
        m_name->setText(item->data(Qt::UserRole + 2).toString());
}

void MenuCategoriesTab::add()
{
    try {
        const qint64 id = m_services.menu().addCategory(m_name->text());
        ui::setMessage(m_message, tr("Added."), false);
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
        ui::setMessage(m_message, tr("Choose the category to rename."));
        return;
    }
    try {
        m_services.menu().renameCategory(id, m_name->text());
        ui::setMessage(m_message, tr("Renamed."), false);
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
        ui::setMessage(m_message, active ? tr("Deactivated. Its dishes stay on the sales sheet while they are active.")
                                         : tr("Activated."),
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
            ui::setMessage(m_message, tr("\"%1\" has dishes, so it can only be deactivated.").arg(name));
            return;
        }
        if (!ui::confirm(this, tr("Delete \"%1\"?").arg(name)))
            return;
        m_services.menu().removeCategory(id);
        ui::setMessage(m_message, tr("Deleted."), false);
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
    layout->addWidget(ui::headingLabel(tr("Recipes & menu")));
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("recipesTabs"));
    m_tabs->addTab(new DishesTab(services), tr("&Dishes"));
    m_tabs->addTab(new PrepsTab(services), tr("&Prep recipes"));
    m_tabs->addTab(new MenuCategoriesTab(services), tr("Menu &categories"));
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
