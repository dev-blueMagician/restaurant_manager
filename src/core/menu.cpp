#include "menu.h"
#include "texts.h"

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "ingredients.h"
#include "settings.h"
#include "suppliers.h"

#include <algorithm>

namespace rm {

namespace {

const int kMaxDepth = 30;

QVariant idOrNull(qint64 id)
{
    return id == 0 ? nullInteger() : QVariant(id);
}

} // namespace

qint64 RecipeLine::used() const
{
    return mulDiv(quantity, 10000, yield);
}

Unit PrepRecipe::unit() const
{
    Unit found;
    if (findUnit(baseUnit, displayUnit, &found))
        return found;
    return rm::baseUnit(baseUnit);
}

MenuService::MenuService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies,
                         IngredientService &ingredients, SupplierService &suppliers, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_settings(settings)
    , m_currencies(currencies)
    , m_ingredients(ingredients)
    , m_suppliers(suppliers)
    , m_clock(clock)
{
}

QString MenuService::checkName(const char *table, const QString &name, qint64 exceptId, int maxLength) const
{
    const QString clean = name.simplified();
    if (clean.isEmpty())
        throw Error(T("menu.enter_name"));
    if (clean.size() > maxLength)
        throw Error(T("menu.name_can_have_at_most").arg(maxLength));
    Query q(m_db, QStringLiteral("SELECT id, name FROM %1").arg(QLatin1String(table)));
    q.exec();
    while (q.next()) {
        if (q.int64(0) != exceptId && q.text(1).compare(clean, Qt::CaseInsensitive) == 0)
            throw Error(T("menu.is_already_used").arg(q.text(1)));
    }
    return clean;
}

// --- Menu categories ---

QList<MenuCategory> MenuService::categories(bool includeInactive) const
{
    Query q(m_db, QStringLiteral("SELECT id, name, sort_order, active FROM menu_categories ORDER BY sort_order, name"));
    q.exec();
    QList<MenuCategory> result;
    while (q.next()) {
        MenuCategory c;
        c.id = q.int64(0);
        c.name = q.text(1);
        c.sortOrder = int(q.int64(2));
        c.active = q.int64(3) != 0;
        if (c.active || includeInactive)
            result << c;
    }
    return result;
}

qint64 MenuService::addCategory(const QString &name)
{
    const QString clean = checkName("menu_categories", name, 0, 60);
    const int order = scalar(m_db, QStringLiteral("SELECT coalesce(max(sort_order), 0) + 1 FROM menu_categories")).toInt();
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO menu_categories (name, sort_order, created_at) VALUES (:name, :order, :now)"));
    q.bind(QStringLiteral(":name"), clean);
    q.bind(QStringLiteral(":order"), order);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.exec();
    const qint64 id = q.lastInsertId();
    m_audit.record(audit::MenuChanged, QStringLiteral("Menu category %1 added.").arg(clean), QStringLiteral("menu_category"),
                   id);
    transaction.commit();
    return id;
}

void MenuService::renameCategory(qint64 id, const QString &name)
{
    const QString clean = checkName("menu_categories", name, id, 60);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE menu_categories SET name = :name WHERE id = :id"));
    q.bind(QStringLiteral(":name"), clean);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (q.rowsAffected() == 0)
        throw Error(T("menu.that_menu_category_no_longer"));
    m_audit.record(audit::MenuChanged, QStringLiteral("Menu category renamed to %1.").arg(clean),
                   QStringLiteral("menu_category"), id);
    transaction.commit();
}

void MenuService::setCategoryActive(qint64 id, bool active)
{
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE menu_categories SET active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":active"), active ? 1 : 0);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::MenuChanged,
                   QStringLiteral("Menu category %1 %2.").arg(id).arg(active ? QStringLiteral("activated")
                                                                             : QStringLiteral("deactivated")),
                   QStringLiteral("menu_category"), id);
    transaction.commit();
}

