#ifndef RM_INGREDIENTS_H
#define RM_INGREDIENTS_H

#include "units.h"

#include <QCoreApplication>
#include <QList>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class Database;
class ListService;

// An ingredient (FR-I1) with its current stock (FR-I2). Quantities are thousandths of the base unit and money is
// in home-currency minor units.
struct Ingredient
{
    qint64 id = 0;
    QString name;
    qint64 categoryId = 0; // 0 = none
    qint64 locationId = 0; // 0 = none
    qint64 supplierId = 0; // the preferred supplier; 0 = none
    BaseUnit baseUnit = BaseUnit::Gram;
    QString displayUnit = QStringLiteral("g");
    qint64 reorderLevel = 0;    // 0 = no reorder level
    qint64 reorderQuantity = 0; // 0 = none set
    QString notes;
    bool active = true;

    // Read only: names of the list items, and the stock level.
    QString categoryName;
    QString locationName;
    QString supplierName;
    qint64 onHand = 0;
    qint64 stockValue = 0;
    qint64 costQuantity = 0; // the weighted average cost is costValue / costQuantity
    qint64 costValue = 0;

    Unit unit() const;
    bool hasCost() const { return costQuantity > 0; }
    // The weighted average cost of one display unit, in home minor units. 0 if there is no cost yet.
    qint64 averageCostPerUnit() const;
    bool isLow() const { return active && reorderLevel > 0 && onHand <= reorderLevel; }
};

struct IngredientFilter
{
    QString search; // part of the name, ignoring case
    qint64 categoryId = 0;
    qint64 locationId = 0;
    bool includeInactive = false;
};

class IngredientService
{
    Q_DECLARE_TR_FUNCTIONS(IngredientService)

public:
    IngredientService(Database &db, AuditLog &audit, ListService &lists, const Clock &clock);

    // Sorted by name.
    QList<Ingredient> list(const IngredientFilter &filter = IngredientFilter()) const;
    // Throws Error if there is no such ingredient.
    Ingredient get(qint64 id) const;

    qint64 create(const Ingredient &ingredient);
    void update(const Ingredient &ingredient);
    void setActive(qint64 id, bool active);

    // True once the ingredient has stock movements, or is on a stock count, a recipe or a supplier catalogue. Such
    // an ingredient is deactivated, never deleted, and its base unit is fixed (FR-I1).
    bool hasHistory(qint64 id) const;
    void remove(qint64 id);

private:
    void check(Ingredient *ingredient) const;

    Database &m_db;
    AuditLog &m_audit;
    ListService &m_lists;
    const Clock &m_clock;
};

} // namespace rm

#endif
