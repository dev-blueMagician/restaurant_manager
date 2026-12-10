#include "reports.h"
#include "texts.h"

#include "audit.h"
#include "bills.h"
#include "clock.h"
#include "csv.h"
#include "currencies.h"
#include "customers.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "expenses.h"
#include "ingredients.h"
#include "lists.h"
#include "menu.h"
#include "money.h"
#include "orders.h"
#include "rooms.h"
#include "sales.h"
#include "settings.h"
#include "stockcount.h"
#include "suppliers.h"

#include <QSet>

#include <algorithm>

namespace rm {

namespace {

QString esc(const QString &text)
{
    return text.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
}

// "16.67%"
QString pct(qint64 basisPoints)
{
    return formatScaled(basisPoints, 2, 0) + QLatin1Char('%');
}

// "+12.5%", "-3%", or "n/a" when there is nothing to compare with.
QString change(qint64 current, qint64 previous)
{
    if (previous <= 0)
        return T("reports.n");
    const qint64 bp = mulDiv(current - previous, 10000, previous);
    return (bp > 0 ? QStringLiteral("+") : QString()) + formatScaled(bp, 2, 0) + QLatin1Char('%');
}

qint64 share(qint64 part, qint64 whole)
{
    return whole != 0 ? mulDiv(part, 10000, whole) : 0;
}

void bindPeriod(Query &q, const QDate &from, const QDate &to)
{
    q.bind(QStringLiteral(":from"), toDateText(from));
    q.bind(QStringLiteral(":to"), toDateText(to));
}

QList<bool> numericColumns(int count, const QList<int> &textColumns)
{
    QList<bool> result;
    for (int i = 0; i < count; ++i)
        result << !textColumns.contains(i);
    return result;
}

} // namespace

// --- Periods ---

ReportPeriod presetPeriod(PeriodPreset preset, const QDate &today)
{
    ReportPeriod p;
    p.to = today;
    switch (preset) {
    case PeriodPreset::Today:
    case PeriodPreset::Custom:
        p.from = today;
        break;
    case PeriodPreset::ThisWeek:
        p.from = groupStart(today, Grouping::Week);
        break;
    case PeriodPreset::ThisMonth:
        p.from = QDate(today.year(), today.month(), 1);
        break;
    case PeriodPreset::LastMonth:
        p.from = QDate(today.year(), today.month(), 1).addMonths(-1);
        p.to = QDate(today.year(), today.month(), 1).addDays(-1);
        break;
    case PeriodPreset::ThisYear:
        p.from = QDate(today.year(), 1, 1);
        break;
    }
    return p;
}

QString presetName(PeriodPreset preset)
{
    switch (preset) {
    case PeriodPreset::Today:
        return T("reports.today");
    case PeriodPreset::ThisWeek:
        return T("reports.this_week");
    case PeriodPreset::ThisMonth:
        return T("reports.this_month");
    case PeriodPreset::LastMonth:
        return T("reports.last_month");
    case PeriodPreset::ThisYear:
        return T("reports.this_year");
    case PeriodPreset::Custom:
        break;
    }
    return T("reports.custom_dates");
}

ReportPeriod previousPeriod(const ReportPeriod &period)
{
    ReportPeriod p;
    if (!period.isValid())
        return p;
    const bool startsMonth = period.from.day() == 1;
    const bool endsMonth = period.to.addDays(1).day() == 1;
    if (startsMonth && endsMonth) {
        const int months = (period.to.year() - period.from.year()) * 12 + period.to.month() - period.from.month() + 1;
        p.from = period.from.addMonths(-months);
        p.to = period.from.addDays(-1);
        return p;
    }
    p.to = period.from.addDays(-1);
    p.from = p.to.addDays(-(period.days() - 1));
    return p;
}

QString periodText(const ReportPeriod &period)
{
    if (period.from == period.to)
        return toDateText(period.from);
    return T("reports.to").arg(toDateText(period.from), toDateText(period.to));
}

QString groupingName(Grouping grouping)
{
    switch (grouping) {
    case Grouping::Day:
        return T("reports.by_day");
    case Grouping::Week:
        return T("reports.by_week");
    case Grouping::Month:
        break;
    }
    return T("reports.by_month");
}

QDate groupStart(const QDate &date, Grouping grouping)
{
    switch (grouping) {
    case Grouping::Day:
        return date;
    case Grouping::Week:
        return date.addDays(-(date.dayOfWeek() - 1));
    case Grouping::Month:
        break;
    }
    return QDate(date.year(), date.month(), 1);
}

QDate nextGroupStart(const QDate &start, Grouping grouping)
{
    switch (grouping) {
    case Grouping::Day:
        return start.addDays(1);
    case Grouping::Week:
        return start.addDays(7);
    case Grouping::Month:
        break;
    }
    return start.addMonths(1);
}

QString groupLabel(const QDate &start, Grouping grouping)
{
    switch (grouping) {
    case Grouping::Day:
        return toDateText(start);
    case Grouping::Week:
        return T("reports.week_of").arg(toDateText(start));
    case Grouping::Month:
        break;
    }
    return start.toString(QStringLiteral("yyyy-MM"));
}

// --- Report pieces ---

const qint64 ReportChart::kNoValue;

void ReportSection::addRow(const QStringList &row, bool bold)
{
    if (bold)
        boldRows << rows.size();
    rows << row;
}

bool ReportChart::isEmpty() const
{
    if (kind == None || labels.isEmpty())
        return true;
    for (const QList<qint64> &values : series) {
        for (qint64 v : values) {
            if (v != kNoValue && v != 0)
                return false;
        }
    }
    return true;
}

QString reportCsv(const Report &report)
{
    QString out;
    out += csvLine(QStringList() << csvField(report.title));
    if (!report.subtitle.isEmpty())
        out += csvLine(QStringList() << csvField(report.subtitle));
    for (const QString &line : report.summary)
        out += csvLine(QStringList() << csvField(line));
    for (const ReportSection &section : report.sections) {
        out += QStringLiteral("\r\n");
        if (!section.title.isEmpty())
            out += csvLine(QStringList() << csvField(section.title));
        QStringList header;
        for (const QString &c : section.columns)
            header << csvField(c);
        out += csvLine(header);
        for (const QStringList &row : section.rows) {
            QStringList fields;
            for (int i = 0; i < row.size(); ++i)
                fields << csvField(row.at(i), !(i < section.numeric.size() && section.numeric.at(i)));
            out += csvLine(fields);
        }
    }
    for (const QString &note : report.notes) {
        out += QStringLiteral("\r\n");
        out += csvLine(QStringList() << csvField(note));
    }
    return out;
}

QString reportHtml(const Report &report, const QString &restaurantName, const QString &chartResource)
{
    QString h;
    h += QStringLiteral("<html><body style=\"font-family: sans-serif; font-size: 9pt;\">");
    h += QStringLiteral("<table width=\"100%\"><tr><td valign=\"top\"><b style=\"font-size: 14pt;\">%1</b><br>%2</td>"
                        "<td valign=\"top\" align=\"right\">%3</td></tr></table>")
             .arg(esc(report.title), esc(report.subtitle), esc(restaurantName));
    for (const QString &line : report.summary)
        h += QStringLiteral("<p>%1</p>").arg(esc(line));
    if (!chartResource.isEmpty())
        h += QStringLiteral("<p><img src=\"%1\"></p>").arg(esc(chartResource));
    for (const ReportSection &section : report.sections) {
        if (!section.title.isEmpty())
            h += QStringLiteral("<h3>%1</h3>").arg(esc(section.title));
        h += QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"3\" border=\"1\"><tr>");
        for (int i = 0; i < section.columns.size(); ++i) {
            const bool number = i < section.numeric.size() && section.numeric.at(i);
            h += QStringLiteral("<th align=\"%1\">%2</th>").arg(number ? QStringLiteral("right") : QStringLiteral("left"),
                                                                esc(section.columns.at(i)));
        }
        h += QStringLiteral("</tr>");
        for (int r = 0; r < section.rows.size(); ++r) {
            const bool bold = section.boldRows.contains(r);
            h += QStringLiteral("<tr>");
            const QStringList &row = section.rows.at(r);
            for (int i = 0; i < row.size(); ++i) {
                const bool number = i < section.numeric.size() && section.numeric.at(i);
                h += QStringLiteral("<td align=\"%1\">%2%3%4</td>")
                         .arg(number ? QStringLiteral("right") : QStringLiteral("left"),
                              bold ? QStringLiteral("<b>") : QString(), esc(row.at(i)),
                              bold ? QStringLiteral("</b>") : QString());
            }
            h += QStringLiteral("</tr>");
        }
        if (section.rows.isEmpty())
            h += QStringLiteral("<tr><td colspan=\"%1\">%2</td></tr>")
                     .arg(section.columns.size())
                     .arg(esc(T("reports.nothing_in_this_period")));
        h += QStringLiteral("</table>");
    }
    for (const QString &note : report.notes)
        h += QStringLiteral("<p style=\"font-size: 8pt;\">%1</p>").arg(esc(note));
    h += QStringLiteral("</body></html>");
    return h;
}

// --- The list of reports ---

QList<ReportInfo> reportList()
{
    const QString performance = T("reports.performance");
    const QString materials = T("reports.materials");
    const QString suppliers = T("reports.suppliers");
    const QString customers = T("reports.customers");
    QList<ReportInfo> list;
    //       id                               code     title                                                group        period grouping ingr.  supp.  loc.  cust.
    list << ReportInfo{ ReportId::SalesSummary, QStringLiteral("RP-1"), T("reports.sales_summary"), performance,
                        true, true, false, false, false, false }
         << ReportInfo{ ReportId::DishPerformance, QStringLiteral("RP-2"), T("reports.dish_performance_and_menu_engineering"),
                        performance, true, false, false, false, false, false }
         << ReportInfo{ ReportId::CategoryPerformance, QStringLiteral("RP-3"), T("reports.category_performance"),
                        performance, true, false, false, false, false, false }
         << ReportInfo{ ReportId::ProfitSummary, QStringLiteral("RP-4"), T("reports.profit_summary"), performance,
                        true, false, false, false, false, false }
         << ReportInfo{ ReportId::SalesByRoom, QStringLiteral("RP-5"), T("reports.sales_by_room"), performance,
                        true, true, false, false, false, false }
         << ReportInfo{ ReportId::MoneyReceived, QStringLiteral("RP-6"), T("reports.money_received"), performance,
                        true, true, false, false, false, false }
         << ReportInfo{ ReportId::StockOnHand, QStringLiteral("RM-1"), T("reports.stock_on_hand_and_value"),
                        materials, false, false, false, false, true, false }
         << ReportInfo{ ReportId::LowStock, QStringLiteral("RM-1"), T("reports.low_stock"), materials, false,
                        false, false, false, false, false }
         << ReportInfo{ ReportId::Usage, QStringLiteral("RM-2"), T("reports.ingredient_usage"), materials, true,
                        false, false, false, false, false }
         << ReportInfo{ ReportId::TheoreticalVsActual, QStringLiteral("RM-3"),
                        T("reports.theoretical_against_actual_usage"), materials, true, false, false, false, false, false }
         << ReportInfo{ ReportId::Waste, QStringLiteral("RM-4"), T("reports.waste"), materials, true, false, false,
                        false, false, false }
         << ReportInfo{ ReportId::PurchasePrices, QStringLiteral("RM-5"), T("reports.purchase_prices"), materials,
                        true, false, true, false, false, false }
         << ReportInfo{ ReportId::MovementHistory, QStringLiteral("RM-6"), T("reports.movement_history"), materials,
                        true, false, true, false, false, false }
         << ReportInfo{ ReportId::SupplierRanking, QStringLiteral("RS-1"), T("reports.supplier_ranking_and_tiers"),
                        suppliers, true, false, false, false, false, false }
         << ReportInfo{ ReportId::SpendTrend, QStringLiteral("RS-3"), T("reports.spend_trend"), suppliers, true,
                        false, false, false, false, false }
         << ReportInfo{ ReportId::SupplierStatement, QStringLiteral("RS-4"), T("reports.supplier_statement"),
                        suppliers, true, false, false, true, false, false }
         << ReportInfo{ ReportId::PriceComparison, QStringLiteral("RS-5"), T("reports.price_comparison"),
                        suppliers, false, false, true, false, false, false }
         << ReportInfo{ ReportId::CustomerBalances, QStringLiteral("RC-1"), T("reports.customer_balances"),
                        customers, true, false, false, false, false, false }
         << ReportInfo{ ReportId::CustomerStatement, QStringLiteral("RC-2"), T("reports.customer_statement"),
                        customers, true, false, false, false, false, true };
    return list;
}

