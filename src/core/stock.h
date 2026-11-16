#ifndef RM_STOCK_H
#define RM_STOCK_H

#include "ingredients.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class Database;
class CurrencyService;
class ListService;

// What caused a stock movement (FR-I3, FR-I4).
enum class MovementKind { Opening, Receipt, Return, Sale, Waste, StaffMeal, KitchenUse, Count };

const char *movementKindCode(MovementKind kind);
bool movementKindFromCode(const QString &code, MovementKind *kind);
QString movementKindName(MovementKind kind);

// One row of the stock ledger. Quantity and value are signed: positive comes in, negative goes out.
struct Movement
{
    qint64 id = 0;
    qint64 ingredientId = 0;
    QString ingredientName;
    Unit unit;
    QDate date;
    MovementKind kind = MovementKind::Opening;
    qint64 quantity = 0;
    qint64 value = 0;
    qint64 reasonId = 0;
    QString reasonName;
    QString note;
    qint64 countId = 0;
    qint64 reversesId = 0; // this movement undoes that one
    qint64 reversedById = 0; // this movement was undone by that one
    QDateTime createdAt;
};

// A movement to write. Used by this service and by the counts, receipts and sales that cause movements.
struct NewMovement
{
    qint64 ingredientId = 0;
    QDate date;
    MovementKind kind = MovementKind::Opening;
    qint64 quantity = 0;
    qint64 value = 0;
    qint64 reasonId = 0;
    QString note;
    qint64 countId = 0;
    qint64 reversesId = 0;
    qint64 receiptLineId = 0; // for deliveries
    qint64 returnId = 0;      // for returns to supplier
    qint64 salesLineId = 0;   // for sales consumption
};

struct MovementFilter
{
    qint64 ingredientId = 0;   // 0 = all
    QDate from;                // invalid = no limit
    QDate to;
    QList<MovementKind> kinds; // empty = all
    int limit = 0;             // newest first; 0 = no limit
};

// The stock ledger (FR-I2 to FR-I8). Stock is valued at weighted average cost in the home currency.
class StockService
{
    Q_DECLARE_TR_FUNCTIONS(StockService)

public:
    StockService(Database &db, AuditLog &audit, CurrencyService &currencies, IngredientService &ingredients,
                 ListService &lists, const Clock &clock);

    // --- Weighted average cost ---

    // The value that taking `quantity` (above zero) out of this stock removes. Up to what is on hand, it is the
    // average cost, and taking all of it removes exactly the value left. Beyond that, the stock goes below zero
    // at the last average cost. With no cost history at all, it is 0.
    static qint64 valueOut(const Ingredient &stock, qint64 quantity);
    // The value that adding `quantity` (above zero) at the current average cost brings, for count gains.
    static qint64 valueIn(const Ingredient &stock, qint64 quantity);

    // --- Dates (FR-I5) ---

    // The latest date closed by a posted stock count, or an invalid date if there is none.
    QDate closedThrough() const;
    // Throws Error if a movement can't be dated on this day: closed by a count, or in the future. Count
    // adjustments may share the date of an earlier posted count.
    void checkDateOpen(const QDate &date, bool forCount = false) const;

    // --- Recording stock (FR-I3, FR-I4) ---

    // Opening stock: a quantity and its total value.
    qint64 addOpeningStock(qint64 ingredientId, const QDate &date, qint64 quantity, qint64 value,
                           const QString &note);

    // Waste (with a waste reason), staff meals or kitchen use. quantity is the amount taken out, above zero, and
    // can't be more than is on hand (FR-I7).
    qint64 takeOut(qint64 ingredientId, const QDate &date, MovementKind kind, qint64 quantity, qint64 reasonId,
                   const QString &note);

    // Writes the exact opposite of an opening stock, waste, staff meal or kitchen use movement.
    qint64 reverse(qint64 movementId);
    bool canReverse(const Movement &movement) const;

    // Writes one movement inside the caller's transaction. The database checks the date and the ledger rules.
    qint64 insertMovement(const NewMovement &movement);

    // --- Reading the ledger (FR-I8) ---

    Movement movement(qint64 id) const;

    // Newest first.
    QList<Movement> movements(const MovementFilter &filter) const;
    // The same movements as CSV text, oldest first, with the quantity in each ingredient's display unit and the
    // value in the home currency.
    QString movementsCsv(const MovementFilter &filter, int homeDecimals) const;

    // On hand at the end of a business day.
    qint64 onHandAt(qint64 ingredientId, const QDate &date) const;

    // --- Low stock (FR-I6) ---

    struct LowStock
    {
        Ingredient ingredient;
        qint64 suggested; // quantity to order
    };
    // Active ingredients at or below their reorder level. The suggested order is the reorder quantity, or
    // enough to bring the stock to twice the reorder level if none is set.
    QList<LowStock> lowStock() const;

    // "TWD 3,900", for audit entries.
    QString formatHomeMoney(qint64 minor) const;

private:
    QString describe(const Ingredient &ingredient, qint64 quantity) const;

    Database &m_db;
    AuditLog &m_audit;
    CurrencyService &m_currencies;
    IngredientService &m_ingredients;
    ListService &m_lists;
    const Clock &m_clock;
};

} // namespace rm

#endif
