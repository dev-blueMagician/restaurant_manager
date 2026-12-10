#ifndef RM_MENU_H
#define RM_MENU_H

#include "units.h"

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace rm {

class AuditLog;
class Clock;
class CurrencyService;
class Database;
class IngredientService;
class Settings;
class SupplierService;

struct MenuCategory
{
    qint64 id = 0;
    QString name;
    int sortOrder = 0;
    bool active = true;
};

enum class ComponentKind { Ingredient, Prep };

// One line of a recipe (FR-R2): an ingredient or a prep recipe, the quantity for one portion (or one batch, in a
// prep recipe) in thousandths of the component's base unit, and the yield.
struct RecipeLine
{
    qint64 id = 0;
    ComponentKind kind = ComponentKind::Ingredient;
    qint64 componentId = 0;
    QString componentName;
    Unit unit;             // the component's display unit
    qint64 quantity = 0;   // before yield
    int yield = 10000;     // basis points: 8000 is 80%

    // How much stock this line uses: the quantity divided by the yield.
    qint64 used() const;
};

struct Dish
{
    qint64 id = 0;
    QString name;
    qint64 categoryId = 0;
    QString categoryName;
    qint64 price = 0;  // home minor units
    qint64 priceB = 0; // second currency (外货1) minor units (FR-M2)
    qint64 priceC = 0; // third currency (外货2) minor units
    QString notes;
    bool active = true;
    QList<RecipeLine> lines;
};

// A prep recipe (FR-R3): one batch makes yieldQuantity thousandths of the base unit.
struct PrepRecipe
{
    qint64 id = 0;
    QString name;
    BaseUnit baseUnit = BaseUnit::Millilitre;
    QString displayUnit = QStringLiteral("L");
    qint64 yieldQuantity = 0;
    QString notes;
    bool active = true;
    QList<RecipeLine> lines;

    Unit unit() const;
};

// What some recipe lines cost (FR-R4), in home minor units.
struct Costing
{
    qint64 cost = 0;
    bool complete = true;    // every ingredient had a cost
    QStringList missing;     // the ingredients with "no cost"
};

struct DishCosting
{
    Costing costing;     // per portion
    bool hasRecipe = false;
    qint64 foodCost = 0; // basis points of the price, if it has a price
    qint64 margin = 0;   // price - cost
    bool aboveTarget = false;
};

// The menu, recipes and costing (section 7).
class MenuService
{
    Q_DECLARE_TR_FUNCTIONS(MenuService)

public:
    MenuService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies, IngredientService &ingredients,
                SupplierService &suppliers, const Clock &clock);

    // --- Menu categories ---

    // In menu order.
    QList<MenuCategory> categories(bool includeInactive = false) const;
    qint64 addCategory(const QString &name);
    void renameCategory(qint64 id, const QString &name);
    void setCategoryActive(qint64 id, bool active);
    void moveCategory(qint64 id, int delta);
    bool isCategoryUsed(qint64 id) const;
    void removeCategory(qint64 id);

    // --- Dishes (FR-R1, FR-R2) ---

    // By category order, then name.
    QList<Dish> dishes(bool includeInactive = false, qint64 categoryId = 0) const;
    Dish dish(qint64 id) const;
    qint64 createDish(const Dish &dish);
    // Replaces the dish's details and recipe. Past sales keep what they used (section 13, Snapshots).
    void updateDish(const Dish &dish);
    void setDishActive(qint64 id, bool active);
    bool isDishUsed(qint64 id) const; // it has sales
    void removeDish(qint64 id);

    // --- Prep recipes (FR-R3) ---

    QList<PrepRecipe> preps(bool includeInactive = false) const;
    PrepRecipe prep(qint64 id) const;
    qint64 createPrep(const PrepRecipe &prep);
    void updatePrep(const PrepRecipe &prep);
    void setPrepActive(qint64 id, bool active);
    // How many dishes and prep recipes use it.
    int prepUseCount(qint64 id) const;
    void removePrep(qint64 id);

    // --- Costing (FR-R4) ---

    // The cost of an ingredient as value per quantity (thousandths of its base unit): the average cost, or with
    // no stock history the latest catalogue price. Returns false if it has neither: "no cost".
    bool unitCost(qint64 ingredientId, qint64 *value, qint64 *quantity) const;
    // The cost of recipe lines, times multiplierNumerator / multiplierDenominator.
    Costing cost(const QList<RecipeLine> &lines, qint64 multiplierNumerator = 1, qint64 multiplierDenominator = 1) const;
    DishCosting costDish(const Dish &dish) const;
    // Per batch.
    Costing costPrep(const PrepRecipe &prep) const;

    // --- Stock used (FR-R3, FR-S2) ---

    // The raw ingredients `portions` of a dish use, prep recipes broken down: ingredient id to quantity.
    QMap<qint64, qint64> ingredientsUsed(const Dish &dish, qint64 portions) const;

    // Fills in the component's name and unit from its id and kind.
    void describe(RecipeLine *line) const;

private:
    QList<RecipeLine> readLines(const char *ownerColumn, qint64 ownerId) const;
    void writeLines(const char *ownerColumn, qint64 ownerId, const QList<RecipeLine> &lines);
    void checkLines(QList<RecipeLine> *lines, qint64 ownPrepId) const;
    bool prepReaches(qint64 fromPrepId, qint64 targetPrepId, int depth) const;
    void expand(const QList<RecipeLine> &lines, qint64 numerator, qint64 denominator, QMap<qint64, qint64> *out,
                int depth) const;
    Costing costAt(const QList<RecipeLine> &lines, qint64 numerator, qint64 denominator, int depth) const;
    QString checkName(const char *table, const QString &name, qint64 exceptId, int maxLength) const;
    Dish readDish(qint64 id) const;

    Database &m_db;
    AuditLog &m_audit;
    Settings &m_settings;
    CurrencyService &m_currencies;
    IngredientService &m_ingredients;
    SupplierService &m_suppliers;
    const Clock &m_clock;
};

} // namespace rm

#endif