ReportInfo reportInfo(ReportId id)
{
    for (const ReportInfo &info : reportList()) {
        if (info.id == id)
            return info;
    }
    return reportList().first();
}

QString menuClassName(MenuClass menuClass)
{
    switch (menuClass) {
    case MenuClass::Star:
        return T("reports.star");
    case MenuClass::Plowhorse:
        return T("reports.plowhorse");
    case MenuClass::Puzzle:
        return T("reports.puzzle");
    case MenuClass::Dog:
        return T("reports.dog");
    case MenuClass::None:
        break;
    }
    return QString();
}

// --- ReportService ---

ReportService::ReportService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies,
                             IngredientService &ingredients, StockService &stock, StockCountService &counts,
                             SupplierService &suppliers, OrderService &orders, ReceiptService &receipts,
                             PaymentService &payments, ExpenseService &expenses, SalesService &sales, MenuService &menu,
                             ListService &lists, BillService &bills, CustomerService &customers, RoomService &rooms,
                             const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_settings(settings)
    , m_currencies(currencies)
    , m_ingredients(ingredients)
    , m_stock(stock)
    , m_counts(counts)
    , m_suppliers(suppliers)
    , m_orders(orders)
    , m_receipts(receipts)
    , m_payments(payments)
    , m_expenses(expenses)
    , m_sales(sales)
    , m_menu(menu)
    , m_lists(lists)
    , m_bills(bills)
    , m_customers(customers)
    , m_rooms(rooms)
    , m_clock(clock)
{
}

QString ReportService::noRate() const
{
    return T("currencies.no_rate").arg(m_show.symbol.isEmpty() ? m_show.code : m_show.symbol);
}

QString ReportService::money(qint64 homeMinor) const
{
    qint64 value = 0;
    if (!m_currencies.convertFromHome(homeMinor, m_show, m_asOf, &value))
        return noRate();
    return formatMoney(value, m_show);
}

QString ReportService::debt(qint64 a, qint64 b, qint64 c) const
{
    const int which = m_currencies.place(m_show.code);
    if (which <= 0)
        return formatMoney(a, m_show);
    const qint64 kept = which == 1 ? b : c;
    if (kept != 0 || a == 0)
        return formatMoney(kept, m_show);
    return money(a);
}

bool ReportService::receivedValue(qint64 a, qint64 b, qint64 c, qint64 *value) const
{
    const qint64 amounts[3] = { a, b, c };
    const Currency in[3] = { m_currencies.home(), m_currencies.second(), m_currencies.third() };
    qint64 sum = 0;
    for (int i = 0; i < 3; ++i) {
        if (amounts[i] == 0 || !in[i].isValid())
            continue;
        if (in[i].code == m_show.code) {
            sum = checkedAdd(sum, amounts[i]);
            continue;
        }
        qint64 home = 0, shown = 0;
        if (!m_currencies.convertToHome(amounts[i], in[i], m_asOf, &home)
            || !m_currencies.convertFromHome(home, m_show, m_asOf, &shown))
            return false;
        sum = checkedAdd(sum, shown);
    }
    *value = sum;
    return true;
}

QString ReportService::received(qint64 a, qint64 b, qint64 c) const
{
    qint64 value = 0;
    if (!receivedValue(a, b, c, &value))
        return noRate();
    return formatMoney(value, m_show);
}

QString ReportService::revenueText(qint64 a, qint64 b, qint64 c, bool asCharged) const
{
    return asCharged ? debt(a, b, c) : money(a);
}

Report ReportService::run(ReportId id, const ReportOptions &o) const
{
    const ReportInfo info = reportInfo(id);
    if (info.usesPeriod && !o.period.isValid())
        throw Error(T("reports.choose_period_whose_start_isn"));
    m_asOf = info.usesPeriod ? o.period.to : localToday(m_clock);
    const Currency home = m_currencies.hasHome() ? m_currencies.home() : Currency();
    const Currency choices[3] = { home, home.isValid() ? m_currencies.second() : Currency(),
                                  home.isValid() ? m_currencies.third() : Currency() };
    m_show = o.currency > 0 && o.currency < 3 && choices[o.currency].isValid() ? choices[o.currency] : home;
    Report r;
    switch (id) {
    case ReportId::SalesSummary:
        r = salesSummary(o);
        break;
    case ReportId::DishPerformance:
        r = dishPerformance(o);
        break;
    case ReportId::CategoryPerformance:
        r = categoryPerformance(o);
        break;
    case ReportId::ProfitSummary:
        r = profitSummary(o);
        break;
    case ReportId::StockOnHand:
        r = stockOnHand(o);
        break;
    case ReportId::LowStock:
        r = lowStockReport();
        break;
    case ReportId::Usage:
        r = usage(o);
        break;
    case ReportId::TheoreticalVsActual:
        r = theoreticalVsActual(o);
        break;
    case ReportId::Waste:
        r = waste(o);
        break;
    case ReportId::PurchasePrices:
        r = purchasePrices(o);
        break;
    case ReportId::MovementHistory:
        r = movementHistory(o);
        break;
    case ReportId::SupplierRanking:
        r = supplierRanking(o);
        break;
    case ReportId::SpendTrend:
        r = spendTrend(o);
        break;
    case ReportId::SupplierStatement:
        r = supplierStatement(o);
        break;
    case ReportId::PriceComparison:
        r = priceComparison(o);
        break;
    case ReportId::CustomerStatement:
        r = customerStatement(o);
        break;
    case ReportId::SalesByRoom:
        r = salesByRoom(o);
        break;
    case ReportId::MoneyReceived:
        r = moneyReceived(o);
        break;
    case ReportId::CustomerBalances:
        r = customerBalances(o);
        break;
    }
    // A chart of home amounts shows them in the chosen currency too.
    if (!r.chart.currency.isEmpty() && r.chart.currency == home.code && m_show.code != home.code) {
        for (QList<qint64> &series : r.chart.series) {
            for (qint64 &value : series) {
                qint64 shown = 0;
                if (value != ReportChart::kNoValue)
                    value = m_currencies.convertFromHome(value, m_show, m_asOf, &shown) ? shown : ReportChart::kNoValue;
            }
        }
        r.chart.decimals = m_show.decimals;
        r.chart.unit = m_show.symbol;
        r.chart.currency = m_show.code;
    }
    if (home.isValid() && m_show.code != home.code) {
        ExchangeRate rate;
        if (m_currencies.rateOn(m_show.code, m_asOf, &rate))
            r.notes << T("reports.shown_in").arg(m_show.name, toDateText(rate.date),
                                                 m_currencies.describeRate(m_show.code, rate.rate));
        else
            r.notes << T("reports.shown_in_no_rate").arg(m_show.name, toDateText(m_asOf));
    }
    r.title = QStringLiteral("%1 %2").arg(info.code, info.title);
    if (r.subtitle.isEmpty())
        r.subtitle = info.usesPeriod ? periodText(o.period)
                                     : T("reports.as_of").arg(toDateText(localToday(m_clock)));
    return r;
}

// --- Figures ---

SalesFigures ReportService::salesFigures(const QDate &from, const QDate &to) const
{
    SalesFigures f;
    Query days(m_db, QStringLiteral("SELECT count(*), coalesce(sum(other_revenue), 0), coalesce(sum(other_revenue_b), 0), "
                                    "coalesce(sum(source = 'sheet'), 0), coalesce(sum(other_revenue_c), 0) FROM sales_days "
                                    "WHERE business_date >= :from AND business_date <= :to"));
    bindPeriod(days, from, to);
    days.exec();
    if (days.next()) {
        f.days = int(days.int64(0));
        f.otherRevenue = days.int64(1);
        f.revenueB = days.int64(2);
        f.sheetDays = int(days.int64(3));
        f.revenueC = days.int64(4);
    }
    Query lines(m_db, QStringLiteral("SELECT coalesce(sum(revenue), 0), coalesce(sum(cost), 0), "
                                     "coalesce(sum(quantity), 0), coalesce(sum(revenue_b), 0), "
                                     "coalesce(sum(revenue_c), 0) FROM sales_lines "
                                     "WHERE business_date >= :from AND business_date <= :to"));
    bindPeriod(lines, from, to);
    lines.exec();
    if (lines.next()) {
        f.dishRevenue = lines.int64(0);
        f.cost = lines.int64(1);
        f.portions = lines.int64(2);
        f.revenueB = checkedAdd(f.revenueB, lines.int64(3));
        f.revenueC = checkedAdd(f.revenueC, lines.int64(4));
    }
    return f;
}

