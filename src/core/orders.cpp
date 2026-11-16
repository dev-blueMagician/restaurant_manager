#include "orders.h"

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "settings.h"
#include "stock.h"
#include "suppliers.h"

#include <QMap>

namespace rm {

namespace {

const char *const kStatusCodes[] = { "draft", "sent", "partly_received", "received", "cancelled" };

OrderStatus statusFromCode(const QString &code)
{
    for (int i = 0; i < 5; ++i) {
        if (code == QLatin1String(kStatusCodes[i]))
            return OrderStatus(i);
    }
    return OrderStatus::Draft;
}

QString esc(const QString &text)
{
    return text.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
}

} // namespace

qint64 OrderLine::amount() const
{
    return mulDiv(packs, price, powerOf10(kQuantityScale));
}

QString PurchaseOrder::number() const
{
    return OrderService::number(id);
}

qint64 PurchaseOrder::total() const
{
    qint64 sum = 0;
    for (const OrderLine &line : lines)
        sum = checkedAdd(sum, line.amount());
    return sum;
}

QString OrderService::number(qint64 id)
{
    return QStringLiteral("PO-%1").arg(id, 5, 10, QLatin1Char('0'));
}

QString OrderService::statusText(OrderStatus status)
{
    switch (status) {
    case OrderStatus::Draft:
        return tr("Draft");
    case OrderStatus::Sent:
        return tr("Sent");
    case OrderStatus::PartlyReceived:
        return tr("Partly received");
    case OrderStatus::Received:
        return tr("Received");
    case OrderStatus::Cancelled:
        return tr("Cancelled");
    }
    return QString();
}

OrderService::OrderService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies,
                           SupplierService &suppliers, StockService &stock, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_settings(settings)
    , m_currencies(currencies)
    , m_suppliers(suppliers)
    , m_stock(stock)
    , m_clock(clock)
{
}

PurchaseOrder OrderService::get(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT o.id, o.supplier_id, s.name, o.order_date, coalesce(o.expected_date, ''), "
                                 "o.currency, o.status, o.note FROM purchase_orders o "
                                 "JOIN suppliers s ON s.id = o.supplier_id WHERE o.id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(tr("That purchase order no longer exists."));
    PurchaseOrder o;
    o.id = q.int64(0);
    o.supplierId = q.int64(1);
    o.supplierName = q.text(2);
    o.orderDate = fromDateText(q.text(3));
    o.expectedDate = fromDateText(q.text(4));
    o.currency = q.text(5);
    o.status = statusFromCode(q.text(6));
    o.note = q.text(7);

    Query lines(m_db, QStringLiteral("SELECT id, item_id, packs, price, received FROM purchase_order_lines "
                                     "WHERE order_id = :id ORDER BY id"));
    lines.bind(QStringLiteral(":id"), id);
    lines.exec();
    while (lines.next()) {
        OrderLine line;
        line.id = lines.int64(0);
        line.itemId = lines.int64(1);
        line.packs = lines.int64(2);
        line.price = lines.int64(3);
        line.received = lines.int64(4);
        const SupplierItem item = m_suppliers.item(line.itemId);
        line.description = item.description();
        line.code = item.code;
        line.pack = item.pack;
        line.packSize = item.packSize;
        line.ingredientId = item.ingredientId;
        line.ingredientName = item.ingredientName;
        line.unit = item.unit;
        o.lines << line;
    }
    return o;
}

QList<PurchaseOrder> OrderService::list(qint64 supplierId, bool openOnly) const
{
    QString sql = QStringLiteral("SELECT id FROM purchase_orders WHERE 1 = 1");
    if (supplierId != 0)
        sql += QStringLiteral(" AND supplier_id = :supplier");
    if (openOnly)
        sql += QStringLiteral(" AND status IN ('sent', 'partly_received')");
    sql += QStringLiteral(" ORDER BY order_date DESC, id DESC");
    Query q(m_db, sql);
    if (supplierId != 0)
        q.bind(QStringLiteral(":supplier"), supplierId);
    q.exec();
    QList<qint64> ids;
    while (q.next())
        ids << q.int64(0);
    QList<PurchaseOrder> result;
    for (qint64 id : ids)
        result << get(id);
    return result;
}

void OrderService::check(PurchaseOrder *o) const
{
    const Supplier supplier = m_suppliers.get(o->supplierId);
    if (!supplier.active)
        throw Error(tr("%1 has been deactivated.").arg(supplier.name));
    o->supplierName = supplier.name;
    o->note = o->note.trimmed().left(2000);
    o->currency = o->currency.trimmed().toUpper();
    if (o->currency.isEmpty())
        o->currency = supplier.currency;
    bool currencyOk = false;
    for (const CurrencyInfo &info : m_currencies.list(false))
        currencyOk = currencyOk || info.currency.code == o->currency;
    if (!currencyOk)
        throw Error(tr("Choose an active currency for the order."));
    if (!o->orderDate.isValid())
        throw Error(tr("Enter the order date."));
    if (o->expectedDate.isValid() && o->expectedDate < o->orderDate)
        throw Error(tr("The expected delivery date can't be before the order date."));
    if (o->lines.isEmpty())
        throw Error(tr("Add at least one item to the order."));
    QList<qint64> seen;
    for (const OrderLine &line : o->lines) {
        const SupplierItem item = m_suppliers.item(line.itemId);
        if (item.supplierId != o->supplierId)
            throw Error(tr("%1 isn't in the catalogue of %2.").arg(item.description(), supplier.name));
        if (!item.active)
            throw Error(tr("%1 has been deactivated in the catalogue.").arg(item.description()));
        if (line.packs <= 0)
            throw Error(tr("Enter how many packs of %1 to order.").arg(item.description()));
        if (line.price < 0)
            throw Error(tr("A price can't be below zero."));
        if (seen.contains(line.itemId))
            throw Error(tr("%1 is on the order twice. Put it on one line.").arg(item.description()));
        seen << line.itemId;
    }
}

void OrderService::writeLines(const PurchaseOrder &o)
{
    Query clear(m_db, QStringLiteral("DELETE FROM purchase_order_lines WHERE order_id = :id"));
    clear.bind(QStringLiteral(":id"), o.id);
    clear.exec();
    for (const OrderLine &line : o.lines) {
        Query q(m_db, QStringLiteral("INSERT INTO purchase_order_lines (order_id, item_id, packs, price) "
                                     "VALUES (:order, :item, :packs, :price)"));
        q.bind(QStringLiteral(":order"), o.id);
        q.bind(QStringLiteral(":item"), line.itemId);
        q.bind(QStringLiteral(":packs"), line.packs);
        q.bind(QStringLiteral(":price"), line.price);
        q.exec();
    }
}

qint64 OrderService::create(const PurchaseOrder &order)
{
    PurchaseOrder o = order;
    check(&o);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO purchase_orders (supplier_id, order_date, expected_date, currency, note, "
                                 "created_at) VALUES (:supplier, :date, :expected, :currency, :note, :now)"));
    q.bind(QStringLiteral(":supplier"), o.supplierId);
    q.bind(QStringLiteral(":date"), toDateText(o.orderDate));
    q.bind(QStringLiteral(":expected"), o.expectedDate.isValid() ? QVariant(toDateText(o.expectedDate)) : nullText());
    q.bind(QStringLiteral(":currency"), o.currency);
    q.bind(QStringLiteral(":note"), o.note);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.exec();
    o.id = q.lastInsertId();
    writeLines(o);
    m_audit.record(audit::OrderCreated,
                   QStringLiteral("%1 to %2, %3 lines.").arg(o.number(), o.supplierName).arg(o.lines.size()),
                   QStringLiteral("purchase_order"), o.id);
    transaction.commit();
    return o.id;
}

