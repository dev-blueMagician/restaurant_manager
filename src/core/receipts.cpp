#include "receipts.h"

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "ingredients.h"
#include "orders.h"
#include "payments.h"
#include "settings.h"
#include "stock.h"
#include "suppliers.h"

#include <QMap>
#include <QSet>

namespace rm {

namespace {

const char kSelectReceipt[] =
    "SELECT r.id, r.supplier_id, s.name, coalesce(r.order_id, 0), r.receipt_date, r.invoice_number, r.invoice_date, "
    "r.due_date, r.currency, r.rate, r.subtotal, r.discount, r.charges, r.total, r.total_home, r.note, r.status, "
    "coalesce(r.reversed_at, ''), coalesce(r.reversal_reason, ''), "
    "coalesce((SELECT sum(x.credit) FROM supplier_returns x JOIN receipt_lines l ON l.id = x.receipt_line_id "
    "          WHERE l.receipt_id = r.id AND x.status = 'posted'), 0) "
    "FROM receipts r JOIN suppliers s ON s.id = r.supplier_id ";

Receipt readReceipt(const Query &q)
{
    Receipt r;
    r.id = q.int64(0);
    r.supplierId = q.int64(1);
    r.supplierName = q.text(2);
    r.orderId = q.int64(3);
    r.date = fromDateText(q.text(4));
    r.invoiceNumber = q.text(5);
    r.invoiceDate = fromDateText(q.text(6));
    r.dueDate = fromDateText(q.text(7));
    r.currency = q.text(8);
    r.rate = q.int64(9);
    r.subtotal = q.int64(10);
    r.discount = q.int64(11);
    r.charges = q.int64(12);
    r.total = q.int64(13);
    r.totalHome = q.int64(14);
    r.note = q.text(15);
    r.reversed = q.text(16) == QLatin1String("reversed");
    r.reversedAt = fromIsoUtc(q.text(17));
    r.reversalReason = q.text(18);
    r.credited = q.int64(19);
    return r;
}

const char kSelectReturn[] =
    "SELECT x.id, x.receipt_line_id, l.receipt_id, r.supplier_id, s.name, l.ingredient_id, i.name, i.base_unit, "
    "i.display_unit, x.return_date, x.quantity, x.credit, x.credit_home, r.currency, x.reason, x.status "
    "FROM supplier_returns x JOIN receipt_lines l ON l.id = x.receipt_line_id JOIN receipts r ON r.id = l.receipt_id "
    "JOIN suppliers s ON s.id = r.supplier_id JOIN ingredients i ON i.id = l.ingredient_id ";

SupplierReturn readReturn(const Query &q)
{
    SupplierReturn x;
    x.id = q.int64(0);
    x.receiptLineId = q.int64(1);
    x.receiptId = q.int64(2);
    x.supplierId = q.int64(3);
    x.supplierName = q.text(4);
    x.ingredientId = q.int64(5);
    x.ingredientName = q.text(6);
    const BaseUnit base = BaseUnit(q.int64(7));
    if (!findUnit(base, q.text(8), &x.unit))
        x.unit = baseUnit(base);
    x.date = fromDateText(q.text(9));
    x.quantity = q.int64(10);
    x.credit = q.int64(11);
    x.creditHome = q.int64(12);
    x.currency = q.text(13);
    x.reason = q.text(14);
    x.reversed = q.text(15) == QLatin1String("reversed");
    return x;
}

} // namespace

QString Receipt::number() const
{
    return ReceiptService::number(id);
}

QString SupplierReturn::number() const
{
    return QStringLiteral("RT-%1").arg(id, 5, 10, QLatin1Char('0'));
}

QString ReceiptService::number(qint64 id)
{
    return QStringLiteral("GR-%1").arg(id, 5, 10, QLatin1Char('0'));
}

ReceiptService::ReceiptService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies,
                               IngredientService &ingredients, SupplierService &suppliers, OrderService &orders,
                               PaymentService &payments, StockService &stock, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_settings(settings)
    , m_currencies(currencies)
    , m_ingredients(ingredients)
    , m_suppliers(suppliers)
    , m_orders(orders)
    , m_payments(payments)
    , m_stock(stock)
    , m_clock(clock)
{
}

// --- Working out a delivery ---

ReceiptCalc ReceiptService::calculate(const ReceiptInput &in) const
{
    const Supplier supplier = m_suppliers.get(in.supplierId);
    if (!supplier.active)
        throw Error(tr("%1 has been deactivated.").arg(supplier.name));
    if (in.lines.isEmpty())
        throw Error(tr("Add at least one line to the delivery."));
    if (!in.date.isValid())
        throw Error(tr("Enter the date the delivery arrived."));
    if (!in.invoiceDate.isValid())
        throw Error(tr("Enter the invoice date."));
    if (in.discount < 0 || in.charges < 0)
        throw Error(tr("The discount and charges can't be below zero."));

    const Currency home = m_currencies.home();
    const Currency currency = m_currencies.find(in.currency);
    bool currencyActive = false;
    for (const CurrencyInfo &info : m_currencies.list(false))
        currencyActive = currencyActive || info.currency.code == currency.code;
    if (!currency.isValid() || !currencyActive)
        throw Error(tr("Choose an active currency for the delivery."));
    const bool isHome = currency.code == home.code;
    const qint64 rate = isHome ? kRateOne : in.rate;
    if (rate <= 0)
        throw Error(tr("Enter the exchange rate for %1: how many %2 one %1 is worth.").arg(currency.code, home.code));

    PurchaseOrder order;
    if (in.orderId != 0) {
        order = m_orders.get(in.orderId);
        if (order.supplierId != supplier.id)
            throw Error(tr("%1 is an order to another supplier.").arg(order.number()));
        if (!order.isOpen())
            throw Error(tr("%1 is %2, so nothing can be delivered against it.")
                            .arg(order.number(), OrderService::statusText(order.status).toLower()));
    }

    ReceiptCalc calc;
    QList<qint64> amounts;
    QList<SupplierItem> items;
    for (const ReceiptLineInput &line : in.lines) {
        const SupplierItem item = m_suppliers.item(line.itemId);
        if (item.supplierId != supplier.id)
            throw Error(tr("%1 isn't in the catalogue of %2.").arg(item.description(), supplier.name));
        if (!item.active)
            throw Error(tr("%1 has been deactivated in the catalogue.").arg(item.description()));
        if (!m_ingredients.get(item.ingredientId).active)
            throw Error(tr("%1 has been deactivated.").arg(item.ingredientName));
        if (line.packs <= 0)
            throw Error(tr("Enter how many packs of %1 arrived.").arg(item.description()));
        if (line.price < 0)
            throw Error(tr("A price can't be below zero."));
        if (line.orderLineId != 0) {
            bool onOrder = false;
            for (const OrderLine &orderLine : order.lines)
                onOrder = onOrder || (orderLine.id == line.orderLineId && orderLine.itemId == line.itemId);
            if (!onOrder)
                throw Error(tr("%1 isn't on the order this delivery is against.").arg(item.description()));
        }
        ReceiptLineCalc lc;
        lc.quantity = mulDiv(line.packs, item.packSize, powerOf10(kQuantityScale));
        if (lc.quantity <= 0)
            throw Error(tr("The quantity of %1 is too small.").arg(item.description()));
        lc.amount = mulDiv(line.packs, line.price, powerOf10(kQuantityScale));
        calc.subtotal = checkedAdd(calc.subtotal, lc.amount);
        amounts << lc.amount;
        items << item;
        calc.lines << lc;
    }
    if (in.discount > calc.subtotal)
        throw Error(tr("The discount can't be more than the lines add up to."));

    // FR-P4: the discount and charges are spread over the lines by value, so they become part of the cost.
    const QList<qint64> discounts = allocate(in.discount, amounts);
    const QList<qint64> charges = allocate(in.charges, amounts);
    QList<qint64> nets;
    for (int i = 0; i < calc.lines.size(); ++i) {
        ReceiptLineCalc &lc = calc.lines[i];
        lc.discountShare = discounts.at(i);
        lc.chargeShare = charges.at(i);
        lc.net = lc.amount - lc.discountShare + lc.chargeShare;
        nets << lc.net;
    }
    calc.total = calc.subtotal - in.discount + in.charges;
    calc.totalHome = toHome(calc.total, currency, rate, home);
    // The home value is split so the lines add up to exactly the total.
    const QList<qint64> homes = allocate(calc.totalHome, nets);
    for (int i = 0; i < calc.lines.size(); ++i)
        calc.lines[i].costHome = homes.at(i);
    calc.dueDate = in.invoiceDate.addDays(supplier.paymentTerms);

    // FR-P5: compare each price per base unit with this supplier's previous price for the ingredient.
    const int threshold = m_settings.priceAlertBasisPoints();
    for (int i = 0; i < calc.lines.size(); ++i) {
        const SupplierItem &item = items.at(i);
        const ReceiptLineInput &line = in.lines.at(i);
        Query previous(m_db, QStringLiteral("SELECT l.price, l.pack_size, r.currency, r.rate FROM receipt_lines l "
                                            "JOIN receipts r ON r.id = l.receipt_id "
                                            "WHERE r.supplier_id = :supplier AND l.ingredient_id = :ingredient "
                                            "AND r.status = 'posted' AND r.receipt_date <= :date "
                                            "ORDER BY r.receipt_date DESC, r.id DESC, l.id DESC LIMIT 1"));
        previous.bind(QStringLiteral(":supplier"), supplier.id);
        previous.bind(QStringLiteral(":ingredient"), item.ingredientId);
        previous.bind(QStringLiteral(":date"), toDateText(in.date));
        previous.exec();
        if (!previous.next())
            continue;
        const qint64 oldPrice = previous.int64(0);
        const qint64 oldPack = previous.int64(1);
        const QString oldCurrency = previous.text(2);
        const qint64 oldRate = previous.int64(3);
        ReceiptLineCalc &lc = calc.lines[i];
        if (oldCurrency == currency.code) {
            if (oldPrice <= 0)
                continue;
            lc.priceChange = priceChangeBasisPoints(line.price, item.packSize, oldPrice, oldPack);
        } else {
            const qint64 oldHome = toHome(oldPrice, m_currencies.find(oldCurrency), oldRate, home);
            if (oldHome <= 0)
                continue;
            lc.priceChange =
                priceChangeBasisPoints(toHome(line.price, currency, rate, home), item.packSize, oldHome, oldPack);
        }
        lc.hasPriceChange = true;
        lc.alert = qAbs(lc.priceChange) > threshold;
    }
    return calc;
}

// --- Posting and reversing ---

qint64 ReceiptService::post(const ReceiptInput &in, bool saveRate)
{
    const ReceiptCalc calc = calculate(in);
    m_stock.checkDateOpen(in.date);
    const Supplier supplier = m_suppliers.get(in.supplierId);
    const Currency home = m_currencies.home();
    const Currency currency = m_currencies.find(in.currency);
    const bool isHome = currency.code == home.code;
    const qint64 rate = isHome ? kRateOne : in.rate;

    Transaction transaction(m_db);
    if (saveRate && !isHome)
        m_currencies.saveRate(currency.code, in.date, rate);

    Query insert(m_db, QStringLiteral("INSERT INTO receipts (supplier_id, order_id, receipt_date, invoice_number, "
                                      "invoice_date, due_date, currency, rate, subtotal, discount, charges, total, "
                                      "total_home, note, created_at) VALUES (:supplier, :order, :date, :invoice, "
                                      ":invoice_date, :due, :currency, :rate, :subtotal, :discount, :charges, :total, "
                                      ":total_home, :note, :now)"));
    insert.bind(QStringLiteral(":supplier"), supplier.id);
    insert.bind(QStringLiteral(":order"), in.orderId == 0 ? nullInteger() : QVariant(in.orderId));
    insert.bind(QStringLiteral(":date"), toDateText(in.date));
    insert.bind(QStringLiteral(":invoice"), in.invoiceNumber.trimmed().left(60));
    insert.bind(QStringLiteral(":invoice_date"), toDateText(in.invoiceDate));
    insert.bind(QStringLiteral(":due"), toDateText(calc.dueDate));
    insert.bind(QStringLiteral(":currency"), currency.code);
    insert.bind(QStringLiteral(":rate"), rate);
    insert.bind(QStringLiteral(":subtotal"), calc.subtotal);
    insert.bind(QStringLiteral(":discount"), in.discount);
    insert.bind(QStringLiteral(":charges"), in.charges);
    insert.bind(QStringLiteral(":total"), calc.total);
    insert.bind(QStringLiteral(":total_home"), calc.totalHome);
    insert.bind(QStringLiteral(":note"), in.note.trimmed().left(2000));
    insert.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    insert.exec();
    const qint64 id = insert.lastInsertId();

    int alerts = 0;
    for (int i = 0; i < in.lines.size(); ++i) {
        const ReceiptLineInput &line = in.lines.at(i);
        const ReceiptLineCalc &lc = calc.lines.at(i);
        const SupplierItem item = m_suppliers.item(line.itemId);
        Query lineInsert(m_db, QStringLiteral("INSERT INTO receipt_lines (receipt_id, item_id, order_line_id, "
                                              "ingredient_id, packs, pack_size, quantity, price, amount, "
                                              "discount_share, charge_share, net_amount, cost_home, price_change) "
                                              "VALUES (:receipt, :item, :order_line, :ingredient, :packs, :pack_size, "
                                              ":quantity, :price, :amount, :discount, :charge, :net, :cost, :change)"));
        lineInsert.bind(QStringLiteral(":receipt"), id);
        lineInsert.bind(QStringLiteral(":item"), item.id);
        lineInsert.bind(QStringLiteral(":order_line"), line.orderLineId == 0 ? nullInteger() : QVariant(line.orderLineId));
        lineInsert.bind(QStringLiteral(":ingredient"), item.ingredientId);
        lineInsert.bind(QStringLiteral(":packs"), line.packs);
        lineInsert.bind(QStringLiteral(":pack_size"), item.packSize);
        lineInsert.bind(QStringLiteral(":quantity"), lc.quantity);
        lineInsert.bind(QStringLiteral(":price"), line.price);
        lineInsert.bind(QStringLiteral(":amount"), lc.amount);
        lineInsert.bind(QStringLiteral(":discount"), lc.discountShare);
        lineInsert.bind(QStringLiteral(":charge"), lc.chargeShare);
        lineInsert.bind(QStringLiteral(":net"), lc.net);
        lineInsert.bind(QStringLiteral(":cost"), lc.costHome);
        lineInsert.bind(QStringLiteral(":change"), lc.hasPriceChange ? QVariant(lc.priceChange) : nullInteger());
        lineInsert.exec();
        const qint64 lineId = lineInsert.lastInsertId();
        if (lc.alert)
            ++alerts;

        NewMovement m;
        m.ingredientId = item.ingredientId;
        m.date = in.date;
        m.kind = MovementKind::Receipt;
        m.quantity = lc.quantity;
        m.value = lc.costHome;
        m.note = tr("%1 from %2").arg(number(id), supplier.name);
        m.receiptLineId = lineId;
        m_stock.insertMovement(m);

        // The catalogue's last price (FR-P2), unless a later price is already known.
        const SupplierItem current = m_suppliers.item(item.id);
        if (!current.hasPrice || !current.lastPriceDate.isValid() || in.date >= current.lastPriceDate) {
            Query price(m_db, QStringLiteral("UPDATE supplier_items SET last_price = :price, last_currency = :currency, "
                                             "last_price_home = :home, last_price_date = :date WHERE id = :id"));
            price.bind(QStringLiteral(":price"), line.price);
            price.bind(QStringLiteral(":currency"), currency.code);
            price.bind(QStringLiteral(":home"), toHome(line.price, currency, rate, home));
            price.bind(QStringLiteral(":date"), toDateText(in.date));
            price.bind(QStringLiteral(":id"), item.id);
            price.exec();
        }
        if (line.orderLineId != 0)
            m_orders.addReceived(line.orderLineId, line.packs);
    }

    m_audit.record(audit::ReceiptPosted,
                   QStringLiteral("%1 from %2, invoice %3: %4 (%5), %6 lines, %7 price alerts.")
                       .arg(number(id), supplier.name, in.invoiceNumber.trimmed(),
                            formatMoney(calc.total, currency, MoneyLabel::Code),
                            formatMoney(calc.totalHome, home, MoneyLabel::Code))
                       .arg(in.lines.size())
                       .arg(alerts),
                   QStringLiteral("receipt"), id);
    // FR-F2: credit with the supplier is used against later deliveries.
    m_payments.applyCredit(id, in.date);
    transaction.commit();
    return id;
}

bool ReceiptService::canReverse(qint64 id, QString *why) const
{
    const Receipt r = get(id);
    if (r.reversed) {
        *why = tr("%1 has already been reversed.").arg(r.number());
        return false;
    }
    const QDate closed = m_stock.closedThrough();
    if (closed.isValid() && r.date <= closed) {
        *why = tr("Stock is closed up to %1 by a posted stock count, so %2 can't be reversed.")
                   .arg(toDateText(closed), r.number());
        return false;
    }
    QMap<qint64, qint64> byIngredient;
    for (const ReceiptLine &line : r.lines) {
        if (line.returned > 0) {
            *why = tr("Returns have been made against %1. Reverse them first.").arg(r.number());
            return false;
        }
        byIngredient[line.ingredientId] += line.quantity;
    }
    for (auto it = byIngredient.constBegin(); it != byIngredient.constEnd(); ++it) {
        const Ingredient ingredient = m_ingredients.get(it.key());
        if (ingredient.onHand < it.value()) {
            *why = tr("Some of the %1 from %2 has already been used. Enter the corrected delivery first, then reverse "
                      "this one.")
                       .arg(ingredient.name, r.number());
            return false;
        }
    }
    if (m_payments.allocatedTo(id) != 0) {
        *why = tr("A payment has been allocated to %1, so it can't be reversed. Void the payment first.").arg(r.number());
        return false;
    }
    return true;
}

void ReceiptService::reverse(qint64 id, const QString &reason)
{
    if (reason.trimmed().isEmpty())
        throw Error(tr("Give the reason for the reversal."));
    QString why;
    if (!canReverse(id, &why))
        throw Error(why);
    const Receipt r = get(id);

    Transaction transaction(m_db);
    QSet<qint64> items;
    for (const ReceiptLine &line : r.lines) {
        Query movement(m_db, QStringLiteral("SELECT id, quantity, value FROM stock_movements "
                                            "WHERE receipt_line_id = :line AND reverses_id IS NULL "
                                            "AND NOT EXISTS (SELECT 1 FROM stock_movements x WHERE x.reverses_id = "
                                            "stock_movements.id)"));
        movement.bind(QStringLiteral(":line"), line.id);
        movement.exec();
        if (!movement.next())
            throw Error(tr("The stock movement of %1 is missing.").arg(r.number()));
        NewMovement m;
        m.ingredientId = line.ingredientId;
        m.date = r.date;
        m.kind = MovementKind::Receipt;
        m.quantity = -movement.int64(1);
        m.value = -movement.int64(2);
        m.note = tr("Reversal of %1").arg(r.number());
        m.receiptLineId = line.id;
        m.reversesId = movement.int64(0);
        m_stock.insertMovement(m);
        items.insert(line.itemId);
    }
    Query update(m_db, QStringLiteral("UPDATE receipts SET status = 'reversed', reversed_at = :now, "
                                      "reversal_reason = :reason WHERE id = :id"));
    update.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    update.bind(QStringLiteral(":reason"), reason.trimmed().left(500));
    update.bind(QStringLiteral(":id"), id);
    update.exec();
    for (const ReceiptLine &line : r.lines) {
        if (line.orderLineId != 0)
            m_orders.addReceived(line.orderLineId, -line.packs);
    }
    for (qint64 itemId : items)
        refreshLastPrice(itemId);
    m_audit.record(audit::ReceiptReversed, QStringLiteral("%1 from %2 reversed: %3").arg(r.number(), r.supplierName,
                                                                                          reason.trimmed()),
                   QStringLiteral("receipt"), id);
    transaction.commit();
}

void ReceiptService::refreshLastPrice(qint64 itemId)
{
    Query latest(m_db, QStringLiteral("SELECT l.price, r.currency, r.rate, r.receipt_date FROM receipt_lines l "
                                      "JOIN receipts r ON r.id = l.receipt_id WHERE l.item_id = :item "
                                      "AND r.status = 'posted' ORDER BY r.receipt_date DESC, r.id DESC LIMIT 1"));
    latest.bind(QStringLiteral(":item"), itemId);
    latest.exec();
    if (!latest.next())
        return; // nothing delivered any more: keep the price there was
    const Currency currency = m_currencies.find(latest.text(1));
    Query update(m_db, QStringLiteral("UPDATE supplier_items SET last_price = :price, last_currency = :currency, "
                                      "last_price_home = :home, last_price_date = :date WHERE id = :id"));
    update.bind(QStringLiteral(":price"), latest.int64(0));
    update.bind(QStringLiteral(":currency"), currency.code);
    update.bind(QStringLiteral(":home"), toHome(latest.int64(0), currency, latest.int64(2), m_currencies.home()));
    update.bind(QStringLiteral(":date"), latest.text(3));
    update.bind(QStringLiteral(":id"), itemId);
    update.exec();
}

// --- Reading ---

Receipt ReceiptService::get(qint64 id) const
{
    Query q(m_db, QString::fromLatin1(kSelectReceipt) + QStringLiteral("WHERE r.id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(tr("That delivery no longer exists."));
    Receipt r = readReceipt(q);

    Query lines(m_db, QStringLiteral("SELECT l.id, l.item_id, coalesce(l.order_line_id, 0), l.ingredient_id, i.name, "
                                     "i.base_unit, i.display_unit, l.packs, l.pack_size, l.quantity, l.price, l.amount, "
                                     "l.discount_share, l.charge_share, l.net_amount, l.cost_home, "
                                     "l.price_change IS NOT NULL, coalesce(l.price_change, 0), "
                                     "coalesce((SELECT sum(x.quantity) FROM supplier_returns x WHERE x.receipt_line_id = "
                                     "l.id AND x.status = 'posted'), 0), "
                                     "coalesce((SELECT sum(x.credit) FROM supplier_returns x WHERE x.receipt_line_id = "
                                     "l.id AND x.status = 'posted'), 0) "
                                     "FROM receipt_lines l JOIN ingredients i ON i.id = l.ingredient_id "
                                     "WHERE l.receipt_id = :id ORDER BY l.id"));
    lines.bind(QStringLiteral(":id"), id);
    lines.exec();
    while (lines.next()) {
        ReceiptLine line;
        line.id = lines.int64(0);
        line.itemId = lines.int64(1);
        line.orderLineId = lines.int64(2);
        line.ingredientId = lines.int64(3);
        line.ingredientName = lines.text(4);
        const BaseUnit base = BaseUnit(lines.int64(5));
        if (!findUnit(base, lines.text(6), &line.unit))
            line.unit = baseUnit(base);
        line.packs = lines.int64(7);
        line.packSize = lines.int64(8);
        line.quantity = lines.int64(9);
        line.price = lines.int64(10);
        line.amount = lines.int64(11);
        line.discountShare = lines.int64(12);
        line.chargeShare = lines.int64(13);
        line.net = lines.int64(14);
        line.costHome = lines.int64(15);
        line.hasPriceChange = lines.int64(16) != 0;
        line.priceChange = lines.int64(17);
        line.returned = lines.int64(18);
        line.credited = lines.int64(19);
        r.lines << line;
    }
    for (ReceiptLine &line : r.lines)
        line.description = m_suppliers.item(line.itemId).description();
    return r;
}

QList<Receipt> ReceiptService::list(const ReceiptFilter &filter) const
{
    QString sql = QString::fromLatin1(kSelectReceipt) + QStringLiteral("WHERE 1 = 1");
    if (filter.supplierId != 0)
        sql += QStringLiteral(" AND r.supplier_id = :supplier");
    if (filter.from.isValid())
        sql += QStringLiteral(" AND r.receipt_date >= :from");
    if (filter.to.isValid())
        sql += QStringLiteral(" AND r.receipt_date <= :to");
    sql += QStringLiteral(" ORDER BY r.receipt_date DESC, r.id DESC");
    Query q(m_db, sql);
    if (filter.supplierId != 0)
        q.bind(QStringLiteral(":supplier"), filter.supplierId);
    if (filter.from.isValid())
        q.bind(QStringLiteral(":from"), toDateText(filter.from));
    if (filter.to.isValid())
        q.bind(QStringLiteral(":to"), toDateText(filter.to));
    q.exec();
    QList<Receipt> result;
    while (q.next())
        result << readReceipt(q);
    return result;
}

ReceiptLine ReceiptService::line(qint64 lineId, Receipt *receipt) const
{
    const QVariant receiptId =
        scalar(m_db, QStringLiteral("SELECT receipt_id FROM receipt_lines WHERE id = %1").arg(lineId));
    if (!receiptId.isValid())
        throw Error(tr("That delivery line no longer exists."));
    *receipt = get(receiptId.toLongLong());
    for (const ReceiptLine &line : receipt->lines) {
        if (line.id == lineId)
            return line;
    }
    throw Error(tr("That delivery line no longer exists."));
}

// --- Returns ---

qint64 ReceiptService::defaultCredit(qint64 receiptLineId, qint64 quantity) const
{
    Receipt r;
    const ReceiptLine l = line(receiptLineId, &r);
    if (quantity <= 0 || l.quantity <= 0)
        return 0;
    return mulDiv(quantity, l.net, l.quantity);
}

qint64 ReceiptService::postReturn(const ReturnInput &in)
{
    Receipt r;
    const ReceiptLine l = line(in.receiptLineId, &r);
    if (r.reversed)
        throw Error(tr("%1 has been reversed.").arg(r.number()));
    if (in.quantity <= 0)
        throw Error(tr("Enter the quantity returned."));
    const qint64 returnable = l.quantity - l.returned;
    if (in.quantity > returnable)
        throw Error(tr("Only %1 of the %2 from %3 can still be returned.")
                        .arg(formatQuantity(qMax<qint64>(0, returnable), l.unit), l.ingredientName, r.number()));
    const Ingredient ingredient = m_ingredients.get(l.ingredientId);
    if (in.quantity > ingredient.onHand)
        throw Error(tr("Only %1 of %2 is in stock, so %3 can't be returned.")
                        .arg(formatQuantity(qMax<qint64>(0, ingredient.onHand), ingredient.unit()), ingredient.name,
                             formatQuantity(in.quantity, ingredient.unit())));
    if (!in.date.isValid())
        throw Error(tr("Enter the date of the return."));
    if (in.date < r.date)
        throw Error(tr("A return can't be dated before its delivery, %1.").arg(toDateText(r.date)));
    m_stock.checkDateOpen(in.date);
    const QString reason = in.reason.simplified().left(500);
    if (reason.isEmpty())
        throw Error(tr("Give the reason for the return."));
    const qint64 credit = in.credit < 0 ? defaultCredit(l.id, in.quantity) : in.credit;
    if (credit > l.net - l.credited)
        throw Error(tr("The credit can't be more than was paid for this line."));
    const Currency currency = m_currencies.find(r.currency);
    const qint64 creditHome = toHome(credit, currency, r.rate, m_currencies.home());

    Transaction transaction(m_db);
    Query insert(m_db, QStringLiteral("INSERT INTO supplier_returns (receipt_line_id, return_date, quantity, credit, "
                                      "credit_home, reason, created_at) VALUES (:line, :date, :quantity, :credit, "
                                      ":credit_home, :reason, :now)"));
    insert.bind(QStringLiteral(":line"), l.id);
    insert.bind(QStringLiteral(":date"), toDateText(in.date));
    insert.bind(QStringLiteral(":quantity"), in.quantity);
    insert.bind(QStringLiteral(":credit"), credit);
    insert.bind(QStringLiteral(":credit_home"), creditHome);
    insert.bind(QStringLiteral(":reason"), reason);
    insert.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    insert.exec();
    const qint64 id = insert.lastInsertId();

    NewMovement m;
    m.ingredientId = l.ingredientId;
    m.date = in.date;
    m.kind = MovementKind::Return;
    m.quantity = -in.quantity;
    m.value = -StockService::valueOut(ingredient, in.quantity);
    m.note = tr("Return to %1 from %2").arg(r.supplierName, r.number());
    m.returnId = id;
    m_stock.insertMovement(m);

    SupplierReturn x;
    x.id = id;
    m_audit.record(audit::ReturnPosted,
                   QStringLiteral("%1: %2 %3 back to %4 from %5, credit %6. %7")
                       .arg(x.number(), formatQuantity(in.quantity, l.unit), l.ingredientName, r.supplierName,
                            r.number(), formatMoney(credit, currency, MoneyLabel::Code), reason),
                   QStringLiteral("supplier_return"), id);
    // If the delivery was already paid, what the return credits becomes credit with the supplier.
    m_payments.releaseOverpayment(r.id, in.date);
    transaction.commit();
    return id;
}

SupplierReturn ReceiptService::getReturn(qint64 id) const
{
    Query q(m_db, QString::fromLatin1(kSelectReturn) + QStringLiteral("WHERE x.id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(tr("That return no longer exists."));
    return readReturn(q);
}

QList<SupplierReturn> ReceiptService::returns(qint64 supplierId) const
{
    QString sql = QString::fromLatin1(kSelectReturn);
    if (supplierId != 0)
        sql += QStringLiteral("WHERE r.supplier_id = :supplier ");
    sql += QStringLiteral("ORDER BY x.return_date DESC, x.id DESC");
    Query q(m_db, sql);
    if (supplierId != 0)
        q.bind(QStringLiteral(":supplier"), supplierId);
    q.exec();
    QList<SupplierReturn> result;
    while (q.next())
        result << readReturn(q);
    return result;
}

void ReceiptService::reverseReturn(qint64 id)
{
    const SupplierReturn x = getReturn(id);
    if (x.reversed)
        throw Error(tr("%1 has already been reversed.").arg(x.number()));
    const QDate closed = m_stock.closedThrough();
    if (closed.isValid() && x.date <= closed)
        throw Error(tr("Stock is closed up to %1 by a posted stock count, so %2 can't be reversed.")
                        .arg(toDateText(closed), x.number()));

    Transaction transaction(m_db);
    Query movement(m_db, QStringLiteral("SELECT id, quantity, value FROM stock_movements "
                                        "WHERE return_id = :id AND reverses_id IS NULL"));
    movement.bind(QStringLiteral(":id"), id);
    movement.exec();
    if (!movement.next())
        throw Error(tr("The stock movement of %1 is missing.").arg(x.number()));
    NewMovement m;
    m.ingredientId = x.ingredientId;
    m.date = x.date;
    m.kind = MovementKind::Return;
    m.quantity = -movement.int64(1);
    m.value = -movement.int64(2);
    m.note = tr("Reversal of %1").arg(x.number());
    m.returnId = id;
    m.reversesId = movement.int64(0);
    m_stock.insertMovement(m);

    Query update(m_db, QStringLiteral("UPDATE supplier_returns SET status = 'reversed', reversed_at = :now WHERE id = :id"));
    update.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    update.bind(QStringLiteral(":id"), id);
    update.exec();
    m_audit.record(audit::ReturnReversed, QStringLiteral("%1 reversed.").arg(x.number()),
                   QStringLiteral("supplier_return"), id);
    transaction.commit();
}

QList<PriceChange> ReceiptService::priceChanges(const QDate &from, const QDate &to, bool alertsOnly) const
{
    Query q(m_db, QStringLiteral("SELECT r.id, r.receipt_date, s.name, i.name, l.item_id, l.price_change "
                                 "FROM receipt_lines l JOIN receipts r ON r.id = l.receipt_id "
                                 "JOIN suppliers s ON s.id = r.supplier_id JOIN ingredients i ON i.id = l.ingredient_id "
                                 "WHERE r.status = 'posted' AND l.price_change IS NOT NULL "
                                 "AND r.receipt_date >= :from AND r.receipt_date <= :to "
                                 "ORDER BY r.receipt_date DESC, l.id DESC"));
    q.bind(QStringLiteral(":from"), toDateText(from));
    q.bind(QStringLiteral(":to"), toDateText(to));
    q.exec();
    const int threshold = m_settings.priceAlertBasisPoints();
    QList<PriceChange> result;
    QList<qint64> itemIds;
    while (q.next()) {
        PriceChange change;
        change.receiptId = q.int64(0);
        change.date = fromDateText(q.text(1));
        change.supplierName = q.text(2);
        change.ingredientName = q.text(3);
        change.priceChange = q.int64(5);
        if (alertsOnly && qAbs(change.priceChange) <= threshold)
            continue;
        result << change;
        itemIds << q.int64(4);
    }
    for (int i = 0; i < result.size(); ++i)
        result[i].description = m_suppliers.item(itemIds.at(i)).description();
    return result;
}

} // namespace rm