QList<DishFigures> ReportService::dishFigures(const QDate &from, const QDate &to) const
{
    Query q(m_db, QStringLiteral("SELECT l.dish_id, coalesce(d.name, max(l.dish_name)), coalesce(c.name, max(l.category_name)), "
                                 "sum(l.quantity), sum(l.revenue), sum(l.cost) FROM sales_lines l "
                                 "LEFT JOIN dishes d ON d.id = l.dish_id LEFT JOIN menu_categories c ON c.id = d.category_id "
                                 "WHERE l.business_date >= :from AND l.business_date <= :to "
                                 "GROUP BY l.dish_id HAVING sum(l.quantity) > 0"));
    bindPeriod(q, from, to);
    q.exec();
    QList<DishFigures> result;
    qint64 portions = 0, profit = 0;
    while (q.next()) {
        DishFigures d;
        d.dishId = q.int64(0);
        d.name = q.text(1);
        d.category = q.text(2);
        d.portions = q.int64(3);
        d.revenue = q.int64(4);
        d.cost = q.int64(5);
        portions += d.portions;
        profit += d.profit();
        result << d;
    }
    // Menu engineering: popular when a dish sells at least 70% of an equal share of the portions; high margin when
    // its gross profit per portion is at least the average over all portions.
    const qint64 count = result.size();
    for (DishFigures &d : result) {
        const bool popular = checkedMul(checkedMul(d.portions, count), 10) >= checkedMul(portions, 7);
        const bool highMargin = checkedMul(d.profit(), portions) >= checkedMul(profit, d.portions);
        d.menuClass = popular ? (highMargin ? MenuClass::Star : MenuClass::Plowhorse)
                              : (highMargin ? MenuClass::Puzzle : MenuClass::Dog);
    }
    std::stable_sort(result.begin(), result.end(), [](const DishFigures &a, const DishFigures &b) {
        if (a.revenue != b.revenue)
            return a.revenue > b.revenue;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return result;
}

QList<SupplierFigures> ReportService::supplierFigures(const QDate &from, const QDate &to) const
{
    QMap<qint64, SupplierFigures> bySupplier;
    auto entry = [&bySupplier](qint64 id) -> SupplierFigures & {
        SupplierFigures &f = bySupplier[id];
        f.supplierId = id;
        return f;
    };
    {
        Query q(m_db, QStringLiteral("SELECT supplier_id, count(*), sum(total_home) FROM receipts WHERE status = 'posted' "
                                     "AND receipt_date >= :from AND receipt_date <= :to GROUP BY supplier_id"));
        bindPeriod(q, from, to);
        q.exec();
        while (q.next()) {
            SupplierFigures &f = entry(q.int64(0));
            f.deliveries = int(q.int64(1));
            f.purchases = q.int64(2);
        }
    }
    {
        Query q(m_db, QStringLiteral("SELECT r.supplier_id, count(DISTINCT l.item_id), "
                                     "sum(CASE WHEN l.price_change > 0 THEN 1 ELSE 0 END) FROM receipt_lines l "
                                     "JOIN receipts r ON r.id = l.receipt_id WHERE r.status = 'posted' "
                                     "AND r.receipt_date >= :from AND r.receipt_date <= :to GROUP BY r.supplier_id"));
        bindPeriod(q, from, to);
        q.exec();
        while (q.next()) {
            SupplierFigures &f = entry(q.int64(0));
            f.items = int(q.int64(1));
            f.priceRises = int(q.int64(2));
        }
    }
    {
        Query q(m_db, QStringLiteral("SELECT r.supplier_id, sum(x.credit_home) FROM supplier_returns x "
                                     "JOIN receipt_lines l ON l.id = x.receipt_line_id JOIN receipts r ON r.id = l.receipt_id "
                                     "WHERE x.status = 'posted' AND x.return_date >= :from AND x.return_date <= :to "
                                     "GROUP BY r.supplier_id"));
        bindPeriod(q, from, to);
        q.exec();
        while (q.next())
            entry(q.int64(0)).returns = q.int64(1);
    }
    {
        Query q(m_db, QStringLiteral("SELECT r.supplier_id, count(*), sum(CASE WHEN r.receipt_date <= o.expected_date "
                                     "THEN 1 ELSE 0 END) FROM receipts r JOIN purchase_orders o ON o.id = r.order_id "
                                     "WHERE r.status = 'posted' AND o.expected_date IS NOT NULL "
                                     "AND r.receipt_date >= :from AND r.receipt_date <= :to GROUP BY r.supplier_id"));
        bindPeriod(q, from, to);
        q.exec();
        while (q.next()) {
            SupplierFigures &f = entry(q.int64(0));
            f.withExpectedDate = int(q.int64(1));
            f.onTime = int(q.int64(2));
        }
    }
    QList<SupplierFigures> result;
    for (SupplierFigures f : bySupplier) {
        const Supplier s = m_suppliers.get(f.supplierId);
        f.name = s.name;
        f.rating = s.rating;
        result << f;
    }
    std::stable_sort(result.begin(), result.end(), [](const SupplierFigures &a, const SupplierFigures &b) {
        if (a.net() != b.net())
            return a.net() > b.net();
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return result;
}

qint64 ReportService::stockValueAt(const QDate &date) const
{
    Query q(m_db, QStringLiteral("SELECT coalesce(sum(value), 0) FROM stock_movements WHERE business_date <= :date"));
    q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    return q.next() ? q.int64(0) : 0;
}

bool ReportService::fullCountPosted(const QDate &date) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM stock_counts WHERE status = 'posted' AND scope = 'all' "
                                 "AND count_date = :date)"));
    q.bind(QStringLiteral(":date"), toDateText(date));
    q.exec();
    return q.next() && q.int64(0) != 0;
}

// --- Supplier tiers ---

QList<SupplierTier> ReportService::tiers() const
{
    Query q(m_db, QStringLiteral("SELECT id, name, min_share FROM supplier_tiers ORDER BY min_share DESC"));
    q.exec();
    QList<SupplierTier> result;
    while (q.next()) {
        SupplierTier t;
        t.id = q.int64(0);
        t.name = q.text(1);
        t.minShare = int(q.int64(2));
        result << t;
    }
    return result;
}

void ReportService::setTiers(const QList<SupplierTier> &tiers)
{
    QSet<QString> names;
    QSet<int> shares;
    QList<SupplierTier> clean;
    for (SupplierTier t : tiers) {
        t.name = t.name.trimmed();
        if (t.name.isEmpty())
            throw Error(T("reports.give_each_tier_name"));
        if (t.name.size() > 40)
            throw Error(T("reports.tier_s_name_can_have"));
        if (t.minShare <= 0 || t.minShare > 10000)
            throw Error(T("reports.share_of_spend_for_must").arg(t.name));
        if (names.contains(t.name.toLower()))
            throw Error(T("reports.there_are_two_tiers_called").arg(t.name));
        if (shares.contains(t.minShare))
            throw Error(T("reports.two_tiers_start_at").arg(pct(t.minShare)));
        names.insert(t.name.toLower());
        shares.insert(t.minShare);
        clean << t;
    }
    std::sort(clean.begin(), clean.end(),
              [](const SupplierTier &a, const SupplierTier &b) { return a.minShare > b.minShare; });
    Transaction transaction(m_db);
    Query(m_db, QStringLiteral("DELETE FROM supplier_tiers")).exec();
    QStringList described;
    for (const SupplierTier &t : clean) {
        Query insert(m_db, QStringLiteral("INSERT INTO supplier_tiers (name, min_share, created_at) "
                                          "VALUES (:name, :share, :now)"));
        insert.bind(QStringLiteral(":name"), t.name);
        insert.bind(QStringLiteral(":share"), t.minShare);
        insert.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
        insert.exec();
        described << QStringLiteral("%1 %2").arg(t.name, pct(t.minShare));
    }
    m_audit.record(audit::SettingsChanged,
                   QStringLiteral("Supplier tiers: %1.").arg(described.isEmpty() ? QStringLiteral("none")
                                                                                 : described.join(QStringLiteral(", "))),
                   QStringLiteral("settings"));
    transaction.commit();
}

QString ReportService::tierFor(qint64 shareBasisPoints, const QList<SupplierTier> &tiers) const
{
    for (const SupplierTier &t : tiers) {
        if (shareBasisPoints >= t.minShare)
            return t.name;
    }
    return QString();
}

QMap<qint64, QString> ReportService::supplierTiers() const
{
    const QDate today = localToday(m_clock);
    const QList<SupplierFigures> figures = supplierFigures(today.addMonths(-12).addDays(1), today);
    const QList<SupplierTier> list = tiers();
    qint64 total = 0;
    for (const SupplierFigures &f : figures)
        total += qMax<qint64>(0, f.net());
    QMap<qint64, QString> result;
    if (total <= 0)
        return result;
    for (const SupplierFigures &f : figures) {
        const QString tier = tierFor(share(qMax<qint64>(0, f.net()), total), list);
        if (!tier.isEmpty())
            result.insert(f.supplierId, tier);
    }
    return result;
}

// --- RP-1 Sales summary ---

Report ReportService::salesSummary(const ReportOptions &o) const
{
    const Currency home = m_currencies.home();
    struct Day
    {
        qint64 other = 0, revenue = 0, cost = 0, portions = 0, otherB = 0, revenueB = 0, otherC = 0, revenueC = 0;
        int sheetDays = 0;
    };
    QMap<QDate, Day> days;
    Query q(m_db, QStringLiteral("SELECT d.business_date, d.other_revenue, "
                                 "(SELECT coalesce(sum(revenue), 0) FROM sales_lines l WHERE l.business_date = d.business_date), "
                                 "(SELECT coalesce(sum(cost), 0) FROM sales_lines l WHERE l.business_date = d.business_date), "
                                 "(SELECT coalesce(sum(quantity), 0) FROM sales_lines l WHERE l.business_date = d.business_date), "
                                 "d.other_revenue_b, "
                                 "(SELECT coalesce(sum(revenue_b), 0) FROM sales_lines l WHERE l.business_date = d.business_date), "
                                 "d.source = 'sheet', d.other_revenue_c, "
                                 "(SELECT coalesce(sum(revenue_c), 0) FROM sales_lines l WHERE l.business_date = d.business_date) "
                                 "FROM sales_days d WHERE d.business_date >= :from AND d.business_date <= :to"));
    bindPeriod(q, o.period.from, o.period.to);
    q.exec();
    while (q.next()) {
        Day d;
        d.other = q.int64(1);
        d.revenue = q.int64(2);
        d.cost = q.int64(3);
        d.portions = q.int64(4);
        d.otherB = q.int64(5);
        d.revenueB = q.int64(6);
        d.sheetDays = int(q.int64(7));
        d.otherC = q.int64(8);
        d.revenueC = q.int64(9);
        days.insert(fromDateText(q.text(0)), d);
    }

    Report r;
    ReportSection s;
    s.columns << T("reports.period") << T("reports.days_entered") << T("reports.portions") << T("reports.dish_sales") << T("reports.other_revenue")
              << T("reports.revenue") << T("reports.food_cost") << T("reports.food_cost_2");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = T("reports.revenue");
    r.chart.seriesNames << T("reports.revenue");
    r.chart.series << QList<qint64>();
    r.chart.decimals = home.decimals;
    r.chart.unit = home.symbol;
    r.chart.currency = home.code;
    Day total;
    int totalDays = 0;
    for (QDate start = groupStart(o.period.from, o.grouping); start <= o.period.to;
         start = nextGroupStart(start, o.grouping)) {
        const QDate end = nextGroupStart(start, o.grouping).addDays(-1);
        Day sum;
        int entered = 0;
        for (auto it = days.lowerBound(qMax(start, o.period.from)); it != days.end() && it.key() <= qMin(end, o.period.to);
             ++it) {
            sum.other += it->other;
            sum.revenue += it->revenue;
            sum.cost += it->cost;
            sum.portions += it->portions;
            sum.otherB += it->otherB;
            sum.revenueB += it->revenueB;
            sum.otherC += it->otherC;
            sum.revenueC += it->revenueC;
            sum.sheetDays += it->sheetDays;
            ++entered;
        }
        const bool hasB = entered > 0 && sum.sheetDays == 0;
        s.addRow(QStringList() << groupLabel(start, o.grouping) << QString::number(entered) << QString::number(sum.portions)
                               << revenueText(sum.revenue, sum.revenueB, sum.revenueC, hasB)
                               << revenueText(sum.other, sum.otherB, sum.otherC, hasB)
                               << revenueText(sum.revenue + sum.other, sum.revenueB + sum.otherB, sum.revenueC + sum.otherC,
                                              hasB)
                               << money(sum.cost) << (sum.revenue > 0 ? pct(share(sum.cost, sum.revenue)) : QString()));
        r.chart.labels << groupLabel(start, o.grouping);
        r.chart.series[0] << sum.revenue + sum.other;
        total.other += sum.other;
        total.revenue += sum.revenue;
        total.cost += sum.cost;
        total.portions += sum.portions;
        total.otherB += sum.otherB;
        total.revenueB += sum.revenueB;
        total.otherC += sum.otherC;
        total.revenueC += sum.revenueC;
        total.sheetDays += sum.sheetDays;
        totalDays += entered;
    }
    const bool totalHasB = totalDays > 0 && total.sheetDays == 0;
    s.addRow(QStringList() << T("reports.total") << QString::number(totalDays) << QString::number(total.portions)
                           << revenueText(total.revenue, total.revenueB, total.revenueC, totalHasB)
                           << revenueText(total.other, total.otherB, total.otherC, totalHasB)
                           << revenueText(total.revenue + total.other, total.revenueB + total.otherB,
                                          total.revenueC + total.otherC, totalHasB)
                           << money(total.cost) << (total.revenue > 0 ? pct(share(total.cost, total.revenue)) : QString()),
             true);
    r.sections << s;

    const ReportPeriod before = previousPeriod(o.period);
    const SalesFigures previous = salesFigures(before.from, before.to);
    const qint64 revenue = total.revenue + total.other;
    r.summary << T("reports.revenue_previous_period_had")
                     .arg(money(revenue), periodText(before), money(previous.revenue()), change(revenue, previous.revenue()));
    r.summary << T("reports.portions_sold_previous_period_sales")
                     .arg(total.portions)
                     .arg(previous.portions)
                     .arg(totalDays)
                     .arg(o.period.days())
                     .arg(money(totalDays > 0 ? mulDiv(revenue, 1, totalDays) : 0));
    if (total.revenue > 0)
        r.summary << T("reports.food_cost_from_recipes_of").arg(money(total.cost), pct(share(total.cost, total.revenue)));
    return r;
}

// --- RP-2 Dish performance ---

Report ReportService::dishPerformance(const ReportOptions &o) const
{
    const QList<DishFigures> dishes = dishFigures(o.period.from, o.period.to);
    qint64 revenue = 0, cost = 0, portions = 0;
    for (const DishFigures &d : dishes) {
        revenue += d.revenue;
        cost += d.cost;
        portions += d.portions;
    }
    Report r;
    ReportSection s;
    s.columns << T("reports.dish") << T("reports.category") << T("reports.portions") << T("reports.revenue") << T("reports.share_of_revenue")
              << T("reports.cost_per_portion") << T("reports.total_cost") << T("reports.gross_profit") << T("reports.food_cost") << T("reports.class");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 9);
    QMap<MenuClass, int> classes;
    r.chart.kind = ReportChart::Bars;
    r.chart.title = T("reports.revenue_by_dish");
    r.chart.seriesNames << T("reports.revenue");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    r.chart.currency = m_currencies.home().code;
    for (const DishFigures &d : dishes) {
        s.addRow(QStringList() << d.name << d.category << QString::number(d.portions) << money(d.revenue)
                               << pct(share(d.revenue, revenue)) << money(mulDiv(d.cost, 1, d.portions))
                               << money(d.cost) << money(d.profit())
                               << (d.revenue > 0 ? pct(share(d.cost, d.revenue)) : QString()) << menuClassName(d.menuClass));
        ++classes[d.menuClass];
        if (r.chart.labels.size() < 10) {
            r.chart.labels << d.name;
            r.chart.series[0] << d.revenue;
        }
    }
    if (!dishes.isEmpty())
        s.addRow(QStringList() << T("reports.total") << QString() << QString::number(portions) << money(revenue)
                               << QStringLiteral("100%") << money(portions > 0 ? mulDiv(cost, 1, portions) : 0)
                               << money(cost) << money(revenue - cost)
                               << (revenue > 0 ? pct(share(cost, revenue)) : QString()) << QString(),
                 true);
    r.sections << s;
    r.summary << T("reports.dishes_sold_revenue_profit", dishes.size())
                     .arg(money(revenue), money(revenue - cost));
    if (!dishes.isEmpty())
        r.summary << T("reports.stars_plowhorses_puzzles_dogs")
                         .arg(classes.value(MenuClass::Star))
                         .arg(classes.value(MenuClass::Plowhorse))
                         .arg(classes.value(MenuClass::Puzzle))
                         .arg(classes.value(MenuClass::Dog));
    r.notes << T("reports.menu_engineering_dish_is_popular");
    r.notes << T("reports.costs_are_food_cost_from");
    return r;
}