void MenuService::moveCategory(qint64 id, int delta)
{
    QList<MenuCategory> all = categories(true);
    int index = -1;
    for (int i = 0; i < all.size(); ++i) {
        if (all.at(i).id == id)
            index = i;
    }
    const int target = index + (delta < 0 ? -1 : 1);
    if (index < 0 || target < 0 || target >= all.size())
        return;
    all.swap(index, target);
    Transaction transaction(m_db);
    for (int i = 0; i < all.size(); ++i) {
        Query q(m_db, QStringLiteral("UPDATE menu_categories SET sort_order = :order WHERE id = :id"));
        q.bind(QStringLiteral(":order"), i + 1);
        q.bind(QStringLiteral(":id"), all.at(i).id);
        q.exec();
    }
    transaction.commit();
}

bool MenuService::isCategoryUsed(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM dishes WHERE category_id = :id)"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    return q.next() && q.int64(0) != 0;
}

void MenuService::removeCategory(qint64 id)
{
    if (isCategoryUsed(id))
        throw Error(T("menu.this_category_has_dishes_so"));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("DELETE FROM menu_categories WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::MenuChanged, QStringLiteral("Menu category %1 deleted.").arg(id), QStringLiteral("menu_category"),
                   id);
    transaction.commit();
}

// --- Recipe lines ---

void MenuService::describe(RecipeLine *line) const
{
    if (line->kind == ComponentKind::Ingredient) {
        try {
            const Ingredient i = m_ingredients.get(line->componentId);
            line->componentName = i.name;
            line->unit = i.unit();
        } catch (const Error &) {
            line->componentName = T("menu.missing_ingredient");
        }
        return;
    }
    Query q(m_db, QStringLiteral("SELECT name, base_unit, display_unit FROM prep_recipes WHERE id = :id"));
    q.bind(QStringLiteral(":id"), line->componentId);
    q.exec();
    if (!q.next()) {
        line->componentName = T("menu.missing_prep_recipe");
        return;
    }
    line->componentName = q.text(0);
    const BaseUnit base = BaseUnit(q.int64(1));
    if (!findUnit(base, q.text(2), &line->unit))
        line->unit = baseUnit(base);
}

QList<RecipeLine> MenuService::readLines(const char *ownerColumn, qint64 ownerId) const
{
    Query q(m_db, QStringLiteral("SELECT id, coalesce(ingredient_id, 0), coalesce(uses_prep_id, 0), quantity, yield "
                                 "FROM recipe_lines WHERE %1 = :id ORDER BY sort_order, id")
                      .arg(QLatin1String(ownerColumn)));
    q.bind(QStringLiteral(":id"), ownerId);
    q.exec();
    QList<RecipeLine> lines;
    while (q.next()) {
        RecipeLine line;
        line.id = q.int64(0);
        line.kind = q.int64(1) != 0 ? ComponentKind::Ingredient : ComponentKind::Prep;
        line.componentId = q.int64(1) != 0 ? q.int64(1) : q.int64(2);
        line.quantity = q.int64(3);
        line.yield = int(q.int64(4));
        lines << line;
    }
    for (RecipeLine &line : lines)
        describe(&line);
    return lines;
}

void MenuService::writeLines(const char *ownerColumn, qint64 ownerId, const QList<RecipeLine> &lines)
{
    Query clear(m_db, QStringLiteral("DELETE FROM recipe_lines WHERE %1 = :id").arg(QLatin1String(ownerColumn)));
    clear.bind(QStringLiteral(":id"), ownerId);
    clear.exec();
    for (int i = 0; i < lines.size(); ++i) {
        const RecipeLine &line = lines.at(i);
        Query q(m_db, QStringLiteral("INSERT INTO recipe_lines (%1, ingredient_id, uses_prep_id, quantity, yield, "
                                     "sort_order) VALUES (:owner, :ingredient, :prep, :quantity, :yield, :order)")
                          .arg(QLatin1String(ownerColumn)));
        q.bind(QStringLiteral(":owner"), ownerId);
        q.bind(QStringLiteral(":ingredient"), line.kind == ComponentKind::Ingredient ? QVariant(line.componentId)
                                                                                     : nullInteger());
        q.bind(QStringLiteral(":prep"), line.kind == ComponentKind::Prep ? QVariant(line.componentId) : nullInteger());
        q.bind(QStringLiteral(":quantity"), line.quantity);
        q.bind(QStringLiteral(":yield"), line.yield);
        q.bind(QStringLiteral(":order"), i);
        q.exec();
    }
}

