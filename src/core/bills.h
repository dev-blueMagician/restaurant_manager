#ifndef RM_BILLS_H
#define RM_BILLS_H

#include <QDate>
#include <QList>
#include <QString>

namespace rm {

class AccountService;
class AuditLog;
class Clock;
class CurrencyService;
class Database;
class MenuService;
class RoomService;
class SalesService;
class StockService;

// --- Paying a bill in the three currencies (FR-M3) ---

// What is left to pay on a bill. A bill's totals in A, B and C (内货, 外货1 and 外货2) are the same debt, so `a`, `b`
// and `c` are alternatives: paying any one settles it. A bill counts as paid when less than one minor unit is left
// in any of its currencies.
struct BillDue
{
    qint64 a = 0;
    qint64 b = 0;
    qint64 c = 0;
    bool settled = true;
    bool overpaid = false; // by one minor unit or more in every currency
};

// What is paid in each currency counts at the bill's own price ratios, such as totalB / totalA. A currency the bill
// has no total in can't pay it.
BillDue billDue(qint64 totalA, qint64 totalB, qint64 totalC, qint64 paidA, qint64 paidB, qint64 paidC);
// The same for a bill in two currencies.
BillDue billDue(qint64 totalA, qint64 totalB, qint64 paidA, qint64 paidB);

// How much of the money available goes to a bill: A first, then B, then C, no more than settles it.
void payTowards(qint64 totalA, qint64 totalB, qint64 totalC, qint64 paidA, qint64 paidB, qint64 paidC,
                qint64 availableA, qint64 availableB, qint64 availableC, qint64 *takeA, qint64 *takeB, qint64 *takeC);
// The same for a bill in two currencies.
void payTowards(qint64 totalA, qint64 totalB, qint64 paidA, qint64 paidB, qint64 availableA, qint64 availableB,
                qint64 *takeA, qint64 *takeB);

// --- Bills (FR-B1) ---

struct BillLine
{
    qint64 id = 0;
    qint64 dishId = 0; // 0 for an extra charge
    QString description; // the dish's name, or what the extra charge is for
    qint64 quantity = 1;
    qint64 priceA = 0; // home (内货) minor units
    qint64 priceB = 0; // second currency (外货1) minor units
    qint64 priceC = 0; // third currency (外货2) minor units

    bool isExtra() const { return dishId == 0; }
    qint64 amountA() const;
    qint64 amountB() const;
    qint64 amountC() const;
};

struct Bill
{
    qint64 id = 0;
    QDate date;
    int number = 0;
    qint64 roomId = 0;
    QString roomName;
    qint64 tableId = 0;
    QString tableName;
    qint64 customerId = 0;
    QString customerName;
    QList<BillLine> lines;
    qint64 totalA = 0;
    qint64 totalB = 0;
    qint64 totalC = 0;
    qint64 paidNowA = 0; // paid with the bill
    qint64 paidNowB = 0;
    qint64 paidNowC = 0;
    qint64 paidLaterA = 0; // by customer payments (FR-K3)
    qint64 paidLaterB = 0;
    qint64 paidLaterC = 0;
    QString note;
    bool cancelled = false;
    QString cancelReason;
    QString createdBy;

    qint64 paidA() const { return paidNowA + paidLaterA; }
    qint64 paidB() const { return paidNowB + paidLaterB; }
    qint64 paidC() const { return paidNowC + paidLaterC; }
    BillDue due() const;
    // "Main hall, table 5", "Main hall", or "".
    QString place() const;
};

struct BillInput
{
    qint64 id = 0; // 0 for a new bill
    QDate date;    // a new bill's date; a saved bill keeps its own
    qint64 roomId = 0;
    qint64 tableId = 0;
    qint64 customerId = 0;
    QList<BillLine> lines;
    qint64 paidNowA = 0;
    qint64 paidNowB = 0;
    qint64 paidNowC = 0;
    QString note;
};

// Bills (section 15.4). Saving or cancelling a bill makes the day's sales and stock follow (FR-B2), and the
// customer's unused payments pay what the bill still owes (FR-K3).
class BillService
{
public:
    BillService(Database &db, AuditLog &audit, CurrencyService &currencies, MenuService &menu, SalesService &sales,
                StockService &stock, RoomService &rooms, AccountService &account, const Clock &clock);

    // The day's bills, by number, cancelled ones too.
    QList<Bill> bills(const QDate &date) const;
    // A customer's bills, oldest first. Cancelled ones are left out unless asked for.
    QList<Bill> customerBills(qint64 customerId, bool unpaidOnly, bool includeCancelled = false) const;
    Bill bill(qint64 id) const; // throws Error if there is none
    // The number the next bill of the day gets.
    int nextNumber(const QDate &date) const;
    // A line for a dish at its menu prices.
    BillLine dishLine(qint64 dishId, qint64 quantity = 1) const;

    // Why the signed-in user can't enter or change bills of that day, or an empty string if they can (FR-B3):
    // a future day, a day from the version 1 sheet, a day closed by a stock count, or for a clerk not allowed
    // earlier days, any day but today.
    QString whyLocked(const QDate &date) const;
    // Whether the signed-in user may change prices on a bill: admins, and clerks allowed to.
    bool canChangePrices() const;

    // Adds or changes a bill and returns its id. Throws Error.
    qint64 save(const BillInput &input);
    // Cancels a bill (FR-B3). Throws Error.
    void cancel(qint64 id, const QString &reason);

    // FR-K3: the customer's unused payments pay their unpaid bills, oldest first.
    void settle(qint64 customerId);

    // For entering many bills at once, such as demo data: while on, saving or cancelling a bill leaves the day's
    // sales and stock to be brought up to date when it is turned off, once a day rather than once a bill.
    void deferSales(bool defer);
    // Turns deferring off without updating anything, when the bills entered meanwhile are being rolled back.
    void discardDeferredSales();

private:
    QList<Bill> read(const QString &where, qint64 id, const QDate &date) const;
    void deleteAllocations(qint64 billId);
    void updateSales(const QDate &date);

    Database &m_db;
    AuditLog &m_audit;
    CurrencyService &m_currencies;
    MenuService &m_menu;
    SalesService &m_sales;
    StockService &m_stock;
    RoomService &m_rooms;
    AccountService &m_account;
    const Clock &m_clock;
    bool m_deferSales;
    QList<QDate> m_deferredDates;
};

} // namespace rm

#endif