// --- RP-3 Category performance ---

Report ReportService::categoryPerformance(const ReportOptions &o) const
{
    struct Category
    {
        int dishes = 0;
        qint64 portions = 0, revenue = 0, cost = 0;
    };
    QMap<QString, Category> byName;
    qint64 revenue = 0, cost = 0, portions = 0;
    for (const DishFigures &d : dishFigures(o.period.from, o.period.to)) {
        Category &c = byName[d.category];
        ++c.dishes;
        c.portions += d.portions;
        c.revenue += d.revenue;
        c.cost += d.cost;
        revenue += d.revenue;
        cost += d.cost;
        portions += d.portions;
    }
    QStringList names = byName.keys();
    std::stable_sort(names.begin(), names.end(),
                     [&byName](const QString &a, const QString &b) { return byName[a].revenue > byName[b].revenue; });
    Report r;
    ReportSection s;
    s.columns << T("reports.category") << T("reports.dishes_sold") << T("reports.portions") << T("reports.revenue") << T("reports.share_of_revenue")
              << T("reports.total_cost") << T("reports.gross_profit") << T("reports.food_cost");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = T("reports.revenue_by_category");
    r.chart.seriesNames << T("reports.revenue");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    r.chart.currency = m_currencies.home().code;
    for (const QString &name : names) {
        const Category &c = byName[name];
        s.addRow(QStringList() << name << QString::number(c.dishes) << QString::number(c.portions) << money(c.revenue)
                               << pct(share(c.revenue, revenue)) << money(c.cost) << money(c.revenue - c.cost)
                               << (c.revenue > 0 ? pct(share(c.cost, c.revenue)) : QString()));
        r.chart.labels << name;
        r.chart.series[0] << c.revenue;
    }
    if (!names.isEmpty())
        s.addRow(QStringList() << T("reports.total") << QString() << QString::number(portions) << money(revenue)
                               << QStringLiteral("100%") << money(cost) << money(revenue - cost)
                               << (revenue > 0 ? pct(share(cost, revenue)) : QString()),
                 true);
    r.sections << s;
    r.summary << T("reports.revenue_from_categories", names.size()).arg(money(revenue));
    return r;
}

// --- RP-4 Profit summary ---

Report ReportService::profitSummary(const ReportOptions &o) const
{
    const QDate from = o.period.from, to = o.period.to;
    const SalesFigures f = salesFigures(from, to);
    QMap<QString, qint64> out; // movement kind code to value taken out, positive
    Query q(m_db, QStringLiteral("SELECT kind, -sum(value) FROM stock_movements WHERE business_date >= :from "
                                 "AND business_date <= :to AND kind IN ('waste', 'staff_meal', 'kitchen_use') GROUP BY kind"));
    bindPeriod(q, from, to);
    q.exec();
    while (q.next())
        out.insert(q.text(0), q.int64(1));
    const qint64 wasteValue = out.value(QStringLiteral("waste"));
    const QMap<QString, qint64> expenses = m_expenses.totalsByCategory(from, to);
    qint64 expenseTotal = 0;
    for (qint64 v : expenses)
        expenseTotal += v;
    const qint64 revenue = f.revenue();
    const qint64 gross = revenue - f.cost;
    const qint64 result = gross - wasteValue - expenseTotal;

    Report r;
    ReportSection s;
    s.columns << T("reports.line") << T("reports.amount") << T("reports.share_of_revenue");
    s.numeric = numericColumns(3, QList<int>() << 0);
    auto line = [&](const QString &name, qint64 amount, bool bold) {
        s.addRow(QStringList() << name << money(amount) << (revenue != 0 ? pct(share(amount, revenue)) : QString()), bold);
    };
    line(T("reports.dish_sales"), f.dishRevenue, false);
    line(T("reports.other_revenue"), f.otherRevenue, false);
    line(T("reports.revenue"), revenue, true);
    line(T("reports.food_cost_from_recipes"), -f.cost, false);
    line(T("reports.gross_profit"), gross, true);
    line(T("reports.waste"), -wasteValue, false);
    for (auto it = expenses.constBegin(); it != expenses.constEnd(); ++it)
        line(T("reports.expenses").arg(it.key()), -it.value(), false);
    line(T("reports.operating_result"), result, true);
    r.sections << s;

    ReportSection other;
    other.title = T("reports.not_in_operating_result");
    other.columns << T("reports.line") << T("reports.amount");
    other.numeric = numericColumns(2, QList<int>() << 0);
    other.addRow(QStringList() << T("reports.staff_meals_at_cost") << money(out.value(QStringLiteral("staff_meal"))));
    other.addRow(QStringList() << T("reports.kitchen_use_at_cost") << money(out.value(QStringLiteral("kitchen_use"))));
    const qint64 exchange = m_payments.exchangeDifference(from, to);
    other.addRow(QStringList() << T("reports.exchange_gains_less_losses_on") << money(exchange));
    r.sections << other;

    r.summary << T("reports.operating_result_on_revenue_of").arg(money(result), money(revenue));
    if (revenue > 0)
        r.summary << T("reports.food_cost_from_recipes_is").arg(pct(share(f.cost, revenue)));

    const QDate opening = from.addDays(-1);
    if (fullCountPosted(opening) && fullCountPosted(to)) {
        const qint64 openingValue = stockValueAt(opening);
        const qint64 closingValue = stockValueAt(to);
        Query p(m_db, QStringLiteral("SELECT coalesce(sum(value), 0) FROM stock_movements WHERE business_date >= :from "
                                     "AND business_date <= :to AND kind IN ('receipt', 'return', 'opening')"));
        bindPeriod(p, from, to);
        p.exec();
        const qint64 purchases = p.next() ? p.int64(0) : 0;
        const qint64 actual = openingValue + purchases - closingValue;
        const qint64 recorded = f.cost + wasteValue + out.value(QStringLiteral("staff_meal"))
            + out.value(QStringLiteral("kitchen_use"));
        ReportSection a;
        a.title = T("reports.actual_food_cost_from_counts");
        a.columns << T("reports.line") << T("reports.amount") << T("reports.share_of_revenue");
        a.numeric = numericColumns(3, QList<int>() << 0);
        auto actualLine = [&](const QString &name, qint64 amount, bool bold) {
            a.addRow(QStringList() << name << money(amount) << (revenue != 0 ? pct(share(amount, revenue)) : QString()),
                     bold);
        };
        actualLine(T("reports.opening_stock_counted").arg(toDateText(opening)), openingValue, false);
        actualLine(T("reports.purchases_less_returns"), purchases, false);
        actualLine(T("reports.closing_stock_counted").arg(toDateText(to)), -closingValue, false);
        actualLine(T("reports.actual_food_cost"), actual, true);
        actualLine(T("reports.from_recipes_plus_waste_staff"), recorded, false);
        actualLine(T("reports.not_explained_by_sales_or"), actual - recorded, true);
        r.sections << a;
        r.summary << T("reports.actual_food_cost_from_counts_2").arg(money(actual));
    } else {
        r.notes << T("reports.actual_food_cost_is_shown")
                       .arg(toDateText(opening), toDateText(to));
    }
    r.notes << T("reports.operating_result_revenue_food_cost");
    return r;
}

// --- RM-1 Stock on hand ---

Report ReportService::stockOnHand(const ReportOptions &o) const
{
    const QList<Ingredient> all = m_ingredients.list();
    QMap<QString, QList<Ingredient>> groups;
    for (const Ingredient &i : all) {
        QString key = o.byLocation ? i.locationName : i.categoryName;
        if (key.isEmpty())
            key = o.byLocation ? T("reports.no_location") : T("reports.no_category");
        groups[key] << i;
    }
    Report r;
    ReportSection s;
    s.columns << (o.byLocation ? T("reports.location") : T("reports.category")) << T("reports.ingredient") << T("reports.on_hand")
              << T("reports.average_cost") << T("reports.value") << T("reports.reorder_level") << T("reports.status");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 6);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = o.byLocation ? T("reports.stock_value_by_location") : T("reports.stock_value_by_category");
    r.chart.seriesNames << T("reports.value");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    r.chart.currency = m_currencies.home().code;
    qint64 total = 0;
    int low = 0;
    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it) {
        qint64 groupValue = 0;
        for (const Ingredient &i : it.value()) {
            QString status;
            if (i.onHand < 0)
                status = T("reports.below_zero");
            else if (i.isLow())
                status = T("reports.low");
            if (i.isLow())
                ++low;
            s.addRow(QStringList() << it.key() << i.name << formatQuantity(i.onHand, i.unit())
                                   << (i.hasCost() ? T("reports.per").arg(money(i.averageCostPerUnit()), i.unit().symbol)
                                                   : T("reports.no_cost"))
                                   << money(i.stockValue)
                                   << (i.reorderLevel > 0 ? formatQuantity(i.reorderLevel, i.unit()) : QString())
                                   << status);
            groupValue += i.stockValue;
        }
        s.addRow(QStringList() << T("reports.total_2").arg(it.key()) << QString() << QString() << QString() << money(groupValue)
                               << QString() << QString(),
                 true);
        r.chart.labels << it.key();
        r.chart.series[0] << groupValue;
        total += groupValue;
    }
    s.addRow(QStringList() << T("reports.total") << QString() << QString() << QString() << money(total) << QString() << QString(),
             true);
    r.sections << s;
    r.summary << T("reports.stock_value_across_ingredients", all.size())
                     .arg(money(total))
                     .arg(low);
    r.notes << T("reports.stock_is_valued_at_weighted");
    return r;
}

Report ReportService::lowStockReport() const
{
    Report r;
    ReportSection s;
    s.columns << T("reports.ingredient") << T("reports.on_hand") << T("reports.reorder_level") << T("reports.suggested_order")
              << T("reports.preferred_supplier");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 4);
    const QList<StockService::LowStock> low = m_stock.lowStock();
    for (const StockService::LowStock &l : low) {
        const Ingredient &i = l.ingredient;
        s.addRow(QStringList() << i.name << formatQuantity(i.onHand, i.unit()) << formatQuantity(i.reorderLevel, i.unit())
                               << formatQuantity(l.suggested, i.unit()) << i.supplierName);
    }
    r.sections << s;
    r.summary << (low.isEmpty() ? T("reports.no_ingredient_is_at_or")
                                : T("reports.ingredients_at_or_below_reorder", low.size()));
    r.notes << T("reports.suggested_order_is_reorder_quantity");
    return r;
}