void OrderService::update(const PurchaseOrder &order)
{
    const PurchaseOrder old = get(order.id);
    if (old.status != OrderStatus::Draft)
        throw Error(tr("%1 has been sent, so it can't be changed.").arg(old.number()));
    PurchaseOrder o = order;
    check(&o);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE purchase_orders SET supplier_id = :supplier, order_date = :date, "
                                 "expected_date = :expected, currency = :currency, note = :note WHERE id = :id"));
    q.bind(QStringLiteral(":supplier"), o.supplierId);
    q.bind(QStringLiteral(":date"), toDateText(o.orderDate));
    q.bind(QStringLiteral(":expected"), o.expectedDate.isValid() ? QVariant(toDateText(o.expectedDate)) : nullText());
    q.bind(QStringLiteral(":currency"), o.currency);
    q.bind(QStringLiteral(":note"), o.note);
    q.bind(QStringLiteral(":id"), o.id);
    q.exec();
    writeLines(o);
    m_audit.record(audit::OrderChanged, QStringLiteral("%1 changed.").arg(o.number()), QStringLiteral("purchase_order"),
                   o.id);
    transaction.commit();
}

void OrderService::setStatus(qint64 id, OrderStatus status)
{
    Query q(m_db, QStringLiteral("UPDATE purchase_orders SET status = :status WHERE id = :id"));
    q.bind(QStringLiteral(":status"), QString::fromLatin1(kStatusCodes[int(status)]));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
}

