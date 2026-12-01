#include "sales.h"
#include "texts.h"

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "ingredients.h"
#include "menu.h"
#include "stock.h"

#include <QMap>
#include <QSet>

namespace rm {

qint64 SalesDay::dishRevenue() const
{
    qint64 sum = 0;
    for (const SalesLine &line : lines)
        sum = checkedAdd(sum, line.revenue);
    return sum;
}

qint64 SalesDay::total() const
{
    return checkedAdd(dishRevenue(), otherRevenue);
}

qint64 SalesDay::portions() const
{
    qint64 sum = 0;
    for (const SalesLine &line : lines)
        sum += line.quantity;
    return sum;
}

qint64 SalesDay::cost() const
{
    qint64 sum = 0;
    for (const SalesLine &line : lines)
        sum = checkedAdd(sum, line.cost);
    return sum;
}

SalesService::SalesService(Database &db, AuditLog &audit, CurrencyService &currencies, MenuService &menu,
                           IngredientService &ingredients, StockService &stock, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_currencies(currencies)
    , m_menu(menu)
    , m_ingredients(ingredients)
    , m_stock(stock)
    , m_clock(clock)
{
}

QList<SalesLine> SalesService::readLines(const QDate &date) const
{
    Query q(m_db, QStringLiteral("SELECT id, dish_id, dish_name, category_name, quantity, unit_price, revenue, cost, "
                                 "has_recipe, cost_complete FROM sales_lines WHERE business_date = :date ORDER BY id"));
    q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    QList<SalesLine> lines;
    while (q.next()) {
        SalesLine line;
        line.id = q.int64(0);
        line.dishId = q.int64(1);
        line.dishName = q.text(2);
        line.categoryName = q.text(3);
        line.quantity = q.int64(4);
        line.unitPrice = q.int64(5);
        line.revenue = q.int64(6);
        line.cost = q.int64(7);
        line.hasRecipe = q.int64(8) != 0;
        line.costComplete = q.int64(9) != 0;
        lines << line;
    }
    return lines;
}

SalesDay SalesService::day(const QDate &date) const
{
    SalesDay day;
    day.date = date;
    Query q(m_db, QStringLiteral("SELECT other_revenue, other_note FROM sales_days WHERE business_date = :date"));
    q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    if (!q.next())
        return day;
    day.saved = true;
    day.otherRevenue = q.int64(0);
    day.otherNote = q.text(1);
    for (const SalesLine &line : readLines(date)) {
        if (line.quantity > 0)
            day.lines << line;
    }
    return day;
}

SalesDay SalesService::sheet(const QDate &date) const
{
    SalesDay saved = day(date);
    SalesDay sheet;
    sheet.date = date;
    sheet.saved = saved.saved;
    sheet.otherRevenue = saved.otherRevenue;
    sheet.otherNote = saved.otherNote;
    QMap<qint64, SalesLine> byDish;
    for (const SalesLine &line : saved.lines)
        byDish.insert(line.dishId, line);
    QSet<qint64> shown;
    for (const Dish &dish : m_menu.dishes(false)) {
        SalesLine line;
        if (byDish.contains(dish.id)) {
            line = byDish.value(dish.id);
        } else {
            line.dishId = dish.id;
            line.dishName = dish.name;
            line.unitPrice = dish.price;
            line.hasRecipe = !dish.lines.isEmpty();
        }
        line.categoryName = dish.categoryName;
        sheet.lines << line;
        shown.insert(dish.id);
    }
    for (const SalesLine &line : saved.lines) {
        if (!shown.contains(line.dishId))
            sheet.lines << line;
    }
    return sheet;
}

void SalesService::writeConsumption(qint64 lineId, const QDate &date, qint64 dishId, qint64 portions)
{
    const Dish dish = m_menu.dish(dishId);
    const QMap<qint64, qint64> used = m_menu.ingredientsUsed(dish, portions);
    for (auto it = used.constBegin(); it != used.constEnd(); ++it) {
        if (it.value() <= 0)
            continue;
        const Ingredient ingredient = m_ingredients.get(it.key());
        NewMovement m;
        m.ingredientId = ingredient.id;
        m.date = date;
        m.kind = MovementKind::Sale;
        m.quantity = -it.value();
        // FR-I7: sales may take stock below zero; that is flagged, never blocked.
        m.value = -StockService::valueOut(ingredient, it.value());
        m.note = T("sales.x").arg(portions).arg(dish.name);
        m.salesLineId = lineId;
        m_stock.insertMovement(m);
    }
}

void SalesService::reverseConsumption(qint64 lineId)
{
    Query q(m_db, QStringLiteral("SELECT m.id, m.ingredient_id, m.business_date, m.quantity, m.value FROM stock_movements m "
                                 "WHERE m.sales_line_id = :line AND m.reverses_id IS NULL AND NOT EXISTS "
                                 "(SELECT 1 FROM stock_movements x WHERE x.reverses_id = m.id)"));
    q.bind(QStringLiteral(":line"), lineId);
    q.exec();
    QList<NewMovement> reversals;
    while (q.next()) {
        NewMovement m;
        m.reversesId = q.int64(0);
        m.ingredientId = q.int64(1);
        m.date = fromDateText(q.text(2));
        m.kind = MovementKind::Sale;
        m.quantity = -q.int64(3);
        m.value = -q.int64(4);
        m.note = T("sales.sales_changed");
        m.salesLineId = lineId;
        reversals << m;
    }
    for (const NewMovement &m : reversals)
        m_stock.insertMovement(m);
}

void SalesService::save(const SalesDayInput &input)
{
    m_stock.checkDateOpen(input.date);
    if (input.otherRevenue < 0)
        throw Error(T("sales.other_revenue_can_t_be"));
    QSet<qint64> seen;
    for (const SalesLineInput &line : input.lines) {
        if (line.quantity < 0)
            throw Error(T("sales.quantity_sold_can_t_be"));
        if (line.unitPrice < 0)
            throw Error(T("sales.price_can_t_be_below"));
        if (seen.contains(line.dishId))
            throw Error(T("sales.dish_is_on_sheet_twice"));
        seen.insert(line.dishId);
    }

    QMap<qint64, SalesLine> existing;
    for (const SalesLine &line : readLines(input.date))
        existing.insert(line.dishId, line);
    const bool isNew = !hasSales(input.date);
    const QString now = toIsoUtc(m_clock.nowUtc());

    Transaction transaction(m_db);
    if (isNew) {
        Query q(m_db, QStringLiteral("INSERT INTO sales_days (business_date, other_revenue, other_note, created_at, "
                                     "updated_at) VALUES (:date, :other, :note, :created, :updated)"));
        q.bind(QStringLiteral(":date"), toDateText(input.date));
        q.bind(QStringLiteral(":other"), input.otherRevenue);
        q.bind(QStringLiteral(":note"), input.otherNote.trimmed().left(500));
        q.bind(QStringLiteral(":created"), now);
        q.bind(QStringLiteral(":updated"), now);
        q.exec();
    } else {
        Query q(m_db, QStringLiteral("UPDATE sales_days SET other_revenue = :other, other_note = :note, updated_at = :now "
                                     "WHERE business_date = :date"));
        q.bind(QStringLiteral(":other"), input.otherRevenue);
        q.bind(QStringLiteral(":note"), input.otherNote.trimmed().left(500));
        q.bind(QStringLiteral(":now"), now);
        q.bind(QStringLiteral(":date"), toDateText(input.date));
        q.exec();
    }

    // Lines left off the input count as zero.
    QList<SalesLineInput> lines = input.lines;
    for (const SalesLine &old : existing) {
        if (!seen.contains(old.dishId)) {
            SalesLineInput zero;
            zero.dishId = old.dishId;
            zero.unitPrice = old.unitPrice;
            lines << zero;
        }
    }

    qint64 portions = 0, revenue = 0;
    for (const SalesLineInput &in : lines) {
        const bool had = existing.contains(in.dishId);
        if (!had && in.quantity == 0)
            continue;
        const Dish dish = m_menu.dish(in.dishId);
        const SalesLine old = existing.value(in.dishId);
        const qint64 lineRevenue = checkedMul(in.quantity, in.unitPrice);
        portions += in.quantity;
        revenue = checkedAdd(revenue, lineRevenue);
        if (had && old.quantity == in.quantity) {
            if (old.unitPrice != in.unitPrice) {
                Query q(m_db, QStringLiteral("UPDATE sales_lines SET unit_price = :price, revenue = :revenue WHERE id = :id"));
                q.bind(QStringLiteral(":price"), in.unitPrice);
                q.bind(QStringLiteral(":revenue"), lineRevenue);
                q.bind(QStringLiteral(":id"), old.id);
                q.exec();
            }
            continue;
        }
        if (!had && !dish.active)
            throw Error(T("sales.has_been_deactivated").arg(dish.name));

        const DishCosting costing = m_menu.costDish(dish);
        const qint64 lineCost = checkedMul(costing.costing.cost, in.quantity);
        qint64 lineId = old.id;
        if (!had) {
            Query q(m_db, QStringLiteral("INSERT INTO sales_lines (business_date, dish_id, dish_name, category_name, "
                                         "quantity, unit_price, revenue, cost, has_recipe, cost_complete) VALUES (:date, "
                                         ":dish, :name, :category, :quantity, :price, :revenue, :cost, :recipe, :complete)"));
            q.bind(QStringLiteral(":date"), toDateText(input.date));
            q.bind(QStringLiteral(":dish"), dish.id);
            q.bind(QStringLiteral(":name"), dish.name);
            q.bind(QStringLiteral(":category"), dish.categoryName);
            q.bind(QStringLiteral(":quantity"), in.quantity);
            q.bind(QStringLiteral(":price"), in.unitPrice);
            q.bind(QStringLiteral(":revenue"), lineRevenue);
            q.bind(QStringLiteral(":cost"), lineCost);
            q.bind(QStringLiteral(":recipe"), costing.hasRecipe ? 1 : 0);
            q.bind(QStringLiteral(":complete"), costing.costing.complete ? 1 : 0);
            q.exec();
            lineId = q.lastInsertId();
        } else {
            // FR-S3: the old movements are undone exactly, and the new quantity uses the current recipe.
            reverseConsumption(lineId);
            Query q(m_db, QStringLiteral("UPDATE sales_lines SET dish_name = :name, category_name = :category, "
                                         "quantity = :quantity, unit_price = :price, revenue = :revenue, cost = :cost, "
                                         "has_recipe = :recipe, cost_complete = :complete WHERE id = :id"));
            q.bind(QStringLiteral(":name"), dish.name);
            q.bind(QStringLiteral(":category"), dish.categoryName);
            q.bind(QStringLiteral(":quantity"), in.quantity);
            q.bind(QStringLiteral(":price"), in.unitPrice);
            q.bind(QStringLiteral(":revenue"), lineRevenue);
            q.bind(QStringLiteral(":cost"), lineCost);
            q.bind(QStringLiteral(":recipe"), costing.hasRecipe ? 1 : 0);
            q.bind(QStringLiteral(":complete"), costing.costing.complete ? 1 : 0);
            q.bind(QStringLiteral(":id"), lineId);
            q.exec();
        }
        if (in.quantity > 0)
            writeConsumption(lineId, input.date, dish.id, in.quantity);
    }

    const Currency home = m_currencies.home();
    m_audit.record(audit::SalesSaved,
                   QStringLiteral("Sales for %1 %2: %3 portions, %4, other revenue %5.")
                       .arg(toDateText(input.date), isNew ? QStringLiteral("entered") : QStringLiteral("changed"))
                       .arg(portions)
                       .arg(formatMoney(revenue, home, MoneyLabel::Code),
                            formatMoney(input.otherRevenue, home, MoneyLabel::Code)),
                   QStringLiteral("sales_day"));
    transaction.commit();
}

bool SalesService::hasSales(const QDate &date) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM sales_days WHERE business_date = :date)"));
    q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    return q.next() && q.int64(0) != 0;
}

QList<QDate> SalesService::daysWithSales(const QDate &from, const QDate &to) const
{
    Query q(m_db, QStringLiteral("SELECT business_date FROM sales_days WHERE business_date >= :from AND "
                                 "business_date <= :to ORDER BY business_date"));
    q.bind(QStringLiteral(":from"), toDateText(from));
    q.bind(QStringLiteral(":to"), toDateText(to));
    q.exec();
    QList<QDate> days;
    while (q.next())
        days << fromDateText(q.text(0));
    return days;
}

QList<QDate> SalesService::daysWithoutSales(const QDate &from, const QDate &to) const
{
    const QList<QDate> saved = daysWithSales(from, to);
    const QSet<QDate> savedSet = QSet<QDate>::fromList(saved);
    QList<QDate> missing;
    for (QDate d = from; d <= to; d = d.addDays(1)) {
        if (!savedSet.contains(d))
            missing << d;
    }
    return missing;
}

QDate SalesService::firstSalesDate() const
{
    Query q(m_db, QStringLiteral("SELECT MIN(business_date) FROM sales_days"));
    q.exec();
    if (!q.next() || q.isNull(0))
        return QDate();
    return fromDateText(q.text(0));
}

} // namespace rm