bool MenuService::prepReaches(qint64 fromPrepId, qint64 targetPrepId, int depth) const
{
    if (fromPrepId == targetPrepId || depth > kMaxDepth)
        return true;
    Query q(m_db, QStringLiteral("SELECT uses_prep_id FROM recipe_lines WHERE prep_id = :id AND uses_prep_id IS NOT NULL"));
    q.bind(QStringLiteral(":id"), fromPrepId);
    q.exec();
    QList<qint64> next;
    while (q.next())
        next << q.int64(0);
    for (qint64 id : next) {
        if (prepReaches(id, targetPrepId, depth + 1))
            return true;
    }
    return false;
}

void MenuService::checkLines(QList<RecipeLine> *lines, qint64 ownPrepId) const
{
    QList<QPair<int, qint64>> seen;
    for (RecipeLine &line : *lines) {
        describe(&line);
        if (line.componentId == 0 || line.componentName.startsWith(QLatin1Char('(')))
            throw Error(T("menu.recipe_line_names_ingredient_or"));
        if (line.quantity <= 0)
            throw Error(T("menu.enter_quantity_of").arg(line.componentName));
        if (line.yield < 1 || line.yield > 10000)
            throw Error(T("menu.yield_of_must_be_above").arg(line.componentName));
        const QPair<int, qint64> key(int(line.kind), line.componentId);
        if (seen.contains(key))
            throw Error(T("menu.is_on_recipe_twice_put").arg(line.componentName));
        seen << key;
        // FR-R3: a recipe that uses itself, directly or through others, is refused.
        if (line.kind == ComponentKind::Prep && ownPrepId != 0 && prepReaches(line.componentId, ownPrepId, 0))
            throw Error(T("menu.uses_this_prep_recipe_so").arg(line.componentName));
    }
}

// --- Dishes ---

Dish MenuService::readDish(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT d.id, d.name, coalesce(d.category_id, 0), coalesce(c.name, ''), d.price, "
                                 "d.notes, d.active, d.price_b, d.price_c FROM dishes d "
                                 "LEFT JOIN menu_categories c ON c.id = d.category_id WHERE d.id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(T("menu.that_dish_no_longer_exists"));
    Dish d;
    d.id = q.int64(0);
    d.name = q.text(1);
    d.categoryId = q.int64(2);
    d.categoryName = q.text(3);
    d.price = q.int64(4);
    d.notes = q.text(5);
    d.active = q.int64(6) != 0;
    d.priceB = q.int64(7);
    d.priceC = q.int64(8);
    d.lines = readLines("dish_id", d.id);
    return d;
}

Dish MenuService::dish(qint64 id) const
{
    return readDish(id);
}

QList<Dish> MenuService::dishes(bool includeInactive, qint64 categoryId) const
{
    QString sql = QStringLiteral("SELECT d.id FROM dishes d LEFT JOIN menu_categories c ON c.id = d.category_id "
                                 "WHERE 1 = 1");
    if (!includeInactive)
        sql += QStringLiteral(" AND d.active = 1");
    if (categoryId != 0)
        sql += QStringLiteral(" AND d.category_id = :category");
    sql += QStringLiteral(" ORDER BY coalesce(c.sort_order, 1000000), d.name COLLATE NOCASE");
    Query q(m_db, sql);
    if (categoryId != 0)
        q.bind(QStringLiteral(":category"), categoryId);
    q.exec();
    QList<qint64> ids;
    while (q.next())
        ids << q.int64(0);
    QList<Dish> result;
    for (qint64 id : ids)
        result << readDish(id);
    return result;
}