// --- RM-2 Usage ---

Report ReportService::usage(const ReportOptions &o) const
{
    struct Use
    {
        qint64 sale = 0, waste = 0, staff = 0, kitchen = 0, count = 0, value = 0;
    };
    QMap<qint64, Use> byIngredient;
    Query q(m_db, QStringLiteral("SELECT ingredient_id, kind, -sum(quantity), -sum(value) FROM stock_movements "
                                 "WHERE business_date >= :from AND business_date <= :to "
                                 "AND kind IN ('sale', 'waste', 'staff_meal', 'kitchen_use', 'count') "
                                 "GROUP BY ingredient_id, kind"));
    bindPeriod(q, o.period.from, o.period.to);
    q.exec();
    while (q.next()) {
        Use &u = byIngredient[q.int64(0)];
        const QString kind = q.text(1);
        const qint64 quantity = q.int64(2);
        if (kind == QLatin1String("sale"))
            u.sale += quantity;
        else if (kind == QLatin1String("waste"))
            u.waste += quantity;
        else if (kind == QLatin1String("staff_meal"))
            u.staff += quantity;
        else if (kind == QLatin1String("kitchen_use"))
            u.kitchen += quantity;
        else
            u.count += quantity;
        u.value += q.int64(3);
    }
    struct Row
    {
        Ingredient ingredient;
        Use use;
    };
    QList<Row> rows;
    for (auto it = byIngredient.constBegin(); it != byIngredient.constEnd(); ++it) {
        Row row;
        row.ingredient = m_ingredients.get(it.key());
        row.use = it.value();
        rows << row;
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        if (a.use.value != b.use.value)
            return a.use.value > b.use.value;
        return a.ingredient.name.compare(b.ingredient.name, Qt::CaseInsensitive) < 0;
    });
    Report r;
    ReportSection s;
    s.columns << T("reports.ingredient") << T("reports.sales") << T("reports.waste") << T("reports.staff_meals") << T("reports.kitchen_use")
              << T("reports.count_differences") << T("reports.total_used") << T("reports.value");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = T("reports.value_used");
    r.chart.seriesNames << T("reports.value");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    r.chart.currency = m_currencies.home().code;
    qint64 total = 0;
    for (const Row &row : rows) {
        const Unit unit = row.ingredient.unit();
        auto qty = [&unit](qint64 v) { return v != 0 ? formatQuantity(v, unit) : QString(); };
        const Use &u = row.use;
        s.addRow(QStringList() << row.ingredient.name << qty(u.sale) << qty(u.waste) << qty(u.staff) << qty(u.kitchen)
                               << qty(u.count) << formatQuantity(u.sale + u.waste + u.staff + u.kitchen + u.count, unit)
                               << money(u.value));
        total += u.value;
        if (r.chart.labels.size() < 10) {
            r.chart.labels << row.ingredient.name;
            r.chart.series[0] << u.value;
        }
    }
    if (!rows.isEmpty())
        s.addRow(QStringList() << T("reports.total") << QString() << QString() << QString() << QString() << QString() << QString()
                               << money(total),
                 true);
    r.sections << s;
    r.summary << T("reports.stock_used_in_period_at").arg(money(total));
    r.notes << T("reports.count_differences_are_losses_found");
    return r;
}

// --- RM-3 Theoretical against actual ---

Report ReportService::theoreticalVsActual(const ReportOptions &o) const
{
    const QDate opening = o.period.from.addDays(-1);
    Query q(m_db, QStringLiteral(
                      "SELECT ingredient_id, "
                      "sum(CASE WHEN business_date < :from1 THEN quantity ELSE 0 END), "
                      "sum(CASE WHEN business_date >= :from2 AND business_date <= :to1 AND kind IN ('receipt', 'return', 'opening') "
                      "    THEN quantity ELSE 0 END), "
                      "sum(CASE WHEN business_date >= :from3 AND business_date <= :to2 AND kind = 'sale' THEN -quantity ELSE 0 END), "
                      "sum(CASE WHEN business_date >= :from4 AND business_date <= :to3 "
                      "    AND kind IN ('waste', 'staff_meal', 'kitchen_use') THEN -quantity ELSE 0 END), "
                      "sum(CASE WHEN business_date >= :from5 AND business_date <= :to4 AND kind = 'count' THEN value ELSE 0 END), "
                      "sum(CASE WHEN business_date <= :to5 THEN quantity ELSE 0 END), "
                      "sum(CASE WHEN business_date >= :from6 AND business_date <= :to6 AND kind = 'sale' THEN -value ELSE 0 END) "
                      "FROM stock_movements GROUP BY ingredient_id"));
    const QString from = toDateText(o.period.from), to = toDateText(o.period.to);
    for (int i = 1; i <= 6; ++i) {
        q.bind(QStringLiteral(":from%1").arg(i), from);
        q.bind(QStringLiteral(":to%1").arg(i), to);
    }
    q.exec();
    struct Row
    {
        Ingredient ingredient;
        qint64 opening = 0, received = 0, sales = 0, other = 0, countValue = 0, closing = 0, salesValue = 0;
        qint64 actual() const { return opening + received - closing; }
        qint64 variance() const { return actual() - sales - other; }
    };
    QList<Row> rows;
    while (q.next()) {
        Row row;
        row.opening = q.int64(1);
        row.received = q.int64(2);
        row.sales = q.int64(3);
        row.other = q.int64(4);
        row.countValue = q.int64(5);
        row.closing = q.int64(6);
        row.salesValue = q.int64(7);
        if (row.opening == 0 && row.received == 0 && row.sales == 0 && row.other == 0 && row.closing == 0)
            continue;
        row.ingredient = m_ingredients.get(q.int64(0));
        rows << row;
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        if (qAbs(a.countValue) != qAbs(b.countValue))
            return qAbs(a.countValue) > qAbs(b.countValue);
        return a.ingredient.name.compare(b.ingredient.name, Qt::CaseInsensitive) < 0;
    });
    Report r;
    ReportSection s;
    s.columns << T("reports.ingredient") << T("reports.opening") << T("reports.received") << T("reports.closing") << T("reports.actual_usage")
              << T("reports.used_by_sales") << T("reports.waste_and_other_recorded_use") << T("reports.variance") << T("reports.variance_value")
              << T("reports.variance_2");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    qint64 totalValue = 0, salesValue = 0;
    for (const Row &row : rows) {
        const Unit unit = row.ingredient.unit();
        s.addRow(QStringList() << row.ingredient.name << formatQuantity(row.opening, unit)
                               << formatQuantity(row.received, unit) << formatQuantity(row.closing, unit)
                               << formatQuantity(row.actual(), unit) << formatQuantity(row.sales, unit)
                               << formatQuantity(row.other, unit) << formatQuantity(row.variance(), unit)
                               << money(-row.countValue)
                               << (row.sales > 0 ? pct(share(row.variance(), row.sales)) : QString()));
        totalValue += -row.countValue;
        salesValue += row.salesValue;
    }
    if (!rows.isEmpty())
        s.addRow(QStringList() << T("reports.total") << QString() << QString() << QString() << QString() << QString() << QString()
                               << QString() << money(totalValue)
                               << (salesValue > 0 ? pct(share(totalValue, salesValue)) : QString()),
                 true);
    r.sections << s;
    r.summary << (fullCountPosted(opening)
                      ? T("reports.opening_count_of_all_ingredients").arg(toDateText(opening))
                      : T("reports.opening_no_count_of_all")
                            .arg(toDateText(opening)));
    r.summary << (fullCountPosted(o.period.to)
                      ? T("reports.closing_count_of_all_ingredients").arg(toDateText(o.period.to))
                      : T("reports.closing_no_count_of_all")
                            .arg(toDateText(o.period.to)));
    r.summary << T("reports.variance_at_cost").arg(money(totalValue));
    r.notes << T("reports.actual_usage_opening_received_closing");
    return r;
}

// --- RM-4 Waste ---

Report ReportService::waste(const ReportOptions &o) const
{
    Report r;
    ReportSection byReason;
    byReason.title = T("reports.by_reason");
    byReason.columns << T("reports.reason") << T("reports.entries") << T("reports.value");
    byReason.numeric = numericColumns(3, QList<int>() << 0);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = T("reports.waste_by_reason");
    r.chart.seriesNames << T("reports.value");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    r.chart.currency = m_currencies.home().code;
    qint64 total = 0;
    {
        Query q(m_db, QStringLiteral("SELECT coalesce(r.name, ''), -sum(m.value), sum(CASE WHEN m.reverses_id IS NULL AND NOT "
                                     "EXISTS (SELECT 1 FROM stock_movements x WHERE x.reverses_id = m.id) THEN 1 ELSE 0 END) "
                                     "FROM stock_movements m LEFT JOIN lists r ON r.id = m.reason_id WHERE m.kind = 'waste' "
                                     "AND m.business_date >= :from AND m.business_date <= :to GROUP BY m.reason_id, r.name "
                                     "ORDER BY -sum(m.value) DESC"));
        bindPeriod(q, o.period.from, o.period.to);
        q.exec();
        while (q.next()) {
            if (q.int64(2) == 0 && q.int64(1) == 0)
                continue;
            const QString reason = q.text(0).isEmpty() ? T("reports.no_reason") : q.text(0);
            byReason.addRow(QStringList() << reason << QString::number(q.int64(2)) << money(q.int64(1)));
            r.chart.labels << reason;
            r.chart.series[0] << q.int64(1);
            total += q.int64(1);
        }
    }
    if (!byReason.rows.isEmpty())
        byReason.addRow(QStringList() << T("reports.total") << QString() << money(total), true);
    ReportSection byIngredient;
    byIngredient.title = T("reports.by_ingredient");
    byIngredient.columns << T("reports.ingredient") << T("reports.quantity") << T("reports.value");
    byIngredient.numeric = numericColumns(3, QList<int>() << 0);
    {
        Query q(m_db, QStringLiteral("SELECT ingredient_id, -sum(quantity), -sum(value) FROM stock_movements WHERE kind = 'waste' "
                                     "AND business_date >= :from AND business_date <= :to GROUP BY ingredient_id "
                                     "ORDER BY -sum(value) DESC"));
        bindPeriod(q, o.period.from, o.period.to);
        q.exec();
        while (q.next()) {
            if (q.int64(1) == 0)
                continue;
            const Ingredient i = m_ingredients.get(q.int64(0));
            byIngredient.addRow(QStringList() << i.name << formatQuantity(q.int64(1), i.unit()) << money(q.int64(2)));
        }
    }
    r.sections << byReason << byIngredient;
    const SalesFigures f = salesFigures(o.period.from, o.period.to);
    r.summary << (f.revenue() > 0 ? T("reports.waste_at_cost_of_revenue").arg(money(total), pct(share(total, f.revenue())))
                                  : T("reports.waste_at_cost").arg(money(total)));
    return r;
}

// --- RM-5 Purchase prices ---

