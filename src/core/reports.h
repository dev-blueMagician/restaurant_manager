#ifndef RM_REPORTS_H
#define RM_REPORTS_H

#include "customers.h"
#include "money.h"
#include "payments.h"
#include "receipts.h"
#include "stock.h"

#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <limits>

namespace rm {

class AuditLog;
class BillService;
class Clock;
class CurrencyService;
class CustomerService;
class Database;
class ExpenseService;
class IngredientService;
class ListService;
class MenuService;
class OrderService;
class RoomService;
class SalesService;
class Settings;
class StockCountService;
class SupplierService;

// --- Periods (section 9) ---

struct ReportPeriod
{
    QDate from;
    QDate to;

    bool isValid() const { return from.isValid() && to.isValid() && from <= to; }
    int days() const { return isValid() ? int(from.daysTo(to)) + 1 : 0; }
};

enum class PeriodPreset { Today, ThisWeek, ThisMonth, LastMonth, ThisYear, Custom };

// Weeks start on Monday. Custom gives today.
ReportPeriod presetPeriod(PeriodPreset preset, const QDate &today);
QString presetName(PeriodPreset preset);
// The period just before, to compare with: the previous month(s) for a period of whole months, the previous year
// for a whole year, otherwise the same number of days just before.
ReportPeriod previousPeriod(const ReportPeriod &period);
// "2026-11-01 to 2026-11-16", or one date.
QString periodText(const ReportPeriod &period);

enum class Grouping { Day, Week, Month };
QString groupingName(Grouping grouping);
// The start of the day, week or month that holds the date.
QDate groupStart(const QDate &date, Grouping grouping);
QDate nextGroupStart(const QDate &start, Grouping grouping);
// "2026-11-15", "Week of 2026-11-09", "2026-11"
QString groupLabel(const QDate &start, Grouping grouping);

// --- What a report is ---

struct ReportSection
{
    QString title;
    QStringList columns;
    QList<bool> numeric; // per column: right-aligned
    QList<QStringList> rows;
    QList<int> boldRows; // totals

    void addRow(const QStringList &row, bool bold = false);
};

// A chart drawn with QPainter (no Qt Charts). Values are whole numbers scaled by 10^decimals.
struct ReportChart
{
    enum Kind { None, Bars, Lines };
    static const qint64 kNoValue = std::numeric_limits<qint64>::min();

    Kind kind = None;
    QString title;
    QStringList labels; // along the bottom
    QStringList seriesNames;
    QList<QList<qint64>> series; // one value per label; kNoValue where there is none
    int decimals = 0;
    QString unit; // shown with the values, such as "NT$" or "%"
    QString currency; // the code of the currency the values are in, when they are money

