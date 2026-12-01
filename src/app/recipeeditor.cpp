#include "recipeeditor.h"
#include "texts.h"

#include "decimal.h"
#include "error.h"
#include "ingredients.h"
#include "services.h"
#include "uihelpers.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rm {

namespace {

enum Column { ColComponent, ColQuantity, ColUnit, ColYield, ColUsed, ColCount };
const int RoleKind = Qt::UserRole;
const int RoleId = Qt::UserRole + 1;
const int RoleBase = Qt::UserRole + 2;
const int RoleUnit = Qt::UserRole + 3;

QTableWidgetItem *readOnly(const QString &text)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
}

QString componentKey(ComponentKind kind, qint64 id)
{
    return QStringLiteral("%1:%2").arg(kind == ComponentKind::Ingredient ? QLatin1Char('i') : QLatin1Char('p')).arg(id);
}

} // namespace

RecipeEditor::RecipeEditor(Services &services, qint64 ownPrepId, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
    , m_ownPrepId(ownPrepId)
    , m_loading(false)
{
    setObjectName(QStringLiteral("recipeEditor"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_table = new QTableWidget(0, ColCount);
    m_table->setObjectName(QStringLiteral("recipeTable"));
    m_table->setHorizontalHeaderLabels(QStringList() << T("recipeeditor.ingredient_or_prep_recipe") << T("recipeeditor.quantity") << T("recipeeditor.unit")
                                                     << T("recipeeditor.yield") << T("recipeeditor.stock_used"));
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setTabKeyNavigation(false);
    layout->addWidget(m_table, 1);

    QHBoxLayout *addRow = new QHBoxLayout;
    m_component = new QComboBox;
    m_component->setObjectName(QStringLiteral("component"));
    m_quantity = new QLineEdit;
    m_quantity->setObjectName(QStringLiteral("quantity"));
    m_quantity->setPlaceholderText(T("recipeeditor.quantity"));
    m_unit = ui::plainLabel();
    m_yield = new QLineEdit(QStringLiteral("100"));
    m_yield->setObjectName(QStringLiteral("yield"));
    m_yield->setMaximumWidth(60);
    QPushButton *add = new QPushButton(T("recipeeditor.add"));
    add->setObjectName(QStringLiteral("addComponent"));
    QPushButton *remove = new QPushButton(T("recipeeditor.remove"));
    remove->setObjectName(QStringLiteral("removeComponent"));
    addRow->addWidget(m_component, 3);
    addRow->addWidget(m_quantity, 1);
    addRow->addWidget(m_unit);
    addRow->addWidget(ui::plainLabel(T("recipeeditor.yield_2")));
    addRow->addWidget(m_yield);
    addRow->addWidget(add);
    addRow->addWidget(remove);
    layout->addLayout(addRow);

    connect(m_component, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &RecipeEditor::componentPicked);
    connect(add, &QPushButton::clicked, this, &RecipeEditor::addClicked);
    connect(m_quantity, &QLineEdit::returnPressed, this, &RecipeEditor::addClicked);
    connect(remove, &QPushButton::clicked, this, &RecipeEditor::removeClicked);
    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_loading)
            return;
        updateUsed(item->row());
        emit changed();
    });
    fillComponents();
}

void RecipeEditor::fillComponents()
{
    const QSignalBlocker blocker(m_component);
    m_component->clear();
    try {
        for (const Ingredient &i : m_services.ingredients().list())
            m_component->addItem(i.name, componentKey(ComponentKind::Ingredient, i.id));
        for (const PrepRecipe &p : m_services.menu().preps()) {
            if (p.id != m_ownPrepId)
                m_component->addItem(T("recipeeditor.prep_recipe").arg(p.name), componentKey(ComponentKind::Prep, p.id));
        }
    } catch (const Error &) {
    }
    componentPicked();
}

void RecipeEditor::componentPicked()
{
    const QString key = m_component->currentData().toString();
    if (key.isEmpty()) {
        m_unit->clear();
        return;
    }
    RecipeLine line;
    line.kind = key.startsWith(QLatin1Char('i')) ? ComponentKind::Ingredient : ComponentKind::Prep;
    line.componentId = key.mid(2).toLongLong();
    m_services.menu().describe(&line);
    m_unit->setText(line.unit.symbol);
}

void RecipeEditor::setLines(const QList<RecipeLine> &lines)
{
    m_loading = true;
    m_table->setRowCount(0);
    for (const RecipeLine &line : lines)
        addLine(line.kind, line.componentId, formatQuantity(line.quantity, line.unit, false),
                formatScaled(line.yield, 2, 0, false));
    m_loading = false;
    emit changed();
}

