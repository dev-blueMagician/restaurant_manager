#ifndef RM_RECEIPTS_H
#define RM_RECEIPTS_H

#include "units.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class CurrencyService;
class Database;
class IngredientService;
class OrderService;
class PaymentService;
class Settings;
class StockService;
class SupplierService;

// --- What the manager enters for a delivery (FR-P4) ---

struct ReceiptLineInput
{
    qint64 itemId = 0;
    qint64 orderLineId = 0; // 0 when not against an order line
    qint64 packs = 0;       // thousandths of a pack
    qint64 price = 0;       // per pack, in the delivery's currency
};

struct ReceiptInput
{
    qint64 supplierId = 0;
    qint64 orderId = 0; // 0 for a direct purchase
    QDate date;         // the business date the stock arrived
    QString invoiceNumber;
    QDate invoiceDate;
    QString currency;
    qint64 rate = 0; // home units per one unit of the currency, 10^-10; kRateOne for the home currency
    qint64 discount = 0;
    qint64 charges = 0; // delivery and other charges, spread over the lines by value
    QString note;
    QList<ReceiptLineInput> lines;
};

// --- What the app works out from it ---

struct ReceiptLineCalc
{
    qint64 quantity = 0; // thousandths of the ingredient's base unit
    qint64 amount = 0;   // packs x price
    qint64 discountShare = 0;
    qint64 chargeShare = 0;
    qint64 net = 0;      // amount - discount share + charge share, what the line costs
    qint64 costHome = 0; // its share of the total in the home currency: the stock value it adds
    bool hasPriceChange = false;
    qint64 priceChange = 0; // basis points against this supplier's previous price for the ingredient
    bool alert = false;     // the change is more than the price alert threshold (FR-P5)
};

struct ReceiptCalc
{
    qint64 subtotal = 0;
    qint64 total = 0; // what is owed, in the delivery's currency
    qint64 totalHome = 0;
    QDate dueDate;
    QList<ReceiptLineCalc> lines;
};

// --- A posted delivery ---

struct ReceiptLine
{
    qint64 id = 0;
    qint64 itemId = 0;
    QString description;
    qint64 orderLineId = 0;
    qint64 ingredientId = 0;
    QString ingredientName;
    Unit unit;
    qint64 packs = 0;
    qint64 packSize = 0;
    qint64 quantity = 0;
    qint64 price = 0;
    qint64 amount = 0;
    qint64 discountShare = 0;
    qint64 chargeShare = 0;
    qint64 net = 0;
    qint64 costHome = 0;
    bool hasPriceChange = false;
    qint64 priceChange = 0;
    qint64 returned = 0; // quantity returned by returns not reversed
    qint64 credited = 0; // their credit
};

struct Receipt
{
    qint64 id = 0;
    qint64 supplierId = 0;
    QString supplierName;
    qint64 orderId = 0;
    QDate date;
    QString invoiceNumber;
    QDate invoiceDate;
    QDate dueDate;
    QString currency;
    qint64 rate = 0;
    qint64 subtotal = 0;
    qint64 discount = 0;
    qint64 charges = 0;
    qint64 total = 0;
    qint64 totalHome = 0;
    QString note;
    bool reversed = false;
    QDateTime reversedAt;
    QString reversalReason;
    qint64 credited = 0; // the credit of returns against it that stand
    QList<ReceiptLine> lines;

    QString number() const;
};

struct ReceiptFilter
{
    qint64 supplierId = 0;
    QDate from;
    QDate to;
};

// --- Returns (FR-P6) ---

struct ReturnInput
{
    qint64 receiptLineId = 0;
    QDate date;
    qint64 quantity = 0; // thousandths of the ingredient's base unit
    qint64 credit = -1;  // in the delivery's currency; -1 means quantity x the price paid
    QString reason;
};

struct SupplierReturn
{
    qint64 id = 0;
    qint64 receiptLineId = 0;
    qint64 receiptId = 0;
    qint64 supplierId = 0;
    QString supplierName;
    qint64 ingredientId = 0;
    QString ingredientName;
    Unit unit;
    QDate date;
    qint64 quantity = 0;
    qint64 credit = 0;
    qint64 creditHome = 0;
    QString currency;
    QString reason;
    bool reversed = false;

    QString number() const;
};

// A price change found on a delivery line (FR-P5).
struct PriceChange
{
    qint64 receiptId = 0;
    QDate date;
    QString supplierName;
    QString ingredientName;
    QString description;
    qint64 priceChange = 0; // basis points
};

// Deliveries, returns and price changes (section 6).
class ReceiptService
{
    Q_DECLARE_TR_FUNCTIONS(ReceiptService)

public:
    ReceiptService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies,
                   IngredientService &ingredients, SupplierService &suppliers, OrderService &orders,
                   PaymentService &payments, StockService &stock, const Clock &clock);

    // Checks a delivery and works out its figures, without saving anything. Throws Error with a message for the
    // manager if something is wrong.
    ReceiptCalc calculate(const ReceiptInput &input) const;

    // Posts a delivery in one step: adds the stock, records what is owed, updates the catalogue's last prices and
    // the order's received quantities (FR-P4). With saveRate, the rate is also saved to the rate list (FR-C6).
    qint64 post(const ReceiptInput &input, bool saveRate = false);

    // FR-P7: reverses a delivery, which stays on record. Refused while returns against it stand, once a payment
    // has been allocated to it, if its date is closed by a stock count, or if some of the stock has been used.
    void reverse(qint64 id, const QString &reason);
    bool canReverse(qint64 id, QString *why) const;

    Receipt get(qint64 id) const;
    // Newest first, without lines.
    QList<Receipt> list(const ReceiptFilter &filter = ReceiptFilter()) const;

    // --- Returns ---

    // Quantity x the price paid per unit, after discount and charges.
    qint64 defaultCredit(qint64 receiptLineId, qint64 quantity) const;
    qint64 postReturn(const ReturnInput &input);
    void reverseReturn(qint64 id);
    SupplierReturn getReturn(qint64 id) const;
    // Newest first.
    QList<SupplierReturn> returns(qint64 supplierId = 0) const;

    // --- Price changes (FR-P5) ---

    // Changes found on posted deliveries in the period. With alertsOnly, only those above the threshold.
    QList<PriceChange> priceChanges(const QDate &from, const QDate &to, bool alertsOnly = true) const;

    static QString number(qint64 id);

private:
    ReceiptLine line(qint64 lineId, Receipt *receipt) const;
    void refreshLastPrice(qint64 itemId);

    Database &m_db;
    AuditLog &m_audit;
    Settings &m_settings;
    CurrencyService &m_currencies;
    IngredientService &m_ingredients;
    SupplierService &m_suppliers;
    OrderService &m_orders;
    PaymentService &m_payments;
    StockService &m_stock;
    const Clock &m_clock;
};

} // namespace rm

#endif