    bool isEmpty() const;
};

struct Report
{
    QString title;
    QString subtitle; // the period, or "As of ..."
    QStringList summary;
    QList<ReportSection> sections;
    ReportChart chart;
    QStringList notes;
};

// CSV text of every section, for a spreadsheet. Numbers keep the app's formatting.
QString reportCsv(const Report &report);
// HTML for printing and PDF. chartResource, if given, is the name of an image resource holding the chart.
QString reportHtml(const Report &report, const QString &restaurantName, const QString &chartResource = QString());

enum class ReportId {
    SalesSummary,        // RP-1
    DishPerformance,     // RP-2
    CategoryPerformance, // RP-3
    ProfitSummary,       // RP-4
    StockOnHand,         // RM-1
    LowStock,            // RM-1
    Usage,               // RM-2
    TheoreticalVsActual, // RM-3
    Waste,               // RM-4
    PurchasePrices,      // RM-5
    MovementHistory,     // RM-6
    SupplierRanking,     // RS-1, RS-2
    SpendTrend,          // RS-3
    SupplierStatement,   // RS-4
    PriceComparison,     // RS-5
    CustomerStatement,   // RC-2
    SalesByRoom,         // RP-5
    MoneyReceived,       // RP-6
    CustomerBalances     // RC-1
};

struct ReportInfo
{
    ReportId id;
    QString code;  // "RP-1"
    QString title;
    QString group; // "Performance", "Materials", "Suppliers"
    bool usesPeriod;
    bool usesGrouping;
    bool usesIngredient;
    bool usesSupplier;
    bool usesLocation;
    bool usesCustomer;
};

QList<ReportInfo> reportList();
ReportInfo reportInfo(ReportId id);

struct ReportOptions
{
    ReportPeriod period;
    Grouping grouping = Grouping::Day;
    qint64 ingredientId = 0;
    qint64 supplierId = 0;
    bool byLocation = false; // stock on hand by location instead of category
    qint64 customerId = 0;
    // The currency every amount is shown in: 0 for the home currency, 1 for the second and 2 for the third. Other
    // amounts are converted at the rate of the period's last day (2026-12-10).
    int currency = 0;
};

// --- Menu engineering (RP-2) ---

enum class MenuClass { None, Star, Plowhorse, Puzzle, Dog };
QString menuClassName(MenuClass menuClass);

// --- Supplier tiers (RS-2) ---

struct SupplierTier
{
    qint64 id = 0;
    QString name;
    int minShare = 0; // basis points of spend over the last 12 months
};

// --- The figures behind the reports ---

struct SalesFigures
{
    qint64 dishRevenue = 0;
    qint64 otherRevenue = 0;
    qint64 cost = 0; // food cost from the recipes when the sales were saved
    qint64 portions = 0;
    int days = 0;    // days with sales saved
    int sheetDays = 0; // of those, days entered on the version 1 sheet
    qint64 revenueB = 0; // in the second currency, as charged on the bills of the other days
    qint64 revenueC = 0; // and in the third

    qint64 revenue() const { return dishRevenue + otherRevenue; }
    // Revenue was charged in both currencies on every day (FR-M4).
    bool hasRevenueB() const { return days > 0 && sheetDays == 0; }
};

struct DishFigures
{
    qint64 dishId = 0;
    QString name;
    QString category;
    qint64 portions = 0;
    qint64 revenue = 0;
    qint64 cost = 0;
    MenuClass menuClass = MenuClass::None;

    qint64 profit() const { return revenue - cost; }
};

struct SupplierFigures
{
    qint64 supplierId = 0;
    QString name;
    int rating = 0;
    qint64 purchases = 0; // home, before returns
    qint64 returns = 0;   // home
    int deliveries = 0;
    int items = 0;        // distinct catalogue items
    int priceRises = 0;
    int withExpectedDate = 0; // deliveries against an order with an expected date
    int onTime = 0;           // of those, on or before that date
    QString tier;

    qint64 net() const { return purchases - returns; }
};

struct RevenueComparison
{
    qint64 current = 0;
    qint64 previous = 0;
    qint64 currentB = 0;       // as charged, when every day of the current period is from bills
    qint64 currentC = 0;
    bool currentHasB = false;
};

// The home screen (section 9).
struct Dashboard
{
    RevenueComparison today;
    RevenueComparison week;  // this week so far, against the same days last week
    RevenueComparison month; // this month so far, against the same days last month
    qint64 monthDishRevenue = 0;
    qint64 monthFoodCost = 0;
    QList<StockService::LowStock> lowStock;
    QList<Payable> payablesDue; // overdue, or due within 7 days
    QList<PriceChange> priceRises; // above the alert threshold, in the last 30 days
    QList<QDate> missingSalesDays; // in the last 30 days, from the first day with sales
    int draftCounts = 0;
    int draftOrders = 0;
    int openOrders = 0; // sent or partly received
    QList<CustomerBalance> overdueCustomers; // owing for more than 30 days, longest first (section 15.7)
};

// Statistics and reports (section 9).
class ReportService
{
    Q_DECLARE_TR_FUNCTIONS(ReportService)

public:
    ReportService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies,
                  IngredientService &ingredients, StockService &stock, StockCountService &counts,
                  SupplierService &suppliers, OrderService &orders, ReceiptService &receipts, PaymentService &payments,
                  ExpenseService &expenses, SalesService &sales, MenuService &menu, ListService &lists,
                  BillService &bills, CustomerService &customers, RoomService &rooms, const Clock &clock);

