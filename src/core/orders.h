#ifndef RM_ORDERS_H
#define RM_ORDERS_H

#include "units.h"

#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QString>
#include <QStringList>

namespace rm {

class AuditLog;
class Clock;
class CurrencyService;
class Database;
class Settings;
class StockService;
class SupplierService;

enum class OrderStatus { Draft, Sent, PartlyReceived, Received, Cancelled };

// Packs are in thousandths, so 2.5 cases is 2500. Prices are per pack in the order's currency.
struct OrderLine
{
    qint64 id = 0;
    qint64 itemId = 0;
    QString description;
    QString code;
    QString pack;
    qint64 packSize = 0;
    qint64 ingredientId = 0;
    QString ingredientName;
    Unit unit;
    qint64 packs = 0;
    qint64 price = 0;
    qint64 received = 0;

    qint64 outstanding() const { return packs > received ? packs - received : 0; }
    qint64 amount() const;
};

// A purchase order (FR-P3).
struct PurchaseOrder
{
    qint64 id = 0;
    qint64 supplierId = 0;
    QString supplierName;
    QDate orderDate;
    QDate expectedDate; // invalid = not given
    QString currency;
    OrderStatus status = OrderStatus::Draft;
    QString note;
    QList<OrderLine> lines;

    QString number() const;
    qint64 total() const;
    bool isOpen() const { return status == OrderStatus::Sent || status == OrderStatus::PartlyReceived; }
};

class OrderService
{
    Q_DECLARE_TR_FUNCTIONS(OrderService)

public:
    OrderService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies,
                 SupplierService &suppliers, StockService &stock, const Clock &clock);

    // A new draft. Returns its id.
    qint64 create(const PurchaseOrder &order);
    // Replaces a draft's details and lines.
    void update(const PurchaseOrder &order);

    PurchaseOrder get(qint64 id) const;
    // Newest first. supplierId 0 means all suppliers.
    QList<PurchaseOrder> list(qint64 supplierId = 0, bool openOnly = false) const;

    // Draft to sent: the order's lines are then fixed.
    void markSent(qint64 id);
    // Whatever hasn't been delivered won't be. A received order can't be cancelled.
    void cancel(qint64 id);
    // Only drafts can be deleted (section 10).
    void removeDraft(qint64 id);

    // FR-I6 (Should): a draft order to each preferred supplier for the low-stock ingredients, in whole packs.
    struct FromLowStock
    {
        QList<qint64> orders;
        QStringList skipped; // ingredients with no preferred supplier, or none of its items
    };
    FromLowStock createFromLowStock();

    // The order as an HTML page for printing or PDF. All text is escaped.
    QString html(qint64 id) const;

    // For deliveries: adds packs received (negative when a delivery is reversed) and updates the order's status.
    // Runs inside the caller's transaction.
    void addReceived(qint64 orderLineId, qint64 packs);

    static QString statusText(OrderStatus status);
    static QString number(qint64 id);

private:
    void check(PurchaseOrder *order) const;
    void writeLines(const PurchaseOrder &order);
    void setStatus(qint64 id, OrderStatus status);

    Database &m_db;
    AuditLog &m_audit;
    Settings &m_settings;
    CurrencyService &m_currencies;
    SupplierService &m_suppliers;
    StockService &m_stock;
    const Clock &m_clock;
};

} // namespace rm

#endif
