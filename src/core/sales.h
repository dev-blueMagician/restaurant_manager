#ifndef RM_SALES_H
#define RM_SALES_H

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
class MenuService;
class StockService;

// One dish's sales on a day. Its name, price and cost are kept as they were (section 13, Snapshots).
struct SalesLine
{
    qint64 id = 0; // 0 when not saved yet
    qint64 dishId = 0;
    QString dishName;
    QString categoryName;
    qint64 quantity = 0;  // portions
    qint64 unitPrice = 0; // home minor units, as charged that day; on a day from bills, the average
    qint64 revenue = 0;
    qint64 revenueB = 0;  // in the second currency, on a day from bills (FR-M4)
    qint64 revenueC = 0;  // in the third currency, on a day from bills
    qint64 cost = 0;      // food cost from the recipe when saved
    bool hasRecipe = true;
    bool costComplete = true;
};

struct SalesDay
{
    QDate date;
    bool saved = false;
    bool fromBills = false; // FR-B2: added up from the day's bills, rather than entered on the version 1 sheet
    qint64 otherRevenue = 0; // on a day from bills, the extra charges
    qint64 otherRevenueB = 0;
    qint64 otherRevenueC = 0;
    QString otherNote;
    QList<SalesLine> lines;

    qint64 dishRevenue() const;
    qint64 dishRevenueB() const;
    qint64 dishRevenueC() const;
    qint64 total() const;
    qint64 totalB() const;
    qint64 totalC() const;
    qint64 portions() const;
    qint64 cost() const;
};

struct SalesLineInput
{
    qint64 dishId = 0;
    qint64 quantity = 0;
    qint64 unitPrice = 0;
};

struct SalesDayInput
{
    QDate date;
    QList<SalesLineInput> lines;
    qint64 otherRevenue = 0; // takings that aren't by dish (FR-S1)
    QString otherNote;
};

// Daily sales (FR-S1 to FR-S4).
class SalesService
{
    Q_DECLARE_TR_FUNCTIONS(SalesService)

public:
    SalesService(Database &db, AuditLog &audit, CurrencyService &currencies, MenuService &menu,
                 IngredientService &ingredients, StockService &stock, const Clock &clock);

    // What was saved for the day, or an unsaved empty day.
    SalesDay day(const QDate &date) const;
    // The sheet to fill in: every active dish at its menu price, with what has been saved for the day, plus any
    // dish saved that day that is no longer active.
    SalesDay sheet(const QDate &date) const;

    // FR-S2, FR-S3: saves the day's sales and, in the same step, the stock the recipes say they used. For a line
    // whose quantity changed, its earlier stock movements are reversed exactly and new ones written from the
    // current recipe. Refused once a stock count closes the date, and for a day whose sales come from its bills.
    void save(const SalesDayInput &input);

    // FR-B2: makes the day's sales the sum of its bills that aren't cancelled, with the stock their recipes use,
    // as save() does. Bills on extra charges are the day's other revenue. Called by BillService inside its
    // transaction.
    void updateFromBills(const QDate &date);

    bool hasSales(const QDate &date) const;
    // FR-B5: the day was entered on the version 1 sheet, so it can't have bills.
    bool isSheetDay(const QDate &date) const;
    // FR-S4: saved days, and days with nothing entered, from `from` to `to`.
    QList<QDate> daysWithSales(const QDate &from, const QDate &to) const;
    QList<QDate> daysWithoutSales(const QDate &from, const QDate &to) const;
    // The first day with sales saved, or an invalid date. Gaps are only counted from then on.
    QDate firstSalesDate() const;

private:
    struct LineWrite
    {
        qint64 dishId;
        qint64 quantity;
        qint64 unitPrice;
        qint64 revenue;
        qint64 revenueB;
        qint64 revenueC;
    };

    void writeDay(const QDate &date, const QList<LineWrite> &lines, qint64 otherRevenue, qint64 otherRevenueB,
                  qint64 otherRevenueC, const QString &otherNote, bool fromBills);
    QList<SalesLine> readLines(const QDate &date) const;
    void writeConsumption(qint64 lineId, const QDate &date, qint64 dishId, qint64 portions);
    void reverseConsumption(qint64 lineId);

    Database &m_db;
    AuditLog &m_audit;
    CurrencyService &m_currencies;
    MenuService &m_menu;
    IngredientService &m_ingredients;
    StockService &m_stock;
    const Clock &m_clock;
};

} // namespace rm

#endif