    Report run(ReportId id, const ReportOptions &options) const;
    Dashboard dashboard() const;

    // --- Figures ---

    SalesFigures salesFigures(const QDate &from, const QDate &to) const;
    // Sold in the period, most revenue first, with their menu engineering class.
    QList<DishFigures> dishFigures(const QDate &from, const QDate &to) const;
    // Suppliers with deliveries or returns in the period, most spend first.
    QList<SupplierFigures> supplierFigures(const QDate &from, const QDate &to) const;
    // The stock value at the end of a business day.
    qint64 stockValueAt(const QDate &date) const;
    // True if a count of all ingredients was posted for that day.
    bool fullCountPosted(const QDate &date) const;

    // --- Supplier tiers (RS-2) ---

    // Highest first.
    QList<SupplierTier> tiers() const;
    // Replaces the tiers. Names must be unique and shares above 0 and different.
    void setTiers(const QList<SupplierTier> &tiers);
    // Each supplier's tier by its share of net purchases over the 12 months up to today. Suppliers below every
    // tier aren't listed.
    QMap<qint64, QString> supplierTiers() const;

private:
    Report salesSummary(const ReportOptions &o) const;
    Report dishPerformance(const ReportOptions &o) const;
    Report categoryPerformance(const ReportOptions &o) const;
    Report profitSummary(const ReportOptions &o) const;
    Report stockOnHand(const ReportOptions &o) const;
    Report lowStockReport() const;
    Report usage(const ReportOptions &o) const;
    Report theoreticalVsActual(const ReportOptions &o) const;
    Report waste(const ReportOptions &o) const;
    Report purchasePrices(const ReportOptions &o) const;
    Report movementHistory(const ReportOptions &o) const;
    Report supplierRanking(const ReportOptions &o) const;
    Report spendTrend(const ReportOptions &o) const;
    Report supplierStatement(const ReportOptions &o) const;
    Report priceComparison(const ReportOptions &o) const;
    Report customerStatement(const ReportOptions &o) const;
    Report salesByRoom(const ReportOptions &o) const;
    Report moneyReceived(const ReportOptions &o) const;
    Report customerBalances(const ReportOptions &o) const;
    // Revenue in the chosen currency: as charged in it when it was (FR-M4), otherwise converted.
    QString revenueText(qint64 a, qint64 b, qint64 c, bool asCharged) const;

    // A home amount in the chosen currency, at the rate of the period's last day.
    QString money(qint64 homeMinor) const;
    // One debt kept in each currency, such as a bill's total or what is still owed: as kept in the chosen currency,
    // or converted from the home amount when there is nothing in it.
    QString debt(qint64 a, qint64 b, qint64 c) const;
    // Money received in the three currencies, each converted into the chosen one and added up.
    QString received(qint64 a, qint64 b, qint64 c) const;
    bool receivedValue(qint64 a, qint64 b, qint64 c, qint64 *value) const;
    QString noRate() const;
    QString tierFor(qint64 share, const QList<SupplierTier> &tiers) const;

    Database &m_db;
    AuditLog &m_audit;
    Settings &m_settings;
    CurrencyService &m_currencies;
    IngredientService &m_ingredients;
    StockService &m_stock;
    StockCountService &m_counts;
    SupplierService &m_suppliers;
    OrderService &m_orders;
    ReceiptService &m_receipts;
    PaymentService &m_payments;
    ExpenseService &m_expenses;
    SalesService &m_sales;
    MenuService &m_menu;
    ListService &m_lists;
    BillService &m_bills;
    CustomerService &m_customers;
    RoomService &m_rooms;
    const Clock &m_clock;
    // The day whose rate shows home amounts in the second currency (FR-M4): the period's last day, or today.
    mutable QDate m_asOf;
    // The currency amounts are shown in (ReportOptions::currency).
    mutable Currency m_show;
};

} // namespace rm

#endif