void OrderService::markSent(qint64 id)
{
    const PurchaseOrder o = get(id);
    if (o.status != OrderStatus::Draft)
        throw Error(tr("%1 isn't a draft.").arg(o.number()));
    if (o.lines.isEmpty())
        throw Error(tr("Add at least one item to the order."));
    Transaction transaction(m_db);
    setStatus(id, OrderStatus::Sent);
    m_audit.record(audit::OrderChanged, QStringLiteral("%1 sent to %2.").arg(o.number(), o.supplierName),
                   QStringLiteral("purchase_order"), id);
    transaction.commit();
}

void OrderService::cancel(qint64 id)
{
    const PurchaseOrder o = get(id);
    if (o.status == OrderStatus::Cancelled)
        return;
    if (o.status == OrderStatus::Received)
        throw Error(tr("%1 has been delivered in full, so it can't be cancelled.").arg(o.number()));
    Transaction transaction(m_db);
    setStatus(id, OrderStatus::Cancelled);
    m_audit.record(audit::OrderChanged, QStringLiteral("%1 cancelled.").arg(o.number()), QStringLiteral("purchase_order"),
                   id);
    transaction.commit();
}

void OrderService::removeDraft(qint64 id)
{
    const PurchaseOrder o = get(id);
    if (o.status != OrderStatus::Draft)
        throw Error(tr("Only a draft order can be deleted. Cancel %1 instead.").arg(o.number()));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("DELETE FROM purchase_orders WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::OrderChanged, QStringLiteral("Draft %1 deleted.").arg(o.number()),
                   QStringLiteral("purchase_order"), id);
    transaction.commit();
}

void OrderService::addReceived(qint64 orderLineId, qint64 packs)
{
    Query find(m_db, QStringLiteral("SELECT order_id, received FROM purchase_order_lines WHERE id = :id"));
    find.bind(QStringLiteral(":id"), orderLineId);
    find.exec();
    if (!find.next())
        throw Error(tr("That order line no longer exists."));
    const qint64 orderId = find.int64(0);
    const qint64 received = qMax<qint64>(0, checkedAdd(find.int64(1), packs));

    Query update(m_db, QStringLiteral("UPDATE purchase_order_lines SET received = :received WHERE id = :id"));
    update.bind(QStringLiteral(":received"), received);
    update.bind(QStringLiteral(":id"), orderLineId);
    update.exec();

    const PurchaseOrder o = get(orderId);
    if (o.status == OrderStatus::Cancelled || o.status == OrderStatus::Draft)
        return;
    bool all = true, any = false;
    for (const OrderLine &line : o.lines) {
        all = all && line.received >= line.packs;
        any = any || line.received > 0;
    }
    const OrderStatus next = all ? OrderStatus::Received : (any ? OrderStatus::PartlyReceived : OrderStatus::Sent);
    if (next != o.status)
        setStatus(orderId, next);
}