Report ReportService::purchasePrices(const ReportOptions &o) const
{
    Report r;
    if (o.ingredientId != 0) {
        const Ingredient ingredient = m_ingredients.get(o.ingredientId);
        const Unit unit = ingredient.unit();
        ReportSection history;
        history.title = T("reports.prices_paid_for").arg(ingredient.name);
        history.columns << T("reports.date") << T("reports.delivery") << T("reports.supplier") << T("reports.item") << T("reports.price_per_pack")
                        << T("reports.per_home_currency").arg(unit.symbol) << T("reports.change");
        history.numeric = numericColumns(history.columns.size(), QList<int>() << 0 << 1 << 2 << 3);
        Query q(m_db, QStringLiteral("SELECT r.receipt_date, r.id, s.name, l.item_id, l.price, r.currency, l.cost_home, "
                                     "l.quantity, l.price_change FROM receipt_lines l JOIN receipts r ON r.id = l.receipt_id "
                                     "JOIN suppliers s ON s.id = r.supplier_id WHERE r.status = 'posted' "
                                     "AND l.ingredient_id = :ingredient AND r.receipt_date >= :from AND r.receipt_date <= :to "
                                     "ORDER BY r.receipt_date, l.id"));
        q.bind(QStringLiteral(":ingredient"), o.ingredientId);
        bindPeriod(q, o.period.from, o.period.to);
        q.exec();
        struct Point
        {
            QDate date;
            QString supplier;
            qint64 perUnit;
        };
        QList<Point> points;
        while (q.next()) {
            const Currency currency = m_currencies.find(q.text(5));
            const qint64 perUnit = mulDiv(q.int64(6), powerOf10(kQuantityScale + unit.exponent), q.int64(7));
            QString item;
            try {
                item = m_suppliers.item(q.int64(3)).description();
            } catch (const Error &) {
            }
            history.addRow(QStringList() << q.text(0) << ReceiptService::number(q.int64(1)) << q.text(2) << item
                                         << formatMoney(q.int64(4), currency, MoneyLabel::Code) << money(perUnit)
                                         << (q.isNull(8) ? QString()
                                                         : (q.int64(8) > 0 ? QStringLiteral("+") : QString())
                                                  + formatScaled(q.int64(8), 2, 0) + QLatin1Char('%')));
            Point p;
            p.date = fromDateText(q.text(0));
            p.supplier = q.text(2);
            p.perUnit = perUnit;
            points << p;
        }
        r.sections << history;
        // A line for each supplier; between deliveries the last price holds.
        r.chart.kind = ReportChart::Lines;
        r.chart.title = T("reports.price_per_of").arg(unit.symbol, ingredient.name);
        r.chart.decimals = m_currencies.home().decimals;
        r.chart.unit = m_currencies.home().symbol;
        r.chart.currency = m_currencies.home().code;
    r.chart.currency = m_currencies.home().code;
        QList<QDate> dates;
        for (const Point &p : points) {
            if (!dates.contains(p.date))
                dates << p.date;
            if (!r.chart.seriesNames.contains(p.supplier))
                r.chart.seriesNames << p.supplier;
        }
        for (const QDate &d : dates)
            r.chart.labels << toDateText(d);
        for (const QString &supplier : r.chart.seriesNames) {
            QList<qint64> values;
            qint64 last = ReportChart::kNoValue;
            for (const QDate &d : dates) {
                for (const Point &p : points) {
                    if (p.date == d && p.supplier == supplier)
                        last = p.perUnit;
                }
                values << last;
            }
            r.chart.series << values;
        }
        r.summary << T("reports.deliveries_in_period", points.size()).arg(ingredient.name);
    } else {
        r.summary << T("reports.choose_ingredient_to_see_its");
    }
    ReportSection changes;
    changes.title = T("reports.price_changes_in_period");
    changes.columns << T("reports.date") << T("reports.supplier") << T("reports.ingredient") << T("reports.item") << T("reports.change");
    changes.numeric = numericColumns(changes.columns.size(), QList<int>() << 0 << 1 << 2 << 3);
    for (const PriceChange &c : m_receipts.priceChanges(o.period.from, o.period.to, false)) {
        changes.addRow(QStringList() << toDateText(c.date) << c.supplierName << c.ingredientName << c.description
                                     << (c.priceChange > 0 ? QStringLiteral("+") : QString())
                                            + formatScaled(c.priceChange, 2, 0) + QLatin1Char('%'));
    }
    r.sections << changes;
    r.notes << T("reports.price_per_unit_includes_each");
    return r;
}

// --- RM-6 Movement history ---

Report ReportService::movementHistory(const ReportOptions &o) const
{
    MovementFilter filter;
    filter.ingredientId = o.ingredientId;
    filter.from = o.period.from;
    filter.to = o.period.to;
    Report r;
    ReportSection s;
    s.columns << T("reports.date") << T("reports.ingredient") << T("reports.what") << T("reports.quantity") << T("reports.value") << T("reports.note");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 2 << 5);
    const QList<Movement> movements = m_stock.movements(filter);
    for (const Movement &m : movements) {
        QString what = movementKindName(m.kind);
        if (m.reversesId != 0)
            what = T("reports.reversal").arg(what);
        QString note = m.note;
        if (!m.reasonName.isEmpty())
            note = note.isEmpty() ? m.reasonName : QStringLiteral("%1: %2").arg(m.reasonName, note);
        s.addRow(QStringList() << toDateText(m.date) << m.ingredientName << what << formatQuantity(m.quantity, m.unit)
                               << money(m.value) << note);
    }
    r.sections << s;
    r.summary << T("reports.movements_newest_first", movements.size());
    return r;
}

// --- RS-1 Supplier ranking ---

Report ReportService::supplierRanking(const ReportOptions &o) const
{
    const QList<SupplierFigures> figures = supplierFigures(o.period.from, o.period.to);
    const QMap<qint64, QString> tierBySupplier = supplierTiers();
    qint64 total = 0;
    for (const SupplierFigures &f : figures)
        total += f.net();
    Report r;
    ReportSection s;
    s.columns << T("reports.supplier") << T("reports.tier") << T("reports.purchases_less_returns") << T("reports.share_of_spend")
              << T("reports.deliveries") << T("reports.items") << T("reports.average_delivery") << T("reports.returns") << T("reports.price_rises")
              << T("reports.on_time") << T("reports.rating") << T("reports.owed");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 11);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = T("reports.purchases_by_supplier");
    r.chart.seriesNames << T("reports.purchases");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    r.chart.currency = m_currencies.home().code;
    for (const SupplierFigures &f : figures) {
        QStringList owed;
        for (const SupplierBalance &b : m_payments.balances(f.supplierId))
            owed << formatMoney(b.balance(), m_currencies.find(b.currency), MoneyLabel::Code);
        s.addRow(QStringList() << f.name << tierBySupplier.value(f.supplierId) << money(f.net())
                               << pct(share(f.net(), total)) << QString::number(f.deliveries) << QString::number(f.items)
                               << (f.deliveries > 0 ? money(mulDiv(f.purchases, 1, f.deliveries)) : QString())
                               << (f.purchases > 0 ? pct(share(f.returns, f.purchases)) : QString())
                               << QString::number(f.priceRises)
                               << (f.withExpectedDate > 0 ? pct(share(f.onTime, f.withExpectedDate)) : T("reports.n"))
                               << (f.rating > 0 ? T("reports.of_5").arg(f.rating) : QString())
                               << owed.join(QStringLiteral("; ")));
        r.chart.labels << f.name;
        r.chart.series[0] << f.net();
    }
    if (!figures.isEmpty())
        s.addRow(QStringList() << T("reports.total") << QString() << money(total) << QStringLiteral("100%") << QString() << QString()
                               << QString() << QString() << QString() << QString() << QString() << QString(),
                 true);
    r.sections << s;
    r.summary << T("reports.spend_with_suppliers", figures.size()).arg(money(total));
    QStringList tierText;
    for (const SupplierTier &t : tiers())
        tierText << T("reports.at_or_more").arg(t.name, pct(t.minShare));
    r.notes << (tierText.isEmpty() ? T("reports.no_supplier_tiers_are_set")
                                   : T("reports.tiers_are_by_share_of")
                                         .arg(tierText.join(QStringLiteral(", "))));
    r.notes << T("reports.on_time_is_share_of");
    return r;
}

// --- RS-3 Spend trend ---

Report ReportService::spendTrend(const ReportOptions &o) const
{
    QList<QDate> months;
    for (QDate m = groupStart(o.period.from, Grouping::Month); m <= o.period.to; m = m.addMonths(1))
        months << m;
    QMap<qint64, QMap<QString, qint64>> bySupplier; // supplier, month "yyyy-MM", spend
    {
        Query q(m_db, QStringLiteral("SELECT supplier_id, substr(receipt_date, 1, 7), sum(total_home) FROM receipts "
                                     "WHERE status = 'posted' AND receipt_date >= :from AND receipt_date <= :to "
                                     "GROUP BY supplier_id, substr(receipt_date, 1, 7)"));
        bindPeriod(q, o.period.from, o.period.to);
        q.exec();
        while (q.next())
            bySupplier[q.int64(0)][q.text(1)] += q.int64(2);
    }
    {
        Query q(m_db, QStringLiteral("SELECT r.supplier_id, substr(x.return_date, 1, 7), sum(x.credit_home) "
                                     "FROM supplier_returns x JOIN receipt_lines l ON l.id = x.receipt_line_id "
                                     "JOIN receipts r ON r.id = l.receipt_id WHERE x.status = 'posted' "
                                     "AND x.return_date >= :from AND x.return_date <= :to "
                                     "GROUP BY r.supplier_id, substr(x.return_date, 1, 7)"));
        bindPeriod(q, o.period.from, o.period.to);
        q.exec();
        while (q.next())
            bySupplier[q.int64(0)][q.text(1)] -= q.int64(2);
    }
    struct Row
    {
        QString name;
        QMap<QString, qint64> months;
        qint64 total = 0;
    };
    QList<Row> rows;
    for (auto it = bySupplier.constBegin(); it != bySupplier.constEnd(); ++it) {
        Row row;
        row.name = m_suppliers.get(it.key()).name;
        row.months = it.value();
        for (qint64 v : row.months)
            row.total += v;
        rows << row;
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.total > b.total; });

    Report r;
    ReportSection s;
    s.title = T("reports.spend_by_month_less_returns");
    s.columns << T("reports.supplier");
    for (const QDate &m : months)
        s.columns << groupLabel(m, Grouping::Month);
    s.columns << T("reports.total");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    r.chart.kind = ReportChart::Lines;
    r.chart.title = T("reports.monthly_spend_of_top_suppliers");
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    r.chart.currency = m_currencies.home().code;
    for (const QDate &m : months)
        r.chart.labels << groupLabel(m, Grouping::Month);
    QMap<QString, qint64> monthTotals;
    qint64 grand = 0;
    for (const Row &row : rows) {
        QStringList cells;
        cells << row.name;
        QList<qint64> values;
        for (const QDate &m : months) {
            const QString key = m.toString(QStringLiteral("yyyy-MM"));
            const qint64 v = row.months.value(key);
            cells << money(v);
            values << v;
            monthTotals[key] += v;
        }
        cells << money(row.total);
        grand += row.total;
        s.addRow(cells);
        if (r.chart.seriesNames.size() < 5) {
            r.chart.seriesNames << row.name;
            r.chart.series << values;
        }
    }
    if (!rows.isEmpty()) {
        QStringList cells;
        cells << T("reports.total");
        for (const QDate &m : months)
            cells << money(monthTotals.value(m.toString(QStringLiteral("yyyy-MM"))));
        cells << money(grand);
        s.addRow(cells, true);
    }
    r.sections << s;

    // By supplier and ingredient category.
    QMap<QPair<qint64, QString>, qint64> byCategory;
    {
        Query q(m_db, QStringLiteral("SELECT r.supplier_id, coalesce(c.name, ''), sum(l.cost_home) FROM receipt_lines l "
                                     "JOIN receipts r ON r.id = l.receipt_id JOIN ingredients i ON i.id = l.ingredient_id "
                                     "LEFT JOIN lists c ON c.id = i.category_id WHERE r.status = 'posted' "
                                     "AND r.receipt_date >= :from AND r.receipt_date <= :to GROUP BY r.supplier_id, c.name"));
        bindPeriod(q, o.period.from, o.period.to);
        q.exec();
        while (q.next())
            byCategory[qMakePair(q.int64(0), q.text(1))] += q.int64(2);
    }
    {
        Query q(m_db, QStringLiteral("SELECT r.supplier_id, coalesce(c.name, ''), sum(x.credit_home) FROM supplier_returns x "
                                     "JOIN receipt_lines l ON l.id = x.receipt_line_id JOIN receipts r ON r.id = l.receipt_id "
                                     "JOIN ingredients i ON i.id = l.ingredient_id LEFT JOIN lists c ON c.id = i.category_id "
                                     "WHERE x.status = 'posted' AND x.return_date >= :from AND x.return_date <= :to "
                                     "GROUP BY r.supplier_id, c.name"));
        bindPeriod(q, o.period.from, o.period.to);
        q.exec();
        while (q.next())
            byCategory[qMakePair(q.int64(0), q.text(1))] -= q.int64(2);
    }
    ReportSection c;
    c.title = T("reports.spend_by_supplier_and_ingredient");
    c.columns << T("reports.supplier") << T("reports.category") << T("reports.spend") << T("reports.share_of_supplier_s_spend");
    c.numeric = numericColumns(4, QList<int>() << 0 << 1);
    QMap<qint64, qint64> supplierTotals;
    for (auto it = byCategory.constBegin(); it != byCategory.constEnd(); ++it)
        supplierTotals[it.key().first] += it.value();
    QList<QStringList> categoryRows;
    for (auto it = byCategory.constBegin(); it != byCategory.constEnd(); ++it) {
        categoryRows << (QStringList() << m_suppliers.get(it.key().first).name
                                       << (it.key().second.isEmpty() ? T("reports.no_category") : it.key().second)
                                       << money(it.value()) << pct(share(it.value(), supplierTotals.value(it.key().first))));
    }
    std::stable_sort(categoryRows.begin(), categoryRows.end(), [](const QStringList &a, const QStringList &b) {
        const int bySupplier = a.at(0).compare(b.at(0), Qt::CaseInsensitive);
        return bySupplier != 0 ? bySupplier < 0 : a.at(1).compare(b.at(1), Qt::CaseInsensitive) < 0;
    });
    for (const QStringList &row : categoryRows)
        c.addRow(row);
    r.sections << c;
    r.summary << T("reports.spend_less_returns").arg(money(grand));
    return r;
}

