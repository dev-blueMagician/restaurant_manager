#include "ingredients.h"

#include "audit.h"
#include "clock.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "lists.h"

#include <algorithm>

namespace rm {

namespace {

const char kSelect[] =
    "SELECT i.id, i.name, i.category_id, i.location_id, i.base_unit, i.display_unit, i.reorder_level, "
    "i.reorder_quantity, i.notes, i.active, coalesce(c.name, ''), coalesce(l.name, ''), "
    "s.on_hand, s.value, s.cost_qty, s.cost_value, coalesce(i.supplier_id, 0), coalesce(p.name, '') "
    "FROM ingredients i "
    "JOIN stock_levels s ON s.ingredient_id = i.id "
    "LEFT JOIN lists c ON c.id = i.category_id "
    "LEFT JOIN lists l ON l.id = i.location_id "
    "LEFT JOIN suppliers p ON p.id = i.supplier_id ";

Ingredient readIngredient(const Query &query)
{
    Ingredient i;
    i.id = query.int64(0);
    i.name = query.text(1);
    i.categoryId = query.int64(2);
    i.locationId = query.int64(3);
    i.baseUnit = BaseUnit(query.int64(4));
    i.displayUnit = query.text(5);
    i.reorderLevel = query.int64(6);
    i.reorderQuantity = query.int64(7);
    i.notes = query.text(8);
    i.active = query.int64(9) != 0;
    i.categoryName = query.text(10);
    i.locationName = query.text(11);
    i.onHand = query.int64(12);
    i.stockValue = query.int64(13);
    i.costQuantity = query.int64(14);
    i.costValue = query.int64(15);
    i.supplierId = query.int64(16);
    i.supplierName = query.text(17);
    return i;
}

QVariant idOrNull(qint64 id)
{
    return id == 0 ? nullInteger() : QVariant(id);
}

} // namespace

Unit Ingredient::unit() const
{
    Unit found;
    if (findUnit(baseUnit, displayUnit, &found))
        return found;
    return rm::baseUnit(baseUnit);
}

qint64 Ingredient::averageCostPerUnit() const
{
    if (costQuantity <= 0)
        return 0;
    // costValue per costQuantity thousandths of a base unit, times the thousandths in one display unit.
    return mulDiv(costValue, powerOf10(kQuantityScale + unit().exponent), costQuantity);
}

IngredientService::IngredientService(Database &db, AuditLog &audit, ListService &lists, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_lists(lists)
    , m_clock(clock)
{
}

QList<Ingredient> IngredientService::list(const IngredientFilter &filter) const
{
    Query query(m_db, QString::fromLatin1(kSelect));
    query.exec();
    QList<Ingredient> result;
    const QString search = filter.search.simplified();
    while (query.next()) {
        const Ingredient i = readIngredient(query);
        if (!i.active && !filter.includeInactive)
            continue;
        if (filter.categoryId != 0 && i.categoryId != filter.categoryId)
            continue;
        if (filter.locationId != 0 && i.locationId != filter.locationId)
            continue;
        if (!search.isEmpty() && !i.name.contains(search, Qt::CaseInsensitive))
            continue;
        result << i;
    }
    std::sort(result.begin(), result.end(), [](const Ingredient &a, const Ingredient &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return result;
}

Ingredient IngredientService::get(qint64 id) const
{
    Query query(m_db, QString::fromLatin1(kSelect) + QStringLiteral("WHERE i.id = :id"));
    query.bind(QStringLiteral(":id"), id);
    query.exec();
    if (!query.next())
        throw Error(tr("That ingredient no longer exists."));
    return readIngredient(query);
}

void IngredientService::check(Ingredient *i) const
{
    i->name = i->name.simplified();
    i->notes = i->notes.trimmed();
    if (i->name.isEmpty())
        throw Error(tr("Enter the ingredient's name."));
    if (i->name.size() > 100)
        throw Error(tr("An ingredient's name can have at most 100 characters."));
    if (i->notes.size() > 2000)
        throw Error(tr("The notes can have at most 2000 characters."));

    Query same(m_db, QStringLiteral("SELECT id, name FROM ingredients"));
    same.exec();
    while (same.next()) {
        if (same.int64(0) != i->id && same.text(1).compare(i->name, Qt::CaseInsensitive) == 0)
            throw Error(tr("There is already an ingredient called \"%1\".").arg(same.text(1)));
    }

    Unit unit;
    if (!findUnit(i->baseUnit, i->displayUnit, &unit))
        throw Error(tr("%1 isn't a unit for this ingredient.").arg(i->displayUnit));
    i->displayUnit = unit.symbol;
    if (i->reorderLevel < 0 || i->reorderQuantity < 0)
        throw Error(tr("Reorder amounts can't be below zero."));

    // A category or location that has been deactivated may stay on an ingredient that already had it.
    qint64 oldCategory = 0, oldLocation = 0, oldSupplier = 0;
    if (i->id != 0) {
        const Ingredient old = get(i->id);
        oldCategory = old.categoryId;
        oldLocation = old.locationId;
        oldSupplier = old.supplierId;
    }
    if (i->categoryId != oldCategory)
        m_lists.checkUsable(i->categoryId, ListKind::IngredientCategory);
    if (i->locationId != oldLocation)
        m_lists.checkUsable(i->locationId, ListKind::Location);
    if (i->supplierId != oldSupplier && i->supplierId != 0) {
        Query supplier(m_db, QStringLiteral("SELECT name, active FROM suppliers WHERE id = :id"));
        supplier.bind(QStringLiteral(":id"), i->supplierId);
        supplier.exec();
        if (!supplier.next())
            throw Error(tr("That supplier no longer exists."));
        if (supplier.int64(1) == 0)
            throw Error(tr("%1 has been deactivated.").arg(supplier.text(0)));
    }
}

qint64 IngredientService::create(const Ingredient &ingredient)
{
    Ingredient i = ingredient;
    i.id = 0;
    check(&i);

    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("INSERT INTO ingredients (name, category_id, location_id, supplier_id, base_unit, "
                                     "display_unit, reorder_level, reorder_quantity, notes, active, created_at) VALUES "
                                     "(:name, :category, :location, :supplier, :base, :display, :level, :quantity, :notes, "
                                     ":active, :now)"));
    query.bind(QStringLiteral(":name"), i.name);
    query.bind(QStringLiteral(":category"), idOrNull(i.categoryId));
    query.bind(QStringLiteral(":location"), idOrNull(i.locationId));
    query.bind(QStringLiteral(":supplier"), idOrNull(i.supplierId));
    query.bind(QStringLiteral(":base"), int(i.baseUnit));
    query.bind(QStringLiteral(":display"), i.displayUnit);
    query.bind(QStringLiteral(":level"), i.reorderLevel);
    query.bind(QStringLiteral(":quantity"), i.reorderQuantity);
    query.bind(QStringLiteral(":notes"), i.notes);
    query.bind(QStringLiteral(":active"), i.active ? 1 : 0);
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.exec();
    const qint64 id = query.lastInsertId();
    m_audit.record(audit::IngredientAdded, QStringLiteral("Added %1, in %2.").arg(i.name, i.displayUnit),
                   QStringLiteral("ingredient"), id);
    transaction.commit();
    return id;
}

void IngredientService::update(const Ingredient &ingredient)
{
    const Ingredient old = get(ingredient.id);
    Ingredient i = ingredient;
    check(&i);
    if (i.baseUnit != old.baseUnit && hasHistory(i.id))
        throw Error(tr("%1 has stock history, so its base unit can't be changed. You can still change the unit it is "
                       "shown in.")
                        .arg(old.name));

    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE ingredients SET name = :name, category_id = :category, location_id = :location, "
                                     "supplier_id = :supplier, base_unit = :base, display_unit = :display, "
                                     "reorder_level = :level, reorder_quantity = :quantity, notes = :notes, "
                                     "active = :active WHERE id = :id"));
    query.bind(QStringLiteral(":name"), i.name);
    query.bind(QStringLiteral(":category"), idOrNull(i.categoryId));
    query.bind(QStringLiteral(":location"), idOrNull(i.locationId));
    query.bind(QStringLiteral(":supplier"), idOrNull(i.supplierId));
    query.bind(QStringLiteral(":base"), int(i.baseUnit));
    query.bind(QStringLiteral(":display"), i.displayUnit);
    query.bind(QStringLiteral(":level"), i.reorderLevel);
    query.bind(QStringLiteral(":quantity"), i.reorderQuantity);
    query.bind(QStringLiteral(":notes"), i.notes);
    query.bind(QStringLiteral(":active"), i.active ? 1 : 0);
    query.bind(QStringLiteral(":id"), i.id);
    query.exec();
    m_audit.record(audit::IngredientChanged,
                   old.name == i.name ? QStringLiteral("Changed %1.").arg(i.name)
                                      : QStringLiteral("Changed %1, now called %2.").arg(old.name, i.name),
                   QStringLiteral("ingredient"), i.id);
    transaction.commit();
}

void IngredientService::setActive(qint64 id, bool active)
{
    Ingredient i = get(id);
    if (i.active == active)
        return;
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE ingredients SET active = :active WHERE id = :id"));
    query.bind(QStringLiteral(":active"), active ? 1 : 0);
    query.bind(QStringLiteral(":id"), id);
    query.exec();
    m_audit.record(audit::IngredientChanged,
                   QStringLiteral("%1 %2.").arg(i.name, active ? QStringLiteral("activated") : QStringLiteral("deactivated")),
                   QStringLiteral("ingredient"), id);
    transaction.commit();
}

bool IngredientService::hasHistory(qint64 id) const
{
    Query query(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM stock_movements WHERE ingredient_id = :a) "
                                     "OR EXISTS (SELECT 1 FROM stock_count_lines WHERE ingredient_id = :b) "
                                     "OR EXISTS (SELECT 1 FROM supplier_items WHERE ingredient_id = :c) "
                                     "OR EXISTS (SELECT 1 FROM recipe_lines WHERE ingredient_id = :d)"));
    query.bind(QStringLiteral(":a"), id);
    query.bind(QStringLiteral(":b"), id);
    query.bind(QStringLiteral(":c"), id);
    query.bind(QStringLiteral(":d"), id);
    query.exec();
    return query.next() && query.int64(0) != 0;
}

void IngredientService::remove(qint64 id)
{
    const Ingredient i = get(id);
    if (hasHistory(id))
        throw Error(tr("%1 has been used, so it can only be deactivated.").arg(i.name));
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("DELETE FROM ingredients WHERE id = :id"));
    query.bind(QStringLiteral(":id"), id);
    query.exec();
    m_audit.record(audit::IngredientDeleted, QStringLiteral("Deleted %1.").arg(i.name), QStringLiteral("ingredient"), id);
    transaction.commit();
}

} // namespace rm