qint64 MenuService::createDish(const Dish &dish)
{
    Dish d = dish;
    d.name = checkName("dishes", d.name, 0, 100);
    if (d.price < 0 || d.priceB < 0 || d.priceC < 0)
        throw Error(T("menu.price_can_t_be_below"));
    if (d.categoryId != 0) {
        bool ok = false;
        for (const MenuCategory &c : categories())
            ok = ok || c.id == d.categoryId;
        if (!ok)
            throw Error(T("menu.choose_active_menu_category"));
    }
    checkLines(&d.lines, 0);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO dishes (name, category_id, price, price_b, price_c, notes, active, created_at) "
                                 "VALUES (:name, :category, :price, :price_b, :price_c, :notes, :active, :now)"));
    q.bind(QStringLiteral(":price_b"), d.priceB);
    q.bind(QStringLiteral(":price_c"), d.priceC);
    q.bind(QStringLiteral(":name"), d.name);
    q.bind(QStringLiteral(":category"), idOrNull(d.categoryId));
    q.bind(QStringLiteral(":price"), d.price);
    q.bind(QStringLiteral(":notes"), d.notes.trimmed().left(2000));
    q.bind(QStringLiteral(":active"), d.active ? 1 : 0);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.exec();
    const qint64 id = q.lastInsertId();
    writeLines("dish_id", id, d.lines);
    m_audit.record(audit::MenuChanged,
                   QStringLiteral("Dish %1 added at %2 with %3 recipe lines.")
                       .arg(d.name, formatMoney(d.price, m_currencies.home(), MoneyLabel::Code))
                       .arg(d.lines.size()),
                   QStringLiteral("dish"), id);
    transaction.commit();
    return id;
}

void MenuService::updateDish(const Dish &dish)
{
    const Dish old = readDish(dish.id);
    Dish d = dish;
    d.name = checkName("dishes", d.name, d.id, 100);
    if (d.price < 0 || d.priceB < 0 || d.priceC < 0)
        throw Error(T("menu.price_can_t_be_below"));
    if (d.categoryId != 0 && d.categoryId != old.categoryId) {
        bool ok = false;
        for (const MenuCategory &c : categories())
            ok = ok || c.id == d.categoryId;
        if (!ok)
            throw Error(T("menu.choose_active_menu_category"));
    }
    checkLines(&d.lines, 0);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE dishes SET name = :name, category_id = :category, price = :price, "
                                 "price_b = :price_b, price_c = :price_c, notes = :notes, active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":price_b"), d.priceB);
    q.bind(QStringLiteral(":price_c"), d.priceC);
    q.bind(QStringLiteral(":name"), d.name);
    q.bind(QStringLiteral(":category"), idOrNull(d.categoryId));
    q.bind(QStringLiteral(":price"), d.price);
    q.bind(QStringLiteral(":notes"), d.notes.trimmed().left(2000));
    q.bind(QStringLiteral(":active"), d.active ? 1 : 0);
    q.bind(QStringLiteral(":id"), d.id);
    q.exec();
    writeLines("dish_id", d.id, d.lines);
    const Currency home = m_currencies.home();
    if (old.price != d.price)
        m_audit.record(audit::MenuChanged,
                       QStringLiteral("Price of %1 changed from %2 to %3.")
                           .arg(d.name, formatMoney(old.price, home, MoneyLabel::Code),
                                formatMoney(d.price, home, MoneyLabel::Code)),
                       QStringLiteral("dish"), d.id);
    const Currency foreign[2] = { m_currencies.second(), m_currencies.third() };
    const qint64 oldPrices[2] = { old.priceB, old.priceC };
    const qint64 newPrices[2] = { d.priceB, d.priceC };
    for (int i = 0; i < 2; ++i) {
        if (oldPrices[i] != newPrices[i] && foreign[i].isValid())
            m_audit.record(audit::MenuChanged,
                           QStringLiteral("Price of %1 in %2 changed from %3 to %4.")
                               .arg(d.name, foreign[i].code, formatMoney(oldPrices[i], foreign[i], MoneyLabel::Code),
                                    formatMoney(newPrices[i], foreign[i], MoneyLabel::Code)),
                           QStringLiteral("dish"), d.id);
    }
    bool recipeChanged = old.lines.size() != d.lines.size();
    for (int i = 0; !recipeChanged && i < d.lines.size(); ++i) {
        const RecipeLine &a = old.lines.at(i), &b = d.lines.at(i);
        recipeChanged = a.kind != b.kind || a.componentId != b.componentId || a.quantity != b.quantity || a.yield != b.yield;
    }
    if (recipeChanged)
        m_audit.record(audit::RecipeChanged, QStringLiteral("Recipe of %1 changed: %2 lines.").arg(d.name).arg(d.lines.size()),
                       QStringLiteral("dish"), d.id);
    if (!recipeChanged && old.price == d.price && old.priceB == d.priceB && old.priceC == d.priceC)
        m_audit.record(audit::MenuChanged, QStringLiteral("Dish %1 changed.").arg(d.name), QStringLiteral("dish"), d.id);
    transaction.commit();
}