// --- RS-4 Supplier statement ---

Report ReportService::supplierStatement(const ReportOptions &o) const
{
    Report r;
    if (o.supplierId == 0) {
        r.summary << T("reports.choose_supplier");
        return r;
    }
    const Statement st = m_payments.statement(o.supplierId, o.period.from, o.period.to);
    r.subtitle = T("reports.text").arg(st.supplierName, periodText(o.period));
    ReportSection s;
    s.columns << T("reports.date") << T("reports.number") << T("reports.details") << T("reports.currency") << T("reports.owed") << T("reports.paid_or_credited")
              << T("reports.balance");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 2 << 3);
    for (auto it = st.opening.constBegin(); it != st.opening.constEnd(); ++it) {
        const Currency currency = m_currencies.find(it.key());
        s.addRow(QStringList() << toDateText(o.period.from) << QString() << T("reports.opening_balance") << it.key() << QString()
                               << QString() << formatAmount(it.value(), currency),
                 true);
    }
    for (const StatementLine &line : st.lines) {
        const Currency currency = m_currencies.find(line.currency);
        s.addRow(QStringList() << toDateText(line.date) << line.number << m_payments.describe(line) << line.currency
                               << (line.debit != 0 ? formatAmount(line.debit, currency) : QString())
                               << (line.credit != 0 ? formatAmount(line.credit, currency) : QString())
                               << formatAmount(line.balance, currency));
    }
    QStringList closing;
    for (auto it = st.closing.constBegin(); it != st.closing.constEnd(); ++it) {
        const Currency currency = m_currencies.find(it.key());
        s.addRow(QStringList() << toDateText(o.period.to) << QString() << T("reports.closing_balance") << it.key() << QString()
                               << QString() << formatAmount(it.value(), currency),
                 true);
        closing << formatMoney(it.value(), currency, MoneyLabel::Code);
    }
    r.sections << s;
    r.summary << T("reports.closing_balance_2").arg(closing.isEmpty() ? T("reports.nothing") : closing.join(QStringLiteral(", ")));
    r.notes << T("reports.reversed_deliveries_and_returns_and");
    return r;
}

// --- RC-2 Customer statement (FR-K4) ---

Report ReportService::customerStatement(const ReportOptions &o) const
{
    Report r;
    if (o.customerId == 0) {
        r.summary << T("reports.choose_customer");
        return r;
    }
    const CustomerStatement st = m_customers.statement(o.customerId, o.period.from, o.period.to);
    r.subtitle = T("reports.text").arg(st.customer.label(), periodText(o.period));
    ReportSection s;
    s.columns << T("reports.date") << T("reports.details") << T("reports.charged") << T("reports.paid")
              << T("reports.still_owed") << T("reports.credit");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1);
    s.addRow(QStringList() << toDateText(o.period.from) << st.opening.description << QString() << QString()
                           << debt(st.opening.owedA, st.opening.owedB, st.opening.owedC)
                           << received(st.opening.creditA, st.opening.creditB, st.opening.creditC),
             true);
    CustomerStatementLine last = st.opening;
    for (const CustomerStatementLine &line : st.lines) {
        const bool charged = line.kind == CustomerStatementLine::Bill;
        s.addRow(QStringList() << toDateText(line.date) << line.description
                               << (charged ? debt(line.chargedA, line.chargedB, line.chargedC) : QString())
                               << (line.paidA != 0 || line.paidB != 0 || line.paidC != 0
                                       ? received(line.paidA, line.paidB, line.paidC)
                                       : QString())
                               << debt(line.owedA, line.owedB, line.owedC)
                               << received(line.creditA, line.creditB, line.creditC));
        last = line;
    }
    s.addRow(QStringList() << toDateText(o.period.to) << T("reports.closing_balance") << QString() << QString()
                           << debt(last.owedA, last.owedB, last.owedC)
                           << received(last.creditA, last.creditB, last.creditC),
             true);
    r.sections << s;
    r.summary << T("reports.customer_owes").arg(debt(last.owedA, last.owedB, last.owedC))
              << T("reports.customer_credit").arg(received(last.creditA, last.creditB, last.creditC));
    if (!st.customer.phone.isEmpty() || !st.customer.contact.isEmpty())
        r.summary << QStringList({ st.customer.phone, st.customer.contact }).join(QStringLiteral("  ")).trimmed();
    r.notes << T("reports.customer_statement_note");
    return r;
}

// --- RP-5 Sales by room ---

Report ReportService::salesByRoom(const ReportOptions &o) const
{
    const Currency home = m_currencies.home();
    struct Sum
    {
        int bills = 0;
        qint64 a = 0;
        qint64 b = 0;
        qint64 c = 0;
    };
    const QString none = T("reports.no_room");
    QStringList order;
    for (const Room &room : m_rooms.rooms(true))
        order << room.name;
    order << none;
    QMap<QString, Sum> byRoom;
    QMap<QDate, QMap<QString, Sum>> byDay;
    Query q(m_db, QStringLiteral("SELECT b.business_date, r.name, b.total_a, b.total_b, b.total_c FROM bills b LEFT JOIN rooms r "
                                 "ON r.id = b.room_id WHERE b.cancelled = 0 AND b.business_date >= :from AND "
                                 "b.business_date <= :to"));
    bindPeriod(q, o.period.from, o.period.to);
    q.exec();
    Sum all;
    while (q.next()) {
        const QDate date = fromDateText(q.text(0));
        const QString room = q.isNull(1) ? none : q.text(1);
        for (Sum *s : { &byRoom[room], &byDay[date][room], &all }) {
            ++s->bills;
            s->a = checkedAdd(s->a, q.int64(2));
            s->b = checkedAdd(s->b, q.int64(3));
            s->c = checkedAdd(s->c, q.int64(4));
        }
    }
    QStringList shown;
    for (const QString &room : order) {
        if (byRoom.contains(room))
            shown << room;
    }

    Report r;
    ReportSection totals;
    totals.title = T("reports.by_room");
    totals.columns << T("reports.room") << T("reports.bills") << T("reports.revenue") << T("reports.share_of_revenue")
                   << T("reports.average_bill");
    totals.numeric = numericColumns(totals.columns.size(), QList<int>() << 0);
    for (const QString &room : shown) {
        const Sum &s = byRoom[room];
        totals.addRow(QStringList() << room << QString::number(s.bills) << debt(s.a, s.b, s.c)
                                    << (all.a > 0 ? pct(share(s.a, all.a)) : QString())
                                    << debt(mulDiv(s.a, 1, s.bills), mulDiv(s.b, 1, s.bills), mulDiv(s.c, 1, s.bills)));
    }
    totals.addRow(QStringList() << T("reports.total") << QString::number(all.bills) << debt(all.a, all.b, all.c)
                                << QString()
                                << (all.bills > 0 ? debt(mulDiv(all.a, 1, all.bills), mulDiv(all.b, 1, all.bills),
                                                         mulDiv(all.c, 1, all.bills))
                                                  : QString()),
                  true);
    r.sections << totals;

    ReportSection detail;
    detail.title = T("reports.by_period_and_room");
    detail.columns << T("reports.period") << T("reports.room") << T("reports.bills") << T("reports.revenue");
    detail.numeric = numericColumns(detail.columns.size(), QList<int>() << 0 << 1);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = T("reports.revenue_by_room").arg(m_show.name);
    r.chart.seriesNames = shown;
    for (int i = 0; i < shown.size(); ++i)
        r.chart.series << QList<qint64>();
    r.chart.decimals = home.decimals;
    r.chart.unit = home.symbol;
    r.chart.currency = home.code;
    for (QDate start = groupStart(o.period.from, o.grouping); start <= o.period.to;
         start = nextGroupStart(start, o.grouping)) {
        const QDate end = nextGroupStart(start, o.grouping).addDays(-1);
        QMap<QString, Sum> group;
        for (auto it = byDay.lowerBound(qMax(start, o.period.from)); it != byDay.end() && it.key() <= qMin(end, o.period.to);
             ++it) {
            for (auto room = it->constBegin(); room != it->constEnd(); ++room) {
                Sum &s = group[room.key()];
                s.bills += room->bills;
                s.a = checkedAdd(s.a, room->a);
                s.b = checkedAdd(s.b, room->b);
                s.c = checkedAdd(s.c, room->c);
            }
        }
        r.chart.labels << groupLabel(start, o.grouping);
        for (int i = 0; i < shown.size(); ++i) {
            const Sum s = group.value(shown.at(i));
            r.chart.series[i] << s.a;
            if (s.bills > 0)
                detail.addRow(QStringList() << groupLabel(start, o.grouping) << shown.at(i) << QString::number(s.bills)
                                            << debt(s.a, s.b, s.c));
        }
    }
    r.sections << detail;
    if (shown.isEmpty())
        r.chart.kind = ReportChart::None;
    r.summary << T("reports.bills_in_period", all.bills).arg(debt(all.a, all.b, all.c));
    r.notes << T("reports.sales_by_room_note");
    return r;
}

// --- RP-6 Money received ---

