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

qint64 SalesDay::dishRevenueB() const
{
    qint64 sum = 0;
    for (const SalesLine &line : lines)
        sum = checkedAdd(sum, line.revenueB);
    return sum;
}

qint64 SalesDay::dishRevenueC() const
{
    qint64 sum = 0;
    for (const SalesLine &line : lines)
        sum = checkedAdd(sum, line.revenueC);
    return sum;
}

qint64 SalesDay::total() const
{
    return checkedAdd(dishRevenue(), otherRevenue);
}

qint64 SalesDay::totalB() const
{
    return checkedAdd(dishRevenueB(), otherRevenueB);
}

qint64 SalesDay::totalC() const
{
    return checkedAdd(dishRevenueC(), otherRevenueC);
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
                                 "has_recipe, cost_complete, revenue_b, revenue_c FROM sales_lines WHERE business_date = :date "
                                 "ORDER BY id"));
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
        line.revenueB = q.int64(10);
        line.revenueC = q.int64(11);
        lines << line;
    }
    return lines;
}

SalesDay SalesService::day(const QDate &date) const
{
    SalesDay day;
    day.date = date;
    Query q(m_db, QStringLiteral("SELECT other_revenue, other_note, source, other_revenue_b, other_revenue_c FROM sales_days "
                                 "WHERE business_date = :date"));
    q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    if (!q.next())
        return day;
    day.saved = true;
    day.otherRevenue = q.int64(0);
    day.otherNote = q.text(1);
    day.fromBills = q.text(2) == QLatin1String("bills");
    day.otherRevenueB = q.int64(3);
    day.otherRevenueC = q.int64(4);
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
    sheet.fromBills = saved.fromBills;
    sheet.otherRevenue = saved.otherRevenue;
    sheet.otherRevenueB = saved.otherRevenueB;
    sheet.otherRevenueC = saved.otherRevenueC;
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
    QList<LineWrite> lines;
    qint64 portions = 0, revenue = 0;
    for (const SalesLineInput &line : input.lines) {
        if (line.quantity < 0)
            throw Error(T("sales.quantity_sold_can_t_be"));
        if (line.unitPrice < 0)
            throw Error(T("sales.price_can_t_be_below"));
        if (seen.contains(line.dishId))
            throw Error(T("sales.dish_is_on_sheet_twice"));
        seen.insert(line.dishId);
        LineWrite w;
        w.dishId = line.dishId;
        w.quantity = line.quantity;
        w.unitPrice = line.unitPrice;
        w.revenue = checkedMul(line.quantity, line.unitPrice);
        w.revenueB = 0;
        w.revenueC = 0;
        lines << w;
        portions += w.quantity;
        revenue = checkedAdd(revenue, w.revenue);
    }
    const bool isNew = !hasSales(input.date);
    if (!isNew && !isSheetDay(input.date))
        throw Error(T("sales.day_comes_from_bills").arg(toDateText(input.date)));

    Transaction transaction(m_db);
    writeDay(input.date, lines, input.otherRevenue, 0, 0, input.otherNote, false);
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

void SalesService::updateFromBills(const QDate &date)
{
    if (isSheetDay(date))
        throw Error(T("sales.sheet_day_has_no_bills").arg(toDateText(date)));
    Query q(m_db, QStringLiteral("SELECT l.dish_id, SUM(l.quantity), SUM(l.amount_a), SUM(l.amount_b), SUM(l.amount_c) FROM bill_lines l "
                                 "JOIN bills b ON b.id = l.bill_id WHERE b.business_date = :date AND b.cancelled = 0 "
                                 "AND l.dish_id IS NOT NULL GROUP BY l.dish_id ORDER BY l.dish_id"));
    q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    QList<LineWrite> lines;
    while (q.next()) {
        LineWrite w;
        w.dishId = q.int64(0);
        w.quantity = q.int64(1);
        w.revenue = q.int64(2);
        w.revenueB = q.int64(3);
        w.revenueC = q.int64(4);
        // The average price, for showing; the revenue is what the bills charged.
        w.unitPrice = w.quantity > 0 ? (w.revenue + w.quantity / 2) / w.quantity : 0;
        lines << w;
    }
    Query extras(m_db, QStringLiteral("SELECT COALESCE(SUM(l.amount_a), 0), COALESCE(SUM(l.amount_b), 0), COALESCE(SUM(l.amount_c), 0) "
                                      "FROM bill_lines l "
                                      "JOIN bills b ON b.id = l.bill_id WHERE b.business_date = :date AND b.cancelled = 0 "
                                      "AND l.dish_id IS NULL"));
    extras.bind(QStringLiteral(":date"), toDateText(date));
    extras.exec();
    extras.next();
    const qint64 otherA = extras.int64(0);
    const qint64 otherB = extras.int64(1);
    const qint64 otherC = extras.int64(2);
    Transaction transaction(m_db);
    writeDay(date, lines, otherA, otherB, otherC, QString(), true);
    transaction.commit();
}

void SalesService::writeDay(const QDate &date, const QList<LineWrite> &input, qint64 otherRevenue,
                            qint64 otherRevenueB, qint64 otherRevenueC, const QString &otherNote, bool fromBills)
{
    m_stock.checkDateOpen(date);
    QMap<qint64, SalesLine> existing;
    for (const SalesLine &line : readLines(date))
        existing.insert(line.dishId, line);
    const QString now = toIsoUtc(m_clock.nowUtc());

    if (!hasSales(date)) {
        Query q(m_db, QStringLiteral("INSERT INTO sales_days (business_date, source, other_revenue, other_revenue_b, "
                                     "other_revenue_c, other_note, created_at, updated_at) VALUES (:date, :source, :other, "
                                     ":otherB, :otherC, :note, :created, :updated)"));
        q.bind(QStringLiteral(":date"), toDateText(date));
        q.bind(QStringLiteral(":source"), fromBills ? QStringLiteral("bills") : QStringLiteral("sheet"));
        q.bind(QStringLiteral(":other"), otherRevenue);
        q.bind(QStringLiteral(":otherB"), otherRevenueB);
        q.bind(QStringLiteral(":otherC"), otherRevenueC);
        q.bind(QStringLiteral(":note"), otherNote.trimmed().left(500));
        q.bind(QStringLiteral(":created"), now);
        q.bind(QStringLiteral(":updated"), now);
        q.exec();
    } else {
        Query q(m_db, QStringLiteral("UPDATE sales_days SET other_revenue = :other, other_revenue_b = :otherB, other_revenue_c = :otherC, "
                                     "other_note = :note, updated_at = :now WHERE business_date = :date"));
        q.bind(QStringLiteral(":other"), otherRevenue);
        q.bind(QStringLiteral(":otherB"), otherRevenueB);
        q.bind(QStringLiteral(":otherC"), otherRevenueC);
        q.bind(QStringLiteral(":note"), otherNote.trimmed().left(500));
        q.bind(QStringLiteral(":now"), now);
        q.bind(QStringLiteral(":date"), toDateText(date));
        q.exec();
    }

    // Lines left off the input count as zero.
    QSet<qint64> seen;
    for (const LineWrite &w : input)
        seen.insert(w.dishId);
    QList<LineWrite> lines = input;
    for (const SalesLine &old : existing) {
        if (!seen.contains(old.dishId)) {
            LineWrite zero;
            zero.dishId = old.dishId;
            zero.quantity = 0;
            zero.unitPrice = old.unitPrice;
            zero.revenue = 0;
            zero.revenueB = 0;
            zero.revenueC = 0;
            lines << zero;
        }
    }

    for (const LineWrite &in : lines) {
        const bool had = existing.contains(in.dishId);
        if (!had && in.quantity == 0)
            continue;
        const SalesLine old = existing.value(in.dishId);
        if (had && old.quantity == in.quantity) {
            if (old.unitPrice != in.unitPrice || old.revenue != in.revenue || old.revenueB != in.revenueB
                || old.revenueC != in.revenueC) {
                Query q(m_db, QStringLiteral("UPDATE sales_lines SET unit_price = :price, revenue = :revenue, "
                                             "revenue_b = :revenueB, revenue_c = :revenueC WHERE id = :id"));
                q.bind(QStringLiteral(":price"), in.unitPrice);
                q.bind(QStringLiteral(":revenue"), in.revenue);
                q.bind(QStringLiteral(":revenueB"), in.revenueB);
                q.bind(QStringLiteral(":revenueC"), in.revenueC);
                q.bind(QStringLiteral(":id"), old.id);
                q.exec();
            }
            continue;
        }
        const Dish dish = m_menu.dish(in.dishId);
        if (!had && !dish.active)
            throw Error(T("sales.has_been_deactivated").arg(dish.name));

        const DishCosting costing = m_menu.costDish(dish);
        if (had && fromBills && in.quantity > old.quantity) {
            // FR-B2: a new bill only takes out the stock of its own portions, from the current recipe; what earlier
            // bills took out stays. Fewer portions (a bill changed or cancelled) are redone in full below (FR-S3).
            const qint64 more = in.quantity - old.quantity;
            Query q(m_db, QStringLiteral("UPDATE sales_lines SET dish_name = :name, category_name = :category, "
                                         "quantity = :quantity, unit_price = :price, revenue = :revenue, "
                                         "revenue_b = :revenueB, revenue_c = :revenueC, cost = :cost, has_recipe = :recipe, "
                                         "cost_complete = :complete WHERE id = :id"));
            q.bind(QStringLiteral(":name"), dish.name);
            q.bind(QStringLiteral(":category"), dish.categoryName);
            q.bind(QStringLiteral(":quantity"), in.quantity);
            q.bind(QStringLiteral(":price"), in.unitPrice);
            q.bind(QStringLiteral(":revenue"), in.revenue);
            q.bind(QStringLiteral(":revenueB"), in.revenueB);
            q.bind(QStringLiteral(":revenueC"), in.revenueC);
            q.bind(QStringLiteral(":cost"), checkedAdd(old.cost, checkedMul(costing.costing.cost, more)));
            q.bind(QStringLiteral(":recipe"), costing.hasRecipe ? 1 : 0);
            q.bind(QStringLiteral(":complete"), (old.costComplete && costing.costing.complete) ? 1 : 0);
            q.bind(QStringLiteral(":id"), old.id);
            q.exec();
            writeConsumption(old.id, date, dish.id, more);
            continue;
        }
        const qint64 lineCost = checkedMul(costing.costing.cost, in.quantity);
        qint64 lineId = old.id;
        if (!had) {
            Query q(m_db, QStringLiteral("INSERT INTO sales_lines (business_date, dish_id, dish_name, category_name, "
                                         "quantity, unit_price, revenue, revenue_b, revenue_c, cost, has_recipe, cost_complete) "
                                         "VALUES (:date, :dish, :name, :category, :quantity, :price, :revenue, :revenueB, :revenueC, "
                                         ":cost, :recipe, :complete)"));
            q.bind(QStringLiteral(":date"), toDateText(date));
            q.bind(QStringLiteral(":dish"), dish.id);
            q.bind(QStringLiteral(":name"), dish.name);
            q.bind(QStringLiteral(":category"), dish.categoryName);
            q.bind(QStringLiteral(":quantity"), in.quantity);
            q.bind(QStringLiteral(":price"), in.unitPrice);
            q.bind(QStringLiteral(":revenue"), in.revenue);
            q.bind(QStringLiteral(":revenueB"), in.revenueB);
            q.bind(QStringLiteral(":revenueC"), in.revenueC);
            q.bind(QStringLiteral(":cost"), lineCost);
            q.bind(QStringLiteral(":recipe"), costing.hasRecipe ? 1 : 0);
            q.bind(QStringLiteral(":complete"), costing.costing.complete ? 1 : 0);
            q.exec();
            lineId = q.lastInsertId();
        } else {
            // FR-S3: the old movements are undone exactly, and the new quantity uses the current recipe.
            reverseConsumption(lineId);
            Query q(m_db, QStringLiteral("UPDATE sales_lines SET dish_name = :name, category_name = :category, "
                                         "quantity = :quantity, unit_price = :price, revenue = :revenue, "
                                         "revenue_b = :revenueB, revenue_c = :revenueC, cost = :cost, has_recipe = :recipe, "
                                         "cost_complete = :complete WHERE id = :id"));
            q.bind(QStringLiteral(":name"), dish.name);
            q.bind(QStringLiteral(":category"), dish.categoryName);
            q.bind(QStringLiteral(":quantity"), in.quantity);
            q.bind(QStringLiteral(":price"), in.unitPrice);
            q.bind(QStringLiteral(":revenue"), in.revenue);
            q.bind(QStringLiteral(":revenueB"), in.revenueB);
            q.bind(QStringLiteral(":revenueC"), in.revenueC);
            q.bind(QStringLiteral(":cost"), lineCost);
            q.bind(QStringLiteral(":recipe"), costing.hasRecipe ? 1 : 0);
            q.bind(QStringLiteral(":complete"), costing.costing.complete ? 1 : 0);
            q.bind(QStringLiteral(":id"), lineId);
            q.exec();
        }
        if (in.quantity > 0)
            writeConsumption(lineId, date, dish.id, in.quantity);
    }
}

bool SalesService::hasSales(const QDate &date) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM sales_days WHERE business_date = :date)"));
    q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    return q.next() && q.int64(0) != 0;
}

bool SalesService::isSheetDay(const QDate &date) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM sales_days WHERE business_date = :date AND source = 'sheet')"));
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
