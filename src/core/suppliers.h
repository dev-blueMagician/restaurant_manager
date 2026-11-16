#ifndef RM_SUPPLIERS_H
#define RM_SUPPLIERS_H

#include "units.h"

#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class CurrencyService;
class Database;
class IngredientService;

// A supplier (FR-P1).
struct Supplier
{
    qint64 id = 0;
    QString name;
    QString contact;
    QString phone;
    QString email;
    QString address;
    QString taxNumber;
    QString currency;      // the default currency of its invoices
    int paymentTerms = 30; // days from the invoice date
    int rating = 0;        // 1 to 5, or 0 for none
    QString notes;
    bool active = true;
};

// One thing a supplier sells (FR-P2): an ingredient in a pack of a given size, with the last price paid or
// quoted per pack.
struct SupplierItem
{
    qint64 id = 0;
    qint64 supplierId = 0;
    QString supplierName;
    qint64 ingredientId = 0;
    QString ingredientName;
    Unit unit;            // the ingredient's display unit
    QString code;         // the supplier's own code
    QString name;         // the supplier's own name
    QString pack;         // "Case 6 x 1 L"
    qint64 packSize = 0;  // in thousandths of the ingredient's base unit
    bool hasPrice = false;
    qint64 lastPrice = 0; // per pack, in minor units of lastCurrency
    QString lastCurrency;
    qint64 lastPriceHome = 0; // per pack, in home minor units, at the rate of the time
    QDate lastPriceDate;
    bool active = true;

    // "Chicken thigh, Case 10 kg (CT10)"
    QString description() const;
    // The last price of one display unit in the home currency. 0 if there is no price.
    qint64 homePricePerUnit() const;
};

class SupplierService
{
    Q_DECLARE_TR_FUNCTIONS(SupplierService)

public:
    SupplierService(Database &db, AuditLog &audit, CurrencyService &currencies, IngredientService &ingredients,
                    const Clock &clock);

    // --- Suppliers ---

    // Sorted by name.
    QList<Supplier> list(bool includeInactive = false) const;
    Supplier get(qint64 id) const;
    qint64 create(const Supplier &supplier);
    void update(const Supplier &supplier);
    void setActive(qint64 id, bool active);
    // A supplier with catalogue items, orders or deliveries is deactivated, never deleted.
    bool isUsed(qint64 id) const;
    void remove(qint64 id);

    // --- Catalogue (FR-P2) ---

    QList<SupplierItem> items(qint64 supplierId, bool includeInactive = false) const;
    QList<SupplierItem> itemsForIngredient(qint64 ingredientId, bool includeInactive = false) const;
    SupplierItem item(qint64 id) const;

    // An item may carry a quoted price (hasPrice, lastPrice, lastCurrency). Deliveries replace it with the price
    // actually paid. A foreign-currency price needs an exchange rate for today or earlier.
    qint64 addItem(const SupplierItem &item);
    void updateItem(const SupplierItem &item);
    void setItemActive(qint64 id, bool active);
    bool isItemUsed(qint64 id) const;
    void removeItem(qint64 id);

    // The price comparison (FR-P2): the active items for an ingredient that have a price, cheapest per unit first.
    QList<SupplierItem> compare(qint64 ingredientId) const;

private:
    void check(Supplier *supplier) const;
    void checkItem(SupplierItem *item, const SupplierItem *old) const;
    QList<SupplierItem> readItems(const QString &where, qint64 id, bool includeInactive) const;

    Database &m_db;
    AuditLog &m_audit;
    CurrencyService &m_currencies;
    IngredientService &m_ingredients;
    const Clock &m_clock;
};

} // namespace rm

#endif
