#include "stockcount.h"
#include "texts.h"

#include "audit.h"
#include "clock.h"
#include "db/database.h"
#include "error.h"
#include "ingredients.h"
#include "lists.h"
#include "stock.h"

#include <algorithm>

namespace rm {

namespace {

const char *const kScopeCodes[] = { "all", "category", "location" };

CountScope scopeFromCode(const QString &code)
{
    for (int i = 0; i < 3; ++i) {
        if (code == QLatin1String(kScopeCodes[i]))
            return CountScope(i);
    }
    return CountScope::All;
}

const char kSelectCounts[] =
    "SELECT c.id, c.count_date, c.scope, coalesce(c.scope_id, 0), coalesce(l.name, ''), c.status, c.note, "
    "coalesce(c.posted_at, ''), "
    "(SELECT count(*) FROM stock_count_lines x WHERE x.count_id = c.id), "
    "(SELECT count(*) FROM stock_count_lines x WHERE x.count_id = c.id AND x.counted IS NOT NULL) "
    "FROM stock_counts c LEFT JOIN lists l ON l.id = c.scope_id ";

StockCount readCount(const Query &query)
{
    StockCount c;
    c.id = query.int64(0);
    c.date = fromDateText(query.text(1));
    c.scope = scopeFromCode(query.text(2));
    c.scopeId = query.int64(3);
    c.scopeName = c.scope == CountScope::All ? StockCountService::scopeText(CountScope::All) : query.text(4);
    c.posted = query.text(5) == QLatin1String("posted");
    c.note = query.text(6);
    c.postedAt = fromIsoUtc(query.text(7));
    c.lines = int(query.int64(8));
    c.counted = int(query.int64(9));
    return c;
}

} // namespace

StockCountService::StockCountService(Database &db, AuditLog &audit, IngredientService &ingredients, ListService &lists,
                                     StockService &stock, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_ingredients(ingredients)
    , m_lists(lists)
    , m_stock(stock)
    , m_clock(clock)
{
}

QString StockCountService::scopeText(CountScope scope)
{
    switch (scope) {
    case CountScope::All:
        return T("stockcount.all_ingredients");
    case CountScope::Category:
        return T("stockcount.one_category");
    case CountScope::Location:
        return T("stockcount.one_storage_location");
    }
    return QString();
}

qint64 StockCountService::create(const QDate &date, CountScope scope, qint64 scopeId, const QString &note)
{
    m_stock.checkDateOpen(date, true);
    if (scope == CountScope::All) {
        scopeId = 0;
    } else {
        if (scopeId == 0)
            throw Error(scope == CountScope::Category ? T("stockcount.choose_category_to_count")
                                                      : T("stockcount.choose_storage_location_to_count"));
        m_lists.checkUsable(scopeId, scope == CountScope::Category ? ListKind::IngredientCategory : ListKind::Location);
    }

    IngredientFilter filter;
    if (scope == CountScope::Category)
        filter.categoryId = scopeId;
    else if (scope == CountScope::Location)
        filter.locationId = scopeId;
    const QList<Ingredient> ingredients = m_ingredients.list(filter);
    if (ingredients.isEmpty())
        throw Error(T("stockcount.there_are_no_active_ingredients"));

    Transaction transaction(m_db);
    Query insert(m_db, QStringLiteral("INSERT INTO stock_counts (count_date, scope, scope_id, note, created_at) "
                                      "VALUES (:date, :scope, :scope_id, :note, :now)"));
    insert.bind(QStringLiteral(":date"), toDateText(date));
    insert.bind(QStringLiteral(":scope"), QString::fromLatin1(kScopeCodes[int(scope)]));
    insert.bind(QStringLiteral(":scope_id"), scopeId == 0 ? nullInteger() : QVariant(scopeId));
    insert.bind(QStringLiteral(":note"), note.trimmed());
    insert.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    insert.exec();
    const qint64 id = insert.lastInsertId();
    for (const Ingredient &i : ingredients) {
        Query line(m_db, QStringLiteral("INSERT INTO stock_count_lines (count_id, ingredient_id) VALUES (:count, :ingredient)"));
        line.bind(QStringLiteral(":count"), id);
        line.bind(QStringLiteral(":ingredient"), i.id);
        line.exec();
    }
    m_audit.record(audit::CountCreated,
                   QStringLiteral("Stock count for %1 started, %2 ingredients.").arg(toDateText(date)).arg(ingredients.size()),
                   QStringLiteral("stock_count"), id);
    transaction.commit();
    return id;
}

QList<StockCount> StockCountService::list() const
{
    Query query(m_db, QString::fromLatin1(kSelectCounts) + QStringLiteral("ORDER BY c.count_date DESC, c.id DESC"));
    query.exec();
    QList<StockCount> result;
    while (query.next())
        result << readCount(query);
    return result;
}

StockCount StockCountService::get(qint64 id) const
{
    Query query(m_db, QString::fromLatin1(kSelectCounts) + QStringLiteral("WHERE c.id = :id"));
    query.bind(QStringLiteral(":id"), id);
    query.exec();
    if (!query.next())
        throw Error(T("stockcount.that_stock_count_no_longer"));
    return readCount(query);
}

StockCount StockCountService::requireDraft(qint64 countId) const
{
    const StockCount count = get(countId);
    if (count.posted)
        throw Error(T("stockcount.this_stock_count_has_been"));
    return count;
}

QList<CountLine> StockCountService::lines(qint64 countId) const
{
    const StockCount count = get(countId);
    Query query(m_db, QStringLiteral("SELECT ingredient_id, counted, expected, difference_value FROM stock_count_lines "
                                     "WHERE count_id = :count"));
    query.bind(QStringLiteral(":count"), countId);
    query.exec();
    QList<CountLine> result;
    while (query.next()) {
        CountLine line;
        line.ingredientId = query.int64(0);
        line.isCounted = !query.isNull(1);
        line.counted = query.int64(1);
        const Ingredient ingredient = m_ingredients.get(line.ingredientId);
        line.name = ingredient.name;
        line.unit = ingredient.unit();
        if (count.posted) {
            line.expected = query.int64(2);
            line.differenceValue = query.int64(3);
            line.difference = line.isCounted ? line.counted - line.expected : 0;
        } else {
            line.expected = m_stock.onHandAt(line.ingredientId, count.date);
            if (line.isCounted) {
                line.difference = line.counted - line.expected;
                line.differenceValue = line.difference >= 0 ? StockService::valueIn(ingredient, line.difference)
                                                            : -StockService::valueOut(ingredient, -line.difference);
            }
        }
        result << line;
    }
    std::sort(result.begin(), result.end(), [](const CountLine &a, const CountLine &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return result;
}

void StockCountService::setCounted(qint64 countId, qint64 ingredientId, bool isCounted, qint64 quantity)
{
    requireDraft(countId);
    if (isCounted && quantity < 0)
        throw Error(T("stockcount.counted_quantity_can_t_be"));
    Query query(m_db, QStringLiteral("UPDATE stock_count_lines SET counted = :counted "
                                     "WHERE count_id = :count AND ingredient_id = :ingredient"));
    query.bind(QStringLiteral(":counted"), isCounted ? QVariant(quantity) : nullInteger());
    query.bind(QStringLiteral(":count"), countId);
    query.bind(QStringLiteral(":ingredient"), ingredientId);
    query.exec();
    if (query.rowsAffected() == 0)
        throw Error(T("stockcount.that_ingredient_isn_t_on"));
}

int StockCountService::post(qint64 countId)
{
    const StockCount count = requireDraft(countId);
    m_stock.checkDateOpen(count.date, true);
    const QDate closed = m_stock.closedThrough();
    if (closed.isValid() && count.date < closed)
        throw Error(T("stockcount.stock_count_for_later_date"));

    Transaction transaction(m_db);
    int adjustments = 0;
    qint64 totalValue = 0;
    for (const CountLine &line : lines(countId)) {
        // Worked out again inside the transaction, from the stock as it is now.
        const Ingredient ingredient = m_ingredients.get(line.ingredientId);
        const qint64 expected = m_stock.onHandAt(line.ingredientId, count.date);
        qint64 differenceValue = 0;
        if (line.isCounted && line.counted != expected) {
            const qint64 difference = line.counted - expected;
            differenceValue = difference > 0 ? StockService::valueIn(ingredient, difference)
                                             : -StockService::valueOut(ingredient, -difference);
            NewMovement m;
            m.ingredientId = line.ingredientId;
            m.date = count.date;
            m.kind = MovementKind::Count;
            m.quantity = difference;
            m.value = differenceValue;
            m.countId = countId;
            m_stock.insertMovement(m);
            ++adjustments;
            totalValue += differenceValue;
        }
        Query update(m_db, QStringLiteral("UPDATE stock_count_lines SET expected = :expected, difference_value = :value "
                                          "WHERE count_id = :count AND ingredient_id = :ingredient"));
        update.bind(QStringLiteral(":expected"), expected);
        update.bind(QStringLiteral(":value"), differenceValue);
        update.bind(QStringLiteral(":count"), countId);
        update.bind(QStringLiteral(":ingredient"), line.ingredientId);
        update.exec();
    }
    Query posted(m_db, QStringLiteral("UPDATE stock_counts SET status = 'posted', posted_at = :now WHERE id = :id"));
    posted.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    posted.bind(QStringLiteral(":id"), countId);
    posted.exec();
    m_audit.record(audit::CountPosted,
                   QStringLiteral("Stock count for %1 posted: %2 adjustments, net value %3. Stock is closed up to %1.")
                       .arg(toDateText(count.date))
                       .arg(adjustments)
                       .arg(m_stock.formatHomeMoney(totalValue)),
                   QStringLiteral("stock_count"), countId);
    transaction.commit();
    return adjustments;
}

void StockCountService::removeDraft(qint64 countId)
{
    const StockCount count = requireDraft(countId);
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("DELETE FROM stock_counts WHERE id = :id"));
    query.bind(QStringLiteral(":id"), countId);
    query.exec();
    m_audit.record(audit::CountDeleted, QStringLiteral("Draft stock count for %1 deleted.").arg(toDateText(count.date)),
                   QStringLiteral("stock_count"), countId);
    transaction.commit();
}

} // namespace rm
