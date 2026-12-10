#include "bills.h"
#include "texts.h"

#include "account.h"
#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "menu.h"
#include "rooms.h"
#include "sales.h"
#include "stock.h"

#include <algorithm>

namespace rm {

namespace {

// FR-M3 in whole numbers. A bill with totals in both currencies is split into totalA * totalB parts: a minor unit
// of A is worth totalB parts, and one of B is worth totalA parts. A bill with a total in one currency is split
// into that total, and the other currency can't pay it.
struct Parts
{
    qint64 left = 0;
    qint64 unitA = 0;
    qint64 unitB = 0;

    // Less than one minor unit in either currency.
    qint64 tolerance() const { return qMax<qint64>(1, qMax(unitA, unitB)); }
};

Parts parts(qint64 totalA, qint64 totalB, qint64 paidA, qint64 paidB)
{
    Parts p;
    if (totalA > 0 && totalB > 0) {
        p.unitA = totalB;
        p.unitB = totalA;
        p.left = checkedAdd(checkedMul(totalA, totalB),
                            -checkedAdd(checkedMul(paidA, totalB), checkedMul(paidB, totalA)));
    } else if (totalA > 0) {
        p.unitA = 1;
        p.left = totalA - paidA;
    } else if (totalB > 0) {
        p.unitB = 1;
        p.left = totalB - paidB;
    } else {
        // Nothing to pay: anything paid is too much.
        p.unitA = 1;
        p.unitB = 1;
        p.left = -checkedAdd(paidA, paidB);
    }
    return p;
}

// n / d to the nearest whole number, for n >= 0 and d > 0.
qint64 roundDiv(qint64 n, qint64 d)
{
    return n / d + ((n % d) * 2 >= d ? 1 : 0);
}

QVariant idOrNull(qint64 id)
{
    return id != 0 ? QVariant(id) : nullInteger();
}

} // namespace

BillDue billDue(qint64 totalA, qint64 totalB, qint64 paidA, qint64 paidB)
{
    const Parts p = parts(totalA, totalB, paidA, paidB);
    BillDue due;
    due.settled = p.left < p.tolerance();
    due.overpaid = -p.left >= p.tolerance();
    if (!due.settled) {
        due.a = p.unitA > 0 ? roundDiv(p.left, p.unitA) : 0;
        due.b = p.unitB > 0 ? roundDiv(p.left, p.unitB) : 0;
    }
    return due;
}

void payTowards(qint64 totalA, qint64 totalB, qint64 paidA, qint64 paidB, qint64 availableA, qint64 availableB,
                qint64 *takeA, qint64 *takeB)
{
    *takeA = 0;
    *takeB = 0;
    if (totalA == 0 && totalB == 0)
        return;
    Parts p = parts(totalA, totalB, paidA, paidB);
    if (p.left < p.tolerance())
        return;
    if (p.unitA > 0 && availableA > 0) {
        *takeA = qMin(availableA, roundDiv(p.left, p.unitA));
        p.left -= checkedMul(*takeA, p.unitA);
    }
    if (p.left >= p.tolerance() && p.unitB > 0 && availableB > 0) {
        *takeB = qMin(availableB, roundDiv(p.left, p.unitB));
        p.left -= checkedMul(*takeB, p.unitB);
    }
}

qint64 BillLine::amountA() const
{
    return checkedMul(quantity, priceA);
}

qint64 BillLine::amountB() const
{
    return checkedMul(quantity, priceB);
}

BillDue Bill::due() const
{
    return billDue(totalA, totalB, paidA(), paidB());
}

QString Bill::place() const
{
    if (roomName.isEmpty())
        return tableName.isEmpty() ? QString() : T("bills.table_only").arg(tableName);
    return tableName.isEmpty() ? roomName : T("bills.room_and_table").arg(roomName, tableName);
}

BillService::BillService(Database &db, AuditLog &audit, CurrencyService &currencies, MenuService &menu,
                         SalesService &sales, StockService &stock, RoomService &rooms, AccountService &account,
                         const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_currencies(currencies)
    , m_menu(menu)
    , m_sales(sales)
    , m_stock(stock)
    , m_rooms(rooms)
    , m_account(account)
    , m_clock(clock)
    , m_deferSales(false)
{
}

void BillService::updateSales(const QDate &date)
{
    if (!m_deferSales)
        m_sales.updateFromBills(date);
    else if (!m_deferredDates.contains(date))
        m_deferredDates << date;
}

void BillService::discardDeferredSales()
{
    m_deferSales = false;
    m_deferredDates.clear();
}

void BillService::deferSales(bool defer)
{
    m_deferSales = defer;
    if (defer)
        return;
    std::sort(m_deferredDates.begin(), m_deferredDates.end());
    const QList<QDate> dates = m_deferredDates;
    m_deferredDates.clear();
    for (const QDate &date : dates)
        m_sales.updateFromBills(date);
}

QList<Bill> BillService::read(const QString &where, qint64 id, const QDate &date) const
{
    Query q(m_db, QStringLiteral("SELECT b.id, b.business_date, b.number, b.room_id, r.name, b.table_id, t.name, "
                                 "b.customer_id, c.name, b.total_a, b.total_b, b.paid_a, b.paid_b, b.note, b.cancelled, "
                                 "b.cancel_reason, b.created_by, "
                                 "(SELECT COALESCE(SUM(a.amount_a), 0) FROM customer_allocations a JOIN customer_payments p "
                                 "ON p.id = a.payment_id WHERE a.bill_id = b.id AND p.voided = 0), "
                                 "(SELECT COALESCE(SUM(a.amount_b), 0) FROM customer_allocations a JOIN customer_payments p "
                                 "ON p.id = a.payment_id WHERE a.bill_id = b.id AND p.voided = 0) "
                                 "FROM bills b LEFT JOIN rooms r ON r.id = b.room_id "
                                 "LEFT JOIN dining_tables t ON t.id = b.table_id "
                                 "LEFT JOIN customers c ON c.id = b.customer_id WHERE ")
                      + where + QStringLiteral(" ORDER BY b.business_date, b.number"));
    if (where.contains(QLatin1String(":id")))
        q.bind(QStringLiteral(":id"), id);
    if (where.contains(QLatin1String(":date")))
        q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    QList<Bill> bills;
    while (q.next()) {
        Bill b;
        b.id = q.int64(0);
        b.date = fromDateText(q.text(1));
        b.number = int(q.int64(2));
        b.roomId = q.isNull(3) ? 0 : q.int64(3);
        b.roomName = q.text(4);
        b.tableId = q.isNull(5) ? 0 : q.int64(5);
        b.tableName = q.text(6);
        b.customerId = q.isNull(7) ? 0 : q.int64(7);
        b.customerName = q.text(8);
        b.totalA = q.int64(9);
        b.totalB = q.int64(10);
        b.paidNowA = q.int64(11);
        b.paidNowB = q.int64(12);
        b.note = q.text(13);
        b.cancelled = q.int64(14) != 0;
        b.cancelReason = q.text(15);
        b.createdBy = q.text(16);
        b.paidLaterA = q.int64(17);
        b.paidLaterB = q.int64(18);
        bills << b;
    }
    for (Bill &b : bills) {
        Query lines(m_db, QStringLiteral("SELECT id, dish_id, description, quantity, price_a, price_b FROM bill_lines "
                                         "WHERE bill_id = :bill ORDER BY position, id"));
        lines.bind(QStringLiteral(":bill"), b.id);
        lines.exec();
        while (lines.next()) {
            BillLine line;
            line.id = lines.int64(0);
            line.dishId = lines.isNull(1) ? 0 : lines.int64(1);
            line.description = lines.text(2);
            line.quantity = lines.int64(3);
            line.priceA = lines.int64(4);
            line.priceB = lines.int64(5);
            b.lines << line;
        }
    }
    return bills;
}

QList<Bill> BillService::bills(const QDate &date) const
{
    return read(QStringLiteral("b.business_date = :date"), 0, date);
}

QList<Bill> BillService::customerBills(qint64 customerId, bool unpaidOnly, bool includeCancelled) const
{
    const QList<Bill> all = read(includeCancelled ? QStringLiteral("b.customer_id = :id")
                                                  : QStringLiteral("b.customer_id = :id AND b.cancelled = 0"),
                                 customerId, QDate());
    if (!unpaidOnly)
        return all;
    QList<Bill> unpaid;
    for (const Bill &b : all) {
        if (!b.cancelled && !b.due().settled)
            unpaid << b;
    }
    return unpaid;
}

Bill BillService::bill(qint64 id) const
{
    const QList<Bill> found = read(QStringLiteral("b.id = :id"), id, QDate());
    if (found.isEmpty())
        throw Error(T("bills.no_such_bill"));
    return found.first();
}

int BillService::nextNumber(const QDate &date) const
{
    Query q(m_db, QStringLiteral("SELECT COALESCE(MAX(number), 0) + 1 FROM bills WHERE business_date = :date"));
    q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    q.next();
    return int(q.int64(0));
}

BillLine BillService::dishLine(qint64 dishId, qint64 quantity) const
{
    const Dish dish = m_menu.dish(dishId);
    BillLine line;
    line.dishId = dish.id;
    line.description = dish.name;
    line.quantity = quantity;
    line.priceA = dish.price;
    line.priceB = m_currencies.second().isValid() ? dish.priceB : 0;
    return line;
}

QString BillService::whyLocked(const QDate &date) const
{
    const QDate today = localToday(m_clock);
    if (!date.isValid())
        return T("bills.choose_date");
    if (date > today)
        return T("bills.future");
    if (date != today && !m_account.may(QStringLiteral("earlier_days")))
        return T("bills.clerk_today_only");
    if (m_sales.isSheetDay(date))
        return T("sales.sheet_day_has_no_bills").arg(toDateText(date));
    const QDate closed = m_stock.closedThrough();
    if (closed.isValid() && date <= closed)
        return T("bills.closed").arg(toDateText(closed));
    return QString();
}

bool BillService::canChangePrices() const
{
    return m_account.may(QStringLiteral("change_prices"));
}

qint64 BillService::save(const BillInput &input)
{
    const bool isNew = input.id == 0;
    Bill old;
    if (!isNew) {
        old = bill(input.id);
        if (old.cancelled)
            throw Error(T("bills.cancelled_cant_change"));
    }
    const QDate date = isNew ? input.date : old.date;
    const QString locked = whyLocked(date);
    if (!locked.isEmpty())
        throw Error(locked);
    const Currency home = m_currencies.home();
    const Currency second = m_currencies.second();

    // The lines.
    if (input.lines.isEmpty())
        throw Error(T("bills.no_lines"));
    QList<BillLine> lines;
    qint64 totalA = 0, totalB = 0;
    for (BillLine line : input.lines) {
        if (line.priceA < 0 || line.priceB < 0)
            throw Error(T("bills.price_below_zero"));
        if (!second.isValid() && line.priceB != 0)
            throw Error(T("bills.no_second_currency"));
        if (line.isExtra()) {
            line.description = line.description.simplified();
            if (line.description.isEmpty())
                throw Error(T("bills.describe_extra"));
            if (line.description.size() > 200)
                throw Error(T("bills.description_too_long"));
        } else {
            const Dish dish = m_menu.dish(line.dishId);
            bool wasOnBill = false, keptPrices = false;
            for (const BillLine &before : old.lines) {
                if (before.dishId == line.dishId) {
                    wasOnBill = true;
                    keptPrices = keptPrices || (before.priceA == line.priceA && before.priceB == line.priceB);
                }
            }
            if (!wasOnBill && !dish.active)
                throw Error(T("bills.dish_inactive").arg(dish.name));
            line.description = dish.name;
            // FR-B1: clerks charge the menu prices.
            const bool menuPrices = line.priceA == dish.price && line.priceB == (second.isValid() ? dish.priceB : 0);
            if (!canChangePrices() && !menuPrices && !keptPrices)
                throw Error(T("bills.clerk_prices").arg(dish.name));
        }
        if (line.quantity < 1)
            throw Error(T("bills.quantity_at_least_one").arg(line.description));
        totalA = checkedAdd(totalA, line.amountA());
        totalB = checkedAdd(totalB, line.amountB());
        lines << line;
    }

    // What was paid with it (FR-M3).
    if (input.paidNowA < 0 || input.paidNowB < 0)
        throw Error(T("bills.paid_below_zero"));
    if (input.paidNowB > 0 && !second.isValid())
        throw Error(T("bills.no_second_currency"));
    if (input.paidNowA > 0 && totalA == 0)
        throw Error(T("bills.no_total_in").arg(home.code));
    if (input.paidNowB > 0 && totalB == 0)
        throw Error(T("bills.no_total_in").arg(second.code));
    const BillDue due = billDue(totalA, totalB, input.paidNowA, input.paidNowB);
    if (due.overpaid)
        throw Error(T("bills.paid_too_much"));

    // Where, and who.
    qint64 roomId = input.roomId;
    const qint64 tableId = input.tableId;
    if (tableId != 0) {
        const DiningTable table = m_rooms.table(tableId);
        if (roomId == 0)
            roomId = table.roomId;
        if (table.roomId != roomId)
            throw Error(T("bills.table_not_in_room"));
        if (!table.active && tableId != old.tableId)
            throw Error(T("bills.table_inactive").arg(table.name));
    }
    if (roomId != 0) {
        const Room room = m_rooms.room(roomId);
        if (!room.active && roomId != old.roomId)
            throw Error(T("bills.room_inactive").arg(room.name));
    }
    if (input.customerId != 0) {
        Query q(m_db, QStringLiteral("SELECT name, active FROM customers WHERE id = :id"));
        q.bind(QStringLiteral(":id"), input.customerId);
        q.exec();
        if (!q.next())
            throw Error(T("bills.no_such_customer"));
        if (q.int64(1) == 0 && input.customerId != old.customerId)
            throw Error(T("bills.customer_inactive").arg(q.text(0)));
    }
    // FR-B4: someone has to owe what isn't paid.
    if (!due.settled && input.customerId == 0)
        throw Error(T("bills.unpaid_needs_customer"));
    const QString note = input.note.simplified();
    if (note.size() > 500)
        throw Error(T("bills.note_too_long"));

    const QString now = toIsoUtc(m_clock.nowUtc());
    Transaction transaction(m_db);
    qint64 id = input.id;
    int number = old.number;
    if (isNew) {
        number = nextNumber(date);
        Query q(m_db, QStringLiteral("INSERT INTO bills (business_date, number, room_id, table_id, customer_id, total_a, "
                                     "total_b, paid_a, paid_b, note, created_by, created_at, updated_at) VALUES (:date, "
                                     ":number, :room, :table, :customer, :totalA, :totalB, :paidA, :paidB, :note, :user, "
                                     ":created, :updated)"));
        q.bind(QStringLiteral(":date"), toDateText(date));
        q.bind(QStringLiteral(":number"), number);
        q.bind(QStringLiteral(":room"), idOrNull(roomId));
        q.bind(QStringLiteral(":table"), idOrNull(tableId));
        q.bind(QStringLiteral(":customer"), idOrNull(input.customerId));
        q.bind(QStringLiteral(":totalA"), totalA);
        q.bind(QStringLiteral(":totalB"), totalB);
        q.bind(QStringLiteral(":paidA"), input.paidNowA);
        q.bind(QStringLiteral(":paidB"), input.paidNowB);
        q.bind(QStringLiteral(":note"), note);
        q.bind(QStringLiteral(":user"), m_account.username());
        q.bind(QStringLiteral(":created"), now);
        q.bind(QStringLiteral(":updated"), now);
        q.exec();
        id = q.lastInsertId();
    } else {
        Query q(m_db, QStringLiteral("UPDATE bills SET room_id = :room, table_id = :table, customer_id = :customer, "
                                     "total_a = :totalA, total_b = :totalB, paid_a = :paidA, paid_b = :paidB, note = :note, "
                                     "updated_at = :now WHERE id = :id"));
        q.bind(QStringLiteral(":room"), idOrNull(roomId));
        q.bind(QStringLiteral(":table"), idOrNull(tableId));
        q.bind(QStringLiteral(":customer"), idOrNull(input.customerId));
        q.bind(QStringLiteral(":totalA"), totalA);
        q.bind(QStringLiteral(":totalB"), totalB);
        q.bind(QStringLiteral(":paidA"), input.paidNowA);
        q.bind(QStringLiteral(":paidB"), input.paidNowB);
        q.bind(QStringLiteral(":note"), note);
        q.bind(QStringLiteral(":now"), now);
        q.bind(QStringLiteral(":id"), id);
        q.exec();
        Query remove(m_db, QStringLiteral("DELETE FROM bill_lines WHERE bill_id = :id"));
        remove.bind(QStringLiteral(":id"), id);
        remove.exec();
        // What customer payments paid on it is worked out again below.
        deleteAllocations(id);
    }
    int position = 0;
    for (const BillLine &line : lines) {
        Query q(m_db, QStringLiteral("INSERT INTO bill_lines (bill_id, position, dish_id, description, quantity, price_a, "
                                     "price_b, amount_a, amount_b) VALUES (:bill, :position, :dish, :description, "
                                     ":quantity, :priceA, :priceB, :amountA, :amountB)"));
        q.bind(QStringLiteral(":bill"), id);
        q.bind(QStringLiteral(":position"), ++position);
        q.bind(QStringLiteral(":dish"), idOrNull(line.dishId));
        q.bind(QStringLiteral(":description"), line.description);
        q.bind(QStringLiteral(":quantity"), line.quantity);
        q.bind(QStringLiteral(":priceA"), line.priceA);
        q.bind(QStringLiteral(":priceB"), line.priceB);
        q.bind(QStringLiteral(":amountA"), line.amountA());
        q.bind(QStringLiteral(":amountB"), line.amountB());
        q.exec();
    }

    // FR-B2: the day's sales and stock follow its bills.
    updateSales(date);
    if (input.customerId != 0)
        settle(input.customerId);
    if (old.customerId != 0 && old.customerId != input.customerId)
        settle(old.customerId);

    QString total = formatMoney(totalA, home, MoneyLabel::Code);
    QString paid = formatMoney(input.paidNowA, home, MoneyLabel::Code);
    if (second.isValid()) {
        total += QStringLiteral(" | ") + formatMoney(totalB, second, MoneyLabel::Code);
        paid += QStringLiteral(" | ") + formatMoney(input.paidNowB, second, MoneyLabel::Code);
    }
    m_audit.record(audit::BillSaved,
                   QStringLiteral("Bill %1 of %2 %3: %4 lines, total %5, paid with it %6.")
                       .arg(number)
                       .arg(toDateText(date), isNew ? QStringLiteral("entered") : QStringLiteral("changed"))
                       .arg(lines.size())
                       .arg(total, paid),
                   QStringLiteral("bill"), id);
    transaction.commit();
    return id;
}

void BillService::cancel(qint64 id, const QString &reason)
{
    const Bill b = bill(id);
    if (b.cancelled)
        throw Error(T("bills.already_cancelled"));
    const QString locked = whyLocked(b.date);
    if (!locked.isEmpty())
        throw Error(locked);
    const QString why = reason.simplified();
    if (why.isEmpty())
        throw Error(T("bills.cancel_reason"));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE bills SET cancelled = 1, cancel_reason = :reason, updated_at = :now WHERE id = :id"));
    q.bind(QStringLiteral(":reason"), why.left(500));
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    deleteAllocations(id);
    updateSales(b.date);
    if (b.customerId != 0)
        settle(b.customerId);
    m_audit.record(audit::BillCancelled,
                   QStringLiteral("Bill %1 of %2 cancelled: %3").arg(b.number).arg(toDateText(b.date), why),
                   QStringLiteral("bill"), id);
    transaction.commit();
}

void BillService::deleteAllocations(qint64 billId)
{
    Query q(m_db, QStringLiteral("DELETE FROM customer_allocations WHERE bill_id = :id"));
    q.bind(QStringLiteral(":id"), billId);
    q.exec();
}

void BillService::settle(qint64 customerId)
{
    struct Unused
    {
        qint64 paymentId;
        qint64 a;
        qint64 b;
    };
    Query q(m_db, QStringLiteral("SELECT p.id, p.amount_a - COALESCE((SELECT SUM(a.amount_a) FROM customer_allocations a "
                                 "WHERE a.payment_id = p.id), 0), p.amount_b - COALESCE((SELECT SUM(a.amount_b) FROM "
                                 "customer_allocations a WHERE a.payment_id = p.id), 0) FROM customer_payments p "
                                 "WHERE p.customer_id = :id AND p.voided = 0 ORDER BY p.payment_date, p.id"));
    q.bind(QStringLiteral(":id"), customerId);
    q.exec();
    QList<Unused> unused;
    while (q.next()) {
        Unused u;
        u.paymentId = q.int64(0);
        u.a = q.int64(1);
        u.b = q.int64(2);
        if (u.a > 0 || u.b > 0)
            unused << u;
    }
    if (unused.isEmpty())
        return;

    const QString now = toIsoUtc(m_clock.nowUtc());
    Transaction transaction(m_db);
    for (Bill b : customerBills(customerId, true)) {
        for (Unused &u : unused) {
            if (u.a == 0 && u.b == 0)
                continue;
            qint64 takeA = 0, takeB = 0;
            payTowards(b.totalA, b.totalB, b.paidA(), b.paidB(), u.a, u.b, &takeA, &takeB);
            if (takeA == 0 && takeB == 0)
                continue;
            Query insert(m_db, QStringLiteral("INSERT INTO customer_allocations (payment_id, bill_id, amount_a, amount_b, "
                                              "created_at) VALUES (:payment, :bill, :a, :b, :now)"));
            insert.bind(QStringLiteral(":payment"), u.paymentId);
            insert.bind(QStringLiteral(":bill"), b.id);
            insert.bind(QStringLiteral(":a"), takeA);
            insert.bind(QStringLiteral(":b"), takeB);
            insert.bind(QStringLiteral(":now"), now);
            insert.exec();
            u.a -= takeA;
            u.b -= takeB;
            b.paidLaterA += takeA;
            b.paidLaterB += takeB;
            if (b.due().settled)
                break;
        }
    }
    transaction.commit();
}

} // namespace rm