void MenuService::setDishActive(qint64 id, bool active)
{
    Dish d = readDish(id);
    if (d.active == active)
        return;
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE dishes SET active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":active"), active ? 1 : 0);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::MenuChanged,
                   QStringLiteral("Dish %1 %2.").arg(d.name, active ? QStringLiteral("activated") : QStringLiteral("deactivated")),
                   QStringLiteral("dish"), id);
    transaction.commit();
}

bool MenuService::isDishUsed(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM sales_lines WHERE dish_id = :id)"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    return q.next() && q.int64(0) != 0;
}

void MenuService::removeDish(qint64 id)
{
    const Dish d = readDish(id);
    if (isDishUsed(id))
        throw Error(T("menu.has_been_sold_so_it").arg(d.name));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("DELETE FROM dishes WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::MenuChanged, QStringLiteral("Dish %1 deleted.").arg(d.name), QStringLiteral("dish"), id);
    transaction.commit();
}

// --- Prep recipes ---

PrepRecipe MenuService::prep(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT id, name, base_unit, display_unit, yield_quantity, notes, active "
                                 "FROM prep_recipes WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(T("menu.that_prep_recipe_no_longer"));
    PrepRecipe p;
    p.id = q.int64(0);
    p.name = q.text(1);
    p.baseUnit = BaseUnit(q.int64(2));
    p.displayUnit = q.text(3);
    p.yieldQuantity = q.int64(4);
    p.notes = q.text(5);
    p.active = q.int64(6) != 0;
    p.lines = readLines("prep_id", p.id);
    return p;
}

QList<PrepRecipe> MenuService::preps(bool includeInactive) const
{
    Query q(m_db, QStringLiteral("SELECT id FROM prep_recipes ORDER BY name COLLATE NOCASE"));
    q.exec();
    QList<qint64> ids;
    while (q.next())
        ids << q.int64(0);
    QList<PrepRecipe> result;
    for (qint64 id : ids) {
        const PrepRecipe p = prep(id);
        if (p.active || includeInactive)
            result << p;
    }
    return result;
}

qint64 MenuService::createPrep(const PrepRecipe &prep)
{
    PrepRecipe p = prep;
    p.name = checkName("prep_recipes", p.name, 0, 100);
    Unit unit;
    if (!findUnit(p.baseUnit, p.displayUnit, &unit))
        throw Error(T("menu.isn_t_unit_for_this").arg(p.displayUnit));
    p.displayUnit = unit.symbol;
    if (p.yieldQuantity <= 0)
        throw Error(T("menu.enter_how_much_one_batch"));
    checkLines(&p.lines, 0);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO prep_recipes (name, base_unit, display_unit, yield_quantity, notes, active, "
                                 "created_at) VALUES (:name, :base, :display, :yield, :notes, :active, :now)"));
    q.bind(QStringLiteral(":name"), p.name);
    q.bind(QStringLiteral(":base"), int(p.baseUnit));
    q.bind(QStringLiteral(":display"), p.displayUnit);
    q.bind(QStringLiteral(":yield"), p.yieldQuantity);
    q.bind(QStringLiteral(":notes"), p.notes.trimmed().left(2000));
    q.bind(QStringLiteral(":active"), p.active ? 1 : 0);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.exec();
    const qint64 id = q.lastInsertId();
    writeLines("prep_id", id, p.lines);
    m_audit.record(audit::RecipeChanged, QStringLiteral("Prep recipe %1 added.").arg(p.name), QStringLiteral("prep_recipe"),
                   id);
    transaction.commit();
    return id;
}