OrderService::FromLowStock OrderService::createFromLowStock()
{
    FromLowStock result;
    QMap<qint64, PurchaseOrder> bySupplier;
    for (const StockService::LowStock &low : m_stock.lowStock()) {
        const Ingredient &ingredient = low.ingredient;
        if (ingredient.supplierId == 0) {
            result.skipped << ingredient.name;
            continue;
        }
        const Supplier supplier = m_suppliers.get(ingredient.supplierId);
        SupplierItem chosen;
        for (const SupplierItem &item : m_suppliers.itemsForIngredient(ingredient.id)) {
            if (item.supplierId != supplier.id)
                continue;
            // Prefer an item with a price in the supplier's own currency.
            if (chosen.id == 0 || (!(chosen.hasPrice && chosen.lastCurrency == supplier.currency) && item.hasPrice
                                   && item.lastCurrency == supplier.currency))
                chosen = item;
        }
        if (!supplier.active || chosen.id == 0) {
            result.skipped << ingredient.name;
            continue;
        }
        PurchaseOrder &order = bySupplier[supplier.id];
        if (order.supplierId == 0) {
            order.supplierId = supplier.id;
            order.currency = supplier.currency;
            order.orderDate = localToday(m_clock);
            order.note = tr("Made from the low-stock list.");
        }
        OrderLine line;
        line.itemId = chosen.id;
        // Whole packs, enough to cover the suggestion.
        const qint64 suggested = qMax<qint64>(low.suggested, 1);
        const qint64 wholePacks = (suggested + chosen.packSize - 1) / chosen.packSize;
        line.packs = checkedMul(wholePacks, powerOf10(kQuantityScale));
        line.price = chosen.hasPrice && chosen.lastCurrency == supplier.currency ? chosen.lastPrice : 0;
        order.lines << line;
    }
    for (const PurchaseOrder &order : bySupplier)
        result.orders << create(order);
    return result;
}

QString OrderService::html(qint64 id) const
{
    const PurchaseOrder o = get(id);
    const Supplier supplier = m_suppliers.get(o.supplierId);
    const Currency currency = m_currencies.find(o.currency);
    QString h;
    h += QStringLiteral("<html><body style=\"font-family: sans-serif; font-size: 10pt;\">");
    h += QStringLiteral("<table width=\"100%\"><tr><td valign=\"top\"><b style=\"font-size: 14pt;\">%1</b><br>%2</td>"
                        "<td valign=\"top\" align=\"right\"><b style=\"font-size: 14pt;\">%3</b><br>%4</td></tr></table>")
             .arg(esc(m_settings.restaurantName()), esc(m_settings.restaurantAddress()), esc(tr("Purchase order")),
                  esc(o.number()));
    h += QStringLiteral("<p><b>%1</b><br>%2").arg(esc(tr("To:")), esc(supplier.name));
    if (!supplier.contact.isEmpty())
        h += QStringLiteral("<br>%1").arg(esc(supplier.contact));
    if (!supplier.address.isEmpty())
        h += QStringLiteral("<br>%1").arg(esc(supplier.address));
    if (!supplier.phone.isEmpty())
        h += QStringLiteral("<br>%1").arg(esc(supplier.phone));
    if (!supplier.email.isEmpty())
        h += QStringLiteral("<br>%1").arg(esc(supplier.email));
    h += QStringLiteral("</p><p>%1 %2").arg(esc(tr("Order date:")), esc(toDateText(o.orderDate)));
    if (o.expectedDate.isValid())
        h += QStringLiteral("<br>%1 %2").arg(esc(tr("Please deliver by:")), esc(toDateText(o.expectedDate)));
    h += QStringLiteral("<br>%1 %2</p>").arg(esc(tr("Currency:")), esc(o.currency));

    h += QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"4\" border=\"1\">"
                        "<tr><th align=\"left\">%1</th><th align=\"left\">%2</th><th align=\"left\">%3</th>"
                        "<th align=\"right\">%4</th><th align=\"right\">%5</th><th align=\"right\">%6</th></tr>")
             .arg(esc(tr("Code")), esc(tr("Item")), esc(tr("Pack")), esc(tr("Packs")), esc(tr("Price per pack")),
                  esc(tr("Amount")));
    for (const OrderLine &line : o.lines) {
        h += QStringLiteral("<tr><td>%1</td><td>%2</td><td>%3</td><td align=\"right\">%4</td>"
                            "<td align=\"right\">%5</td><td align=\"right\">%6</td></tr>")
                 .arg(esc(line.code), esc(line.description), esc(line.pack),
                      esc(formatScaled(line.packs, kQuantityScale, 0)), esc(formatAmount(line.price, currency)),
                      esc(formatAmount(line.amount(), currency)));
    }
    h += QStringLiteral("<tr><td colspan=\"5\" align=\"right\"><b>%1</b></td><td align=\"right\"><b>%2</b></td></tr>"
                        "</table>")
             .arg(esc(tr("Total")), esc(formatMoney(o.total(), currency, MoneyLabel::Code)));
    if (!o.note.isEmpty())
        h += QStringLiteral("<p>%1</p>").arg(esc(o.note));
    h += QStringLiteral("</body></html>");
    return h;
}

} // namespace rm