Report ReportService::moneyReceived(const ReportOptions &o) const
{
    const Currency home = m_currencies.home();
    struct Sum
    {
        qint64 billA = 0, billB = 0, billC = 0, payA = 0, payB = 0, payC = 0;
        qint64 a() const { return checkedAdd(billA, payA); }
        qint64 b() const { return checkedAdd(billB, payB); }
        qint64 c() const { return checkedAdd(billC, payC); }
    };
    QMap<QDate, Sum> days;
    Query bills(m_db, QStringLiteral("SELECT business_date, coalesce(sum(paid_a), 0), coalesce(sum(paid_b), 0), "
                                     "coalesce(sum(paid_c), 0) FROM bills "
                                     "WHERE cancelled = 0 AND business_date >= :from AND business_date <= :to "
                                     "GROUP BY business_date"));
    bindPeriod(bills, o.period.from, o.period.to);
    bills.exec();
    while (bills.next()) {
        Sum &s = days[fromDateText(bills.text(0))];
        s.billA = bills.int64(1);
        s.billB = bills.int64(2);
        s.billC = bills.int64(3);
    }
    Query payments(m_db, QStringLiteral("SELECT payment_date, coalesce(sum(amount_a), 0), coalesce(sum(amount_b), 0), "
                                        "coalesce(sum(amount_c), 0) FROM customer_payments WHERE voided = 0 AND payment_date >= :from AND "
                                        "payment_date <= :to GROUP BY payment_date"));
    bindPeriod(payments, o.period.from, o.period.to);
    payments.exec();
    while (payments.next()) {
        Sum &s = days[fromDateText(payments.text(0))];
        s.payA = payments.int64(1);
        s.payB = payments.int64(2);
        s.payC = payments.int64(3);
    }

    Report r;
    ReportSection s;
    s.columns << T("reports.period") << T("reports.paid_with_bills") << T("reports.customer_payments")
              << T("reports.total_received");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = T("reports.received_in").arg(m_show.name);
    r.chart.seriesNames << T("reports.paid_with_bills") << T("reports.customer_payments");
    r.chart.series << QList<qint64>() << QList<qint64>();
    r.chart.decimals = m_show.decimals;
    r.chart.unit = m_show.symbol;
    r.chart.currency = m_show.code; // already in the chosen currency
    Sum total;
    for (QDate start = groupStart(o.period.from, o.grouping); start <= o.period.to;
         start = nextGroupStart(start, o.grouping)) {
        const QDate end = nextGroupStart(start, o.grouping).addDays(-1);
        Sum sum;
        for (auto it = days.lowerBound(qMax(start, o.period.from)); it != days.end() && it.key() <= qMin(end, o.period.to);
             ++it) {
            sum.billA = checkedAdd(sum.billA, it->billA);
            sum.billB = checkedAdd(sum.billB, it->billB);
            sum.billC = checkedAdd(sum.billC, it->billC);
            sum.payA = checkedAdd(sum.payA, it->payA);
            sum.payB = checkedAdd(sum.payB, it->payB);
            sum.payC = checkedAdd(sum.payC, it->payC);
        }
        s.addRow(QStringList() << groupLabel(start, o.grouping) << received(sum.billA, sum.billB, sum.billC)
                               << received(sum.payA, sum.payB, sum.payC) << received(sum.a(), sum.b(), sum.c()));
        r.chart.labels << groupLabel(start, o.grouping);
        qint64 value = 0;
        r.chart.series[0] << (receivedValue(sum.billA, sum.billB, sum.billC, &value) ? value : ReportChart::kNoValue);
        r.chart.series[1] << (receivedValue(sum.payA, sum.payB, sum.payC, &value) ? value : ReportChart::kNoValue);
        total.billA = checkedAdd(total.billA, sum.billA);
        total.billB = checkedAdd(total.billB, sum.billB);
        total.billC = checkedAdd(total.billC, sum.billC);
        total.payA = checkedAdd(total.payA, sum.payA);
        total.payB = checkedAdd(total.payB, sum.payB);
        total.payC = checkedAdd(total.payC, sum.payC);
    }
    s.addRow(QStringList() << T("reports.total") << received(total.billA, total.billB, total.billC)
                           << received(total.payA, total.payB, total.payC) << received(total.a(), total.b(), total.c()),
             true);
    r.sections << s;

    // Customer payments by how they were paid.
    ReportSection methods;
    methods.title = T("reports.customer_payments_by_method");
    methods.columns << T("reports.method") << T("reports.payments") << T("reports.amount");
    methods.numeric = numericColumns(methods.columns.size(), QList<int>() << 0);
    Query byMethod(m_db, QStringLiteral("SELECT method, count(*), coalesce(sum(amount_a), 0), coalesce(sum(amount_b), 0), "
                                        "coalesce(sum(amount_c), 0) FROM customer_payments WHERE voided = 0 AND payment_date >= :from AND "
                                        "payment_date <= :to GROUP BY method ORDER BY sum(amount_a) DESC"));
    bindPeriod(byMethod, o.period.from, o.period.to);
    byMethod.exec();
    while (byMethod.next())
        methods.addRow(QStringList() << paymentMethodName(paymentMethodFromCode(byMethod.text(0)))
                                     << QString::number(byMethod.int64(1))
                                     << received(byMethod.int64(2), byMethod.int64(3), byMethod.int64(4)));
    if (!methods.rows.isEmpty())
        r.sections << methods;

    r.summary << T("reports.received_total").arg(received(total.a(), total.b(), total.c()));
    r.notes << T("reports.money_received_note");
    return r;
}

// --- RC-1 Customer balances ---

Report ReportService::customerBalances(const ReportOptions &o) const
{
    const QDate today = localToday(m_clock);
    struct Row
    {
        CustomerBalance now;
        qint64 chargedA = 0, chargedB = 0, chargedC = 0, paidA = 0, paidB = 0, paidC = 0, owedA = 0, owedB = 0, owedC = 0,
               creditA = 0, creditB = 0, creditC = 0;
    };
    QList<Row> rows;
    for (const Customer &c : m_customers.customers(true)) {
        const CustomerStatement st = m_customers.statement(c.id, o.period.from, o.period.to);
        Row row;
        row.now = m_customers.balance(c.id);
        CustomerStatementLine end = st.opening;
        for (const CustomerStatementLine &line : st.lines) {
            end = line;
            if (!line.counts)
                continue;
            if (line.kind == CustomerStatementLine::Bill) {
                row.chargedA = checkedAdd(row.chargedA, line.chargedA);
                row.chargedB = checkedAdd(row.chargedB, line.chargedB);
                row.chargedC = checkedAdd(row.chargedC, line.chargedC);
            }
            row.paidA = checkedAdd(row.paidA, line.paidA);
            row.paidB = checkedAdd(row.paidB, line.paidB);
            row.paidC = checkedAdd(row.paidC, line.paidC);
        }
        row.owedA = end.owedA;
        row.owedB = end.owedB;
        row.owedC = end.owedC;
        row.creditA = end.creditA;
        row.creditB = end.creditB;
        row.creditC = end.creditC;
        const bool active = !st.lines.isEmpty() || row.owedA != 0 || row.owedB != 0 || row.owedC != 0 || row.creditA != 0
            || row.creditB != 0 || row.creditC != 0 || row.now.owes();
        if (active)
            rows << row;
    }
    // Those owing longest first, then by name.
    std::stable_sort(rows.begin(), rows.end(), [](const Row &x, const Row &y) {
        if (x.now.oldestUnpaid.isValid() != y.now.oldestUnpaid.isValid())
            return x.now.oldestUnpaid.isValid();
        if (x.now.oldestUnpaid != y.now.oldestUnpaid)
            return x.now.oldestUnpaid < y.now.oldestUnpaid;
        return x.now.customer.name.compare(y.now.customer.name, Qt::CaseInsensitive) < 0;
    });

    Report r;
    ReportSection s;
    s.columns << T("reports.customer") << T("reports.phone") << T("reports.charged") << T("reports.paid")
              << T("reports.still_owed") << T("reports.credit") << T("reports.oldest_unpaid") << T("reports.days");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 6);
    Row total;
    int owing = 0, overdue = 0;
    for (const Row &row : rows) {
        const QDate oldest = row.now.oldestUnpaid;
        const qint64 age = oldest.isValid() ? oldest.daysTo(today) : 0;
        if (row.owedA != 0 || row.owedB != 0 || row.owedC != 0)
            ++owing;
        if (oldest.isValid() && age > 30)
            ++overdue;
        s.addRow(QStringList() << (row.now.customer.active ? row.now.customer.name
                                                           : T("reports.inactive_customer").arg(row.now.customer.name))
                               << row.now.customer.phone << debt(row.chargedA, row.chargedB, row.chargedC)
                               << received(row.paidA, row.paidB, row.paidC) << debt(row.owedA, row.owedB, row.owedC)
                               << received(row.creditA, row.creditB, row.creditC)
                               << (oldest.isValid() ? toDateText(oldest) : QString())
                               << (oldest.isValid() ? QString::number(age) : QString()));
        total.chargedA = checkedAdd(total.chargedA, row.chargedA);
        total.chargedB = checkedAdd(total.chargedB, row.chargedB);
        total.chargedC = checkedAdd(total.chargedC, row.chargedC);
        total.paidA = checkedAdd(total.paidA, row.paidA);
        total.paidB = checkedAdd(total.paidB, row.paidB);
        total.paidC = checkedAdd(total.paidC, row.paidC);
        total.owedA = checkedAdd(total.owedA, row.owedA);
        total.owedB = checkedAdd(total.owedB, row.owedB);
        total.owedC = checkedAdd(total.owedC, row.owedC);
        total.creditA = checkedAdd(total.creditA, row.creditA);
        total.creditB = checkedAdd(total.creditB, row.creditB);
        total.creditC = checkedAdd(total.creditC, row.creditC);
    }
    s.addRow(QStringList() << T("reports.total") << QString() << debt(total.chargedA, total.chargedB, total.chargedC)
                           << received(total.paidA, total.paidB, total.paidC)
                           << debt(total.owedA, total.owedB, total.owedC)
                           << received(total.creditA, total.creditB, total.creditC) << QString() << QString(),
             true);
    r.sections << s;
    r.summary << T("reports.customers_owing", owing).arg(debt(total.owedA, total.owedB, total.owedC))
              << T("reports.customers_overdue", overdue);
    r.notes << T("reports.customer_balances_note");
    return r;
}

// --- RS-5 Price comparison ---

Report ReportService::priceComparison(const ReportOptions &o) const
{
    Report r;
    if (o.ingredientId == 0) {
        r.summary << T("reports.choose_ingredient");
        return r;
    }
    const Ingredient ingredient = m_ingredients.get(o.ingredientId);
    const Currency home = m_currencies.home();
    ReportSection s;
    s.title = ingredient.name;
    s.columns << T("reports.supplier") << T("reports.item") << T("reports.pack_holds") << T("reports.last_price") << T("reports.per_unit_home_currency")
              << T("reports.since");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 5);
    const QList<SupplierItem> items = m_suppliers.compare(o.ingredientId);
    for (const SupplierItem &item : items) {
        const Currency currency = m_currencies.find(item.lastCurrency);
        s.addRow(QStringList() << item.supplierName << item.description() << formatQuantity(item.packSize, item.unit)
                               << formatMoney(item.lastPrice, currency, MoneyLabel::Code)
                               << T("reports.per").arg(money(item.homePricePerUnit()), item.unit.symbol)
                               << toDateText(item.lastPriceDate));
    }
    r.sections << s;
    r.summary << (items.isEmpty() ? T("reports.no_supplier_has_price_for").arg(ingredient.name)
                                  : T("reports.cheapest_first_at_exchange_rate"));
    Q_UNUSED(home);
    return r;
}

// --- Dashboard ---

Dashboard ReportService::dashboard() const
{
    Dashboard d;
    const QDate today = localToday(m_clock);
    auto current = [](RevenueComparison *c, const SalesFigures &f) {
        c->current = f.revenue();
        c->currentB = f.revenueB;
        c->currentC = f.revenueC;
        c->currentHasB = f.hasRevenueB();
    };
    current(&d.today, salesFigures(today, today));
    d.today.previous = salesFigures(today.addDays(-1), today.addDays(-1)).revenue();
    const QDate weekStart = groupStart(today, Grouping::Week);
    current(&d.week, salesFigures(weekStart, today));
    d.week.previous = salesFigures(weekStart.addDays(-7), today.addDays(-7)).revenue();
    const QDate monthStart(today.year(), today.month(), 1);
    const SalesFigures month = salesFigures(monthStart, today);
    current(&d.month, month);
    d.month.previous = salesFigures(monthStart.addMonths(-1), today.addMonths(-1)).revenue();
    d.monthDishRevenue = month.dishRevenue;
    d.monthFoodCost = month.cost;
    d.lowStock = m_stock.lowStock();
    d.payablesDue = m_payments.dueBy(today.addDays(7));
    for (const PriceChange &c : m_receipts.priceChanges(today.addDays(-29), today, true)) {
        if (c.priceChange > 0)
            d.priceRises << c;
    }
    const QDate first = m_sales.firstSalesDate();
    if (first.isValid()) {
        const QDate from = qMax(first, today.addDays(-30));
        const QDate to = today.addDays(-1);
        if (from <= to)
            d.missingSalesDays = m_sales.daysWithoutSales(from, to);
    }
    for (const StockCount &c : m_counts.list()) {
        if (!c.posted)
            ++d.draftCounts;
    }
    for (const PurchaseOrder &o : m_orders.list()) {
        if (o.status == OrderStatus::Draft)
            ++d.draftOrders;
        else if (o.status == OrderStatus::Sent || o.status == OrderStatus::PartlyReceived)
            ++d.openOrders;
    }
    for (const CustomerBalance &b : m_customers.balances(true)) {
        if (b.oldestUnpaid.isValid() && b.oldestUnpaid.daysTo(today) > 30)
            d.overdueCustomers << b;
    }
    std::stable_sort(d.overdueCustomers.begin(), d.overdueCustomers.end(),
                     [](const CustomerBalance &x, const CustomerBalance &y) { return x.oldestUnpaid < y.oldestUnpaid; });
    return d;
}

} // namespace rm
