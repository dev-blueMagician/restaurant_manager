#include "stock.h"

#include "audit.h"
#include "clock.h"
#include "csv.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "lists.h"

#include <algorithm>

namespace rm {

namespace {

const char *const kKindCodes[] = { "opening", "receipt", "return", "sale", "waste", "staff_meal", "kitchen_use", "count" };
const int kKindCount = 8;

const char kSelectMovements[] =
    "SELECT m.id, m.ingredient_id, i.name, i.base_unit, i.display_unit, m.business_date, m.kind, m.quantity, m.value, "
    "coalesce(m.reason_id, 0), coalesce(r.name, ''), m.note, coalesce(m.count_id, 0), coalesce(m.reverses_id, 0), "
    "coalesce((SELECT x.id FROM stock_movements x WHERE x.reverses_id = m.id), 0), m.created_at "
    "FROM stock_movements m "
    "JOIN ingredients i ON i.id = m.ingredient_id "
    "LEFT JOIN lists r ON r.id = m.reason_id ";

Movement readMovement(const Query &query)
{
    Movement m;
    m.id = query.int64(0);
    m.ingredientId = query.int64(1);
    m.ingredientName = query.text(2);
    const BaseUnit base = BaseUnit(query.int64(3));
    if (!findUnit(base, query.text(4), &m.unit))
        m.unit = baseUnit(base);
    m.date = fromDateText(query.text(5));
    movementKindFromCode(query.text(6), &m.kind);
    m.quantity = query.int64(7);
    m.value = query.int64(8);
    m.reasonId = query.int64(9);
    m.reasonName = query.text(10);
    m.note = query.text(11);
    m.countId = query.int64(12);
    m.reversesId = query.int64(13);
    m.reversedById = query.int64(14);
    m.createdAt = fromIsoUtc(query.text(15));
    return m;
}

bool isManualKind(MovementKind kind)
{
    return kind == MovementKind::Opening || kind == MovementKind::Waste || kind == MovementKind::StaffMeal
        || kind == MovementKind::KitchenUse;
}

} // namespace

const char *movementKindCode(MovementKind kind)
{
    return kKindCodes[int(kind)];
}

bool movementKindFromCode(const QString &code, MovementKind *kind)
{
    for (int i = 0; i < kKindCount; ++i) {
        if (code == QLatin1String(kKindCodes[i])) {
            *kind = MovementKind(i);
            return true;
        }
    }
    return false;
}

QString movementKindName(MovementKind kind)
{
    switch (kind) {
    case MovementKind::Opening:
        return QCoreApplication::translate("Stock", "Opening stock");
    case MovementKind::Receipt:
        return QCoreApplication::translate("Stock", "Delivery");
    case MovementKind::Return:
        return QCoreApplication::translate("Stock", "Return to supplier");
    case MovementKind::Sale:
        return QCoreApplication::translate("Stock", "Sales");
    case MovementKind::Waste:
        return QCoreApplication::translate("Stock", "Waste");
    case MovementKind::StaffMeal:
        return QCoreApplication::translate("Stock", "Staff meal");
    case MovementKind::KitchenUse:
        return QCoreApplication::translate("Stock", "Kitchen use");
    case MovementKind::Count:
        return QCoreApplication::translate("Stock", "Stock count");
    }
    return QString();
}

StockService::StockService(Database &db, AuditLog &audit, CurrencyService &currencies, IngredientService &ingredients,
                           ListService &lists, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_currencies(currencies)
    , m_ingredients(ingredients)
    , m_lists(lists)
    , m_clock(clock)
{
}

qint64 StockService::valueOut(const Ingredient &stock, qint64 quantity)
{
    if (quantity <= 0)
        return 0;
    if (stock.onHand > 0 && quantity < stock.onHand)
        return mulDiv(quantity, stock.stockValue, stock.onHand);
    qint64 value = 0;
    qint64 beyond = quantity;
    if (stock.onHand > 0) {
        value = stock.stockValue; // all that is left
        beyond = quantity - stock.onHand;
    }
    if (beyond > 0 && stock.costQuantity > 0)
        value = checkedAdd(value, mulDiv(beyond, stock.costValue, stock.costQuantity));
    return value;
}

qint64 StockService::valueIn(const Ingredient &stock, qint64 quantity)
{
    if (quantity <= 0 || stock.costQuantity <= 0)
        return 0;
    return mulDiv(quantity, stock.costValue, stock.costQuantity);
}

QDate StockService::closedThrough() const
{
    const QVariant date = scalar(m_db, QStringLiteral("SELECT max(count_date) FROM stock_counts WHERE status = 'posted'"));
    return date.isNull() ? QDate() : fromDateText(date.toString());
}

void StockService::checkDateOpen(const QDate &date, bool forCount) const
{
    if (!date.isValid())
        throw Error(tr("Enter a date."));
    if (date > localToday(m_clock))
        throw Error(tr("The date can't be in the future."));
    const QDate closed = closedThrough();
    if (closed.isValid() && (date < closed || (date == closed && !forCount)))
        throw Error(tr("Stock is closed up to %1 by a posted stock count, so nothing can be dated on or before then.")
                        .arg(toDateText(closed)));
}

QString StockService::describe(const Ingredient &ingredient, qint64 quantity) const
{
    return QStringLiteral("%1 %2").arg(formatQuantity(quantity, ingredient.unit()), ingredient.name);
}

QString StockService::formatHomeMoney(qint64 minor) const
{
    return formatMoney(minor, m_currencies.home(), MoneyLabel::Code);
}

qint64 StockService::insertMovement(const NewMovement &m)
{
    Query query(m_db, QStringLiteral("INSERT INTO stock_movements (ingredient_id, business_date, kind, quantity, value, "
                                     "reason_id, note, count_id, reverses_id, receipt_line_id, return_id, sales_line_id, created_at) "
                                     "VALUES (:ingredient, :date, :kind, :quantity, :value, :reason, :note, :count, "
                                     ":reverses, :receipt_line, :return, :sales_line, :now)"));
    query.bind(QStringLiteral(":sales_line"), m.salesLineId == 0 ? nullInteger() : QVariant(m.salesLineId));
    query.bind(QStringLiteral(":receipt_line"), m.receiptLineId == 0 ? nullInteger() : QVariant(m.receiptLineId));
    query.bind(QStringLiteral(":return"), m.returnId == 0 ? nullInteger() : QVariant(m.returnId));
    query.bind(QStringLiteral(":ingredient"), m.ingredientId);
    query.bind(QStringLiteral(":date"), toDateText(m.date));
    query.bind(QStringLiteral(":kind"), QString::fromLatin1(movementKindCode(m.kind)));
    query.bind(QStringLiteral(":quantity"), m.quantity);
    query.bind(QStringLiteral(":value"), m.value);
    query.bind(QStringLiteral(":reason"), m.reasonId == 0 ? nullInteger() : QVariant(m.reasonId));
    query.bind(QStringLiteral(":note"), m.note);
    query.bind(QStringLiteral(":count"), m.countId == 0 ? nullInteger() : QVariant(m.countId));
    query.bind(QStringLiteral(":reverses"), m.reversesId == 0 ? nullInteger() : QVariant(m.reversesId));
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.exec();
    return query.lastInsertId();
}

qint64 StockService::addOpeningStock(qint64 ingredientId, const QDate &date, qint64 quantity, qint64 value,
                                     const QString &note)
{
    const Ingredient ingredient = m_ingredients.get(ingredientId);
    if (!ingredient.active)
        throw Error(tr("%1 has been deactivated.").arg(ingredient.name));
    if (quantity <= 0)
        throw Error(tr("Enter a quantity above zero."));
    if (value < 0)
        throw Error(tr("The value can't be below zero."));
    checkDateOpen(date);

    NewMovement m;
    m.ingredientId = ingredientId;
    m.date = date;
    m.kind = MovementKind::Opening;
    m.quantity = quantity;
    m.value = value;
    m.note = note.trimmed();

    Transaction transaction(m_db);
    const qint64 id = insertMovement(m);
    m_audit.record(audit::OpeningStock,
                   QStringLiteral("Opening stock on %1: %2, value %3.")
                       .arg(toDateText(date), describe(ingredient, quantity))
                       .arg(formatHomeMoney(value)),
                   QStringLiteral("stock_movement"), id);
    transaction.commit();
    return id;
}

qint64 StockService::takeOut(qint64 ingredientId, const QDate &date, MovementKind kind, qint64 quantity,
                             qint64 reasonId, const QString &note)
{
    if (kind != MovementKind::Waste && kind != MovementKind::StaffMeal && kind != MovementKind::KitchenUse)
        throw Error(tr("Only waste, staff meals and kitchen use are recorded here."));
    const Ingredient ingredient = m_ingredients.get(ingredientId);
    if (!ingredient.active)
        throw Error(tr("%1 has been deactivated.").arg(ingredient.name));
    if (quantity <= 0)
        throw Error(tr("Enter a quantity above zero."));
    if (quantity > ingredient.onHand)
        throw Error(tr("Only %1 of %2 is in stock, so %3 can't be taken out.")
                        .arg(formatQuantity(qMax<qint64>(0, ingredient.onHand), ingredient.unit()), ingredient.name,
                             formatQuantity(quantity, ingredient.unit())));
    if (kind == MovementKind::Waste) {
        if (reasonId == 0)
            throw Error(tr("Choose the reason for the waste."));
        m_lists.checkUsable(reasonId, ListKind::WasteReason);
    } else {
        reasonId = 0;
    }
    checkDateOpen(date);

    NewMovement m;
    m.ingredientId = ingredientId;
    m.date = date;
    m.kind = kind;
    m.quantity = -quantity;
    m.value = -valueOut(ingredient, quantity);
    m.reasonId = reasonId;
    m.note = note.trimmed();

    Transaction transaction(m_db);
    const qint64 id = insertMovement(m);
    m_audit.record(audit::StockOut,
                   QStringLiteral("%1 on %2: %3, value %4.")
                       .arg(movementKindName(kind), toDateText(date), describe(ingredient, quantity))
                       .arg(formatHomeMoney(-m.value)),
                   QStringLiteral("stock_movement"), id);
    transaction.commit();
    return id;
}

Movement StockService::movement(qint64 id) const
{
    Query query(m_db, QString::fromLatin1(kSelectMovements) + QStringLiteral("WHERE m.id = :id"));
    query.bind(QStringLiteral(":id"), id);
    query.exec();
    if (!query.next())
        throw Error(tr("That stock movement doesn't exist."));
    return readMovement(query);
}

bool StockService::canReverse(const Movement &m) const
{
    if (!isManualKind(m.kind) || m.reversesId != 0 || m.reversedById != 0)
        return false;
    const QDate closed = closedThrough();
    return !closed.isValid() || m.date > closed;
}

qint64 StockService::reverse(qint64 movementId)
{
    const Movement original = movement(movementId);
    if (!isManualKind(original.kind))
        throw Error(tr("Only opening stock, waste, staff meals and kitchen use can be reversed here."));
    if (original.reversesId != 0)
        throw Error(tr("This is itself a reversal."));
    if (original.reversedById != 0)
        throw Error(tr("This has already been reversed."));
    const QDate closed = closedThrough();
    if (closed.isValid() && original.date <= closed)
        throw Error(tr("Stock is closed up to %1 by a posted stock count, so this can't be reversed.")
                        .arg(toDateText(closed)));
    const Ingredient ingredient = m_ingredients.get(original.ingredientId);
    if (original.quantity > 0 && ingredient.onHand < original.quantity)
        throw Error(tr("Some of this %1 has already been used, so it can't be reversed. Correct the stock with a stock "
                       "count instead.")
                        .arg(ingredient.name));

    NewMovement m;
    m.ingredientId = original.ingredientId;
    m.date = original.date;
    m.kind = original.kind;
    m.quantity = -original.quantity;
    m.value = -original.value;
    m.reasonId = original.reasonId;
    m.note = tr("Reversal");
    m.reversesId = original.id;

    Transaction transaction(m_db);
    const qint64 id = insertMovement(m);
    m_audit.record(audit::MovementReversed,
                   QStringLiteral("Reversed %1 on %2: %3.")
                       .arg(movementKindName(original.kind), toDateText(original.date),
                            describe(ingredient, qAbs(original.quantity))),
                   QStringLiteral("stock_movement"), id);
    transaction.commit();
    return id;
}

QList<Movement> StockService::movements(const MovementFilter &filter) const
{
    QString sql = QString::fromLatin1(kSelectMovements) + QStringLiteral("WHERE 1 = 1");
    if (filter.ingredientId != 0)
        sql += QStringLiteral(" AND m.ingredient_id = :ingredient");
    if (filter.from.isValid())
        sql += QStringLiteral(" AND m.business_date >= :from");
    if (filter.to.isValid())
        sql += QStringLiteral(" AND m.business_date <= :to");
    if (!filter.kinds.isEmpty()) {
        QStringList codes;
        for (MovementKind kind : filter.kinds)
            codes << QStringLiteral("'%1'").arg(QLatin1String(movementKindCode(kind)));
        sql += QStringLiteral(" AND m.kind IN (%1)").arg(codes.join(QLatin1Char(',')));
    }
    sql += QStringLiteral(" ORDER BY m.business_date DESC, m.id DESC");
    if (filter.limit > 0)
        sql += QStringLiteral(" LIMIT %1").arg(filter.limit);

    Query query(m_db, sql);
    if (filter.ingredientId != 0)
        query.bind(QStringLiteral(":ingredient"), filter.ingredientId);
    if (filter.from.isValid())
        query.bind(QStringLiteral(":from"), toDateText(filter.from));
    if (filter.to.isValid())
        query.bind(QStringLiteral(":to"), toDateText(filter.to));
    query.exec();
    QList<Movement> result;
    while (query.next())
        result << readMovement(query);
    return result;
}

QString StockService::movementsCsv(const MovementFilter &filter, int homeDecimals) const
{
    MovementFilter all = filter;
    all.limit = 0;
    QList<Movement> rows = movements(all);
    std::reverse(rows.begin(), rows.end());

    QString csv = csvLine(QStringList() << QStringLiteral("date") << QStringLiteral("ingredient")
                                        << QStringLiteral("type") << QStringLiteral("quantity") << QStringLiteral("unit")
                                        << QStringLiteral("value") << QStringLiteral("reason") << QStringLiteral("note")
                                        << QStringLiteral("reversal_of") << QStringLiteral("id"));
    for (const Movement &m : rows) {
        csv += csvLine(QStringList()
                       << csvField(toDateText(m.date), false) << csvField(m.ingredientName)
                       << csvField(movementKindName(m.kind))
                       << csvField(formatScaled(m.quantity, kQuantityScale + m.unit.exponent, 0, false), false)
                       << csvField(m.unit.symbol)
                       << csvField(formatScaled(m.value, homeDecimals, homeDecimals, false), false)
                       << csvField(m.reasonName) << csvField(m.note)
                       << csvField(m.reversesId ? QString::number(m.reversesId) : QString(), false)
                       << csvField(QString::number(m.id), false));
    }
    return csv;
}

qint64 StockService::onHandAt(qint64 ingredientId, const QDate &date) const
{
    Query query(m_db, QStringLiteral("SELECT coalesce(sum(quantity), 0) FROM stock_movements "
                                     "WHERE ingredient_id = :ingredient AND business_date <= :date"));
    query.bind(QStringLiteral(":ingredient"), ingredientId);
    query.bind(QStringLiteral(":date"), toDateText(date));
    query.exec();
    return query.next() ? query.int64(0) : 0;
}

QList<StockService::LowStock> StockService::lowStock() const
{
    QList<LowStock> result;
    for (const Ingredient &i : m_ingredients.list()) {
        if (!i.isLow())
            continue;
        LowStock item;
        item.ingredient = i;
        item.suggested = i.reorderQuantity > 0 ? i.reorderQuantity : 2 * i.reorderLevel - i.onHand;
        result << item;
    }
    return result;
}

} // namespace rm