void RecipeEditor::addLine(ComponentKind kind, qint64 componentId, const QString &quantity, const QString &yield)
{
    RecipeLine line;
    line.kind = kind;
    line.componentId = componentId;
    m_services.menu().describe(&line);
    const bool wasLoading = m_loading;
    m_loading = true;
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    QTableWidgetItem *name = readOnly(kind == ComponentKind::Prep ? T("recipeeditor.prep_recipe").arg(line.componentName)
                                                                  : line.componentName);
    name->setData(RoleKind, int(kind));
    name->setData(RoleId, componentId);
    name->setData(RoleBase, int(line.unit.base));
    name->setData(RoleUnit, line.unit.symbol);
    m_table->setItem(row, ColComponent, name);
    QTableWidgetItem *quantityItem = new QTableWidgetItem(quantity);
    quantityItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_table->setItem(row, ColQuantity, quantityItem);
    m_table->setItem(row, ColUnit, readOnly(line.unit.symbol));
    QTableWidgetItem *yieldItem = new QTableWidgetItem(yield);
    yieldItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_table->setItem(row, ColYield, yieldItem);
    m_table->setItem(row, ColUsed, readOnly(QString()));
    updateUsed(row);
    m_loading = wasLoading;
    m_table->resizeColumnsToContents();
    if (!m_loading)
        emit changed();
}

int RecipeEditor::lineCount() const
{
    return m_table->rowCount();
}

void RecipeEditor::addClicked()
{
    const QString key = m_component->currentData().toString();
    if (key.isEmpty() || m_quantity->text().trimmed().isEmpty())
        return;
    const ComponentKind kind = key.startsWith(QLatin1Char('i')) ? ComponentKind::Ingredient : ComponentKind::Prep;
    addLine(kind, key.mid(2).toLongLong(), m_quantity->text(), m_yield->text());
    m_quantity->clear();
    m_yield->setText(QStringLiteral("100"));
    m_component->setFocus();
}

void RecipeEditor::removeClicked()
{
    const int row = m_table->currentRow();
    if (row < 0)
        return;
    m_table->removeRow(row);
    emit changed();
}

bool RecipeEditor::lines(QList<RecipeLine> *out, QString *error) const
{
    out->clear();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *name = m_table->item(row, ColComponent);
        RecipeLine line;
        line.kind = ComponentKind(name->data(RoleKind).toInt());
        line.componentId = name->data(RoleId).toLongLong();
        const BaseUnit base = BaseUnit(name->data(RoleBase).toInt());
        if (!findUnit(base, name->data(RoleUnit).toString(), &line.unit))
            line.unit = baseUnit(base);
        if (!parseQuantity(m_table->item(row, ColQuantity)->text(), base, line.unit, &line.quantity)
            || line.quantity <= 0) {
            *error = T("recipeeditor.enter_quantity_of_such_as").arg(name->text(), line.unit.symbol);
            return false;
        }
        qint64 yield = 0;
        if (!parseScaled(m_table->item(row, ColYield)->text(), 2, &yield) || yield <= 0 || yield > 10000) {
            *error = T("recipeeditor.yield_of_must_be_above").arg(name->text());
            return false;
        }
        line.yield = int(yield);
        line.componentName = name->text();
        out->append(line);
    }
    return true;
}

void RecipeEditor::updateUsed(int row)
{
    const QTableWidgetItem *name = m_table->item(row, ColComponent);
    QTableWidgetItem *used = m_table->item(row, ColUsed);
    const QTableWidgetItem *quantityItem = m_table->item(row, ColQuantity);
    const QTableWidgetItem *yieldItem = m_table->item(row, ColYield);
    if (!name || !used || !quantityItem || !yieldItem)
        return;
    const BaseUnit base = BaseUnit(name->data(RoleBase).toInt());
    RecipeLine line;
    if (!findUnit(base, name->data(RoleUnit).toString(), &line.unit))
        line.unit = baseUnit(base);
    qint64 yield = 0;
    QString text;
    if (parseQuantity(quantityItem->text(), base, line.unit, &line.quantity) && line.quantity > 0
        && parseScaled(yieldItem->text(), 2, &yield) && yield > 0 && yield <= 10000) {
        line.yield = int(yield);
        text = formatQuantity(line.used(), line.unit);
    }
    const bool wasLoading = m_loading;
    m_loading = true;
    used->setText(text);
    m_loading = wasLoading;
}

} // namespace rm