void MenuService::updatePrep(const PrepRecipe &prep)
{
    const PrepRecipe old = this->prep(prep.id);
    PrepRecipe p = prep;
    p.name = checkName("prep_recipes", p.name, p.id, 100);
    Unit unit;
    if (!findUnit(p.baseUnit, p.displayUnit, &unit))
        throw Error(T("menu.isn_t_unit_for_this").arg(p.displayUnit));
    p.displayUnit = unit.symbol;
    if (p.baseUnit != old.baseUnit && prepUseCount(p.id) > 0)
        throw Error(T("menu.is_used_in_other_recipes").arg(old.name));
    if (p.yieldQuantity <= 0)
        throw Error(T("menu.enter_how_much_one_batch"));
    checkLines(&p.lines, p.id);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE prep_recipes SET name = :name, base_unit = :base, display_unit = :display, "
                                 "yield_quantity = :yield, notes = :notes, active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":name"), p.name);
    q.bind(QStringLiteral(":base"), int(p.baseUnit));
    q.bind(QStringLiteral(":display"), p.displayUnit);
    q.bind(QStringLiteral(":yield"), p.yieldQuantity);
    q.bind(QStringLiteral(":notes"), p.notes.trimmed().left(2000));
    q.bind(QStringLiteral(":active"), p.active ? 1 : 0);
    q.bind(QStringLiteral(":id"), p.id);
    q.exec();
    writeLines("prep_id", p.id, p.lines);
    m_audit.record(audit::RecipeChanged, QStringLiteral("Prep recipe %1 changed: %2 lines.").arg(p.name).arg(p.lines.size()),
                   QStringLiteral("prep_recipe"), p.id);
    transaction.commit();
}

void MenuService::setPrepActive(qint64 id, bool active)
{
    const PrepRecipe p = prep(id);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE prep_recipes SET active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":active"), active ? 1 : 0);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::RecipeChanged,
                   QStringLiteral("Prep recipe %1 %2.").arg(p.name, active ? QStringLiteral("activated")
                                                                         : QStringLiteral("deactivated")),
                   QStringLiteral("prep_recipe"), id);
    transaction.commit();
}

int MenuService::prepUseCount(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT count(*) FROM recipe_lines WHERE uses_prep_id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    return q.next() ? int(q.int64(0)) : 0;
}

void MenuService::removePrep(qint64 id)
{
    const PrepRecipe p = prep(id);
    if (prepUseCount(id) > 0)
        throw Error(T("menu.is_used_in_other_recipes_2").arg(p.name));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("DELETE FROM prep_recipes WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::RecipeChanged, QStringLiteral("Prep recipe %1 deleted.").arg(p.name),
                   QStringLiteral("prep_recipe"), id);
    transaction.commit();
}

// --- Costing ---

bool MenuService::unitCost(qint64 ingredientId, qint64 *value, qint64 *quantity) const
{
    const Ingredient i = m_ingredients.get(ingredientId);
    if (i.costQuantity > 0) {
        *value = i.costValue;
        *quantity = i.costQuantity;
        return true;
    }
    // No stock history: the latest catalogue price from any supplier.
    SupplierItem latest;
    for (const SupplierItem &item : m_suppliers.itemsForIngredient(ingredientId, true)) {
        if (!item.hasPrice)
            continue;
        if (latest.id == 0 || item.lastPriceDate > latest.lastPriceDate
            || (item.lastPriceDate == latest.lastPriceDate && item.id > latest.id))
            latest = item;
    }
    if (latest.id == 0)
        return false;
    *value = latest.lastPriceHome;
    *quantity = latest.packSize;
    return true;
}

Costing MenuService::costAt(const QList<RecipeLine> &lines, qint64 numerator, qint64 denominator, int depth) const
{
    Costing result;
    if (depth > kMaxDepth) {
        result.complete = false;
        return result;
    }
    for (const RecipeLine &line : lines) {
        const qint64 used = mulDiv(line.quantity, numerator, checkedMul(denominator, line.yield), 4, 0);
        if (line.kind == ComponentKind::Ingredient) {
            qint64 value = 0, quantity = 0;
            if (unitCost(line.componentId, &value, &quantity)) {
                result.cost = checkedAdd(result.cost, mulDiv(used, value, quantity));
            } else {
                result.complete = false;
                if (!result.missing.contains(line.componentName))
                    result.missing << line.componentName;
            }
        } else {
            const PrepRecipe p = prep(line.componentId);
            const Costing inner = costAt(p.lines, used, p.yieldQuantity, depth + 1);
            result.cost = checkedAdd(result.cost, inner.cost);
            result.complete = result.complete && inner.complete;
            for (const QString &name : inner.missing) {
                if (!result.missing.contains(name))
                    result.missing << name;
            }
        }
    }
    return result;
}

Costing MenuService::cost(const QList<RecipeLine> &lines, qint64 multiplierNumerator, qint64 multiplierDenominator) const
{
    return costAt(lines, multiplierNumerator, multiplierDenominator, 0);
}

DishCosting MenuService::costDish(const Dish &dish) const
{
    DishCosting dc;
    dc.hasRecipe = !dish.lines.isEmpty();
    dc.costing = cost(dish.lines);
    dc.margin = dish.price - dc.costing.cost;
    if (dish.price > 0) {
        dc.foodCost = mulDiv(dc.costing.cost, 10000, dish.price);
        dc.aboveTarget = dc.foodCost > m_settings.targetFoodCostBasisPoints();
    }
    return dc;
}

Costing MenuService::costPrep(const PrepRecipe &prep) const
{
    return cost(prep.lines);
}

// --- Stock used ---

void MenuService::expand(const QList<RecipeLine> &lines, qint64 numerator, qint64 denominator, QMap<qint64, qint64> *out,
                         int depth) const
{
    if (depth > kMaxDepth)
        throw Error(T("menu.recipes_use_each_other_too"));
    for (const RecipeLine &line : lines) {
        const qint64 used = mulDiv(line.quantity, numerator, checkedMul(denominator, line.yield), 4, 0);
        if (used <= 0)
            continue;
        if (line.kind == ComponentKind::Ingredient) {
            (*out)[line.componentId] = checkedAdd(out->value(line.componentId), used);
        } else {
            const PrepRecipe p = prep(line.componentId);
            expand(p.lines, used, p.yieldQuantity, out, depth + 1);
        }
    }
}

QMap<qint64, qint64> MenuService::ingredientsUsed(const Dish &dish, qint64 portions) const
{
    QMap<qint64, qint64> used;
    if (portions > 0)
        expand(dish.lines, portions, 1, &used, 0);
    return used;
}

} // namespace rm
