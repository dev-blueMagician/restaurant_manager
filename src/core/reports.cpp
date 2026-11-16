#include "reports.h"

#include "audit.h"
#include "clock.h"
#include "csv.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "expenses.h"
#include "ingredients.h"
#include "lists.h"
#include "menu.h"
#include "money.h"
#include "orders.h"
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
        return ReportService::tr("n/a");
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
        return ReportService::tr("Today");
    case PeriodPreset::ThisWeek:
        return ReportService::tr("This week");
    case PeriodPreset::ThisMonth:
        return ReportService::tr("This month");
    case PeriodPreset::LastMonth:
        return ReportService::tr("Last month");
    case PeriodPreset::ThisYear:
        return ReportService::tr("This year");
    case PeriodPreset::Custom:
        break;
    }
    return ReportService::tr("Custom dates");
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
    return ReportService::tr("%1 to %2").arg(toDateText(period.from), toDateText(period.to));
}

QString groupingName(Grouping grouping)
{
    switch (grouping) {
    case Grouping::Day:
        return ReportService::tr("By day");
    case Grouping::Week:
        return ReportService::tr("By week");
    case Grouping::Month:
        break;
    }
    return ReportService::tr("By month");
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
        return ReportService::tr("Week of %1").arg(toDateText(start));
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
                     .arg(esc(ReportService::tr("Nothing in this period.")));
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
    const QString performance = ReportService::tr("Performance");
    const QString materials = ReportService::tr("Materials");
    const QString suppliers = ReportService::tr("Suppliers");
    QList<ReportInfo> list;
    //       id                               code     title                                                group        period grouping ingr.  supp.  loc.
    list << ReportInfo{ ReportId::SalesSummary, QStringLiteral("RP-1"), ReportService::tr("Sales summary"), performance,
                        true, true, false, false, false }
         << ReportInfo{ ReportId::DishPerformance, QStringLiteral("RP-2"), ReportService::tr("Dish performance and menu engineering"),
                        performance, true, false, false, false, false }
         << ReportInfo{ ReportId::CategoryPerformance, QStringLiteral("RP-3"), ReportService::tr("Category performance"),
                        performance, true, false, false, false, false }
         << ReportInfo{ ReportId::ProfitSummary, QStringLiteral("RP-4"), ReportService::tr("Profit summary"), performance,
                        true, false, false, false, false }
         << ReportInfo{ ReportId::StockOnHand, QStringLiteral("RM-1"), ReportService::tr("Stock on hand and value"),
                        materials, false, false, false, false, true }
         << ReportInfo{ ReportId::LowStock, QStringLiteral("RM-1"), ReportService::tr("Low stock"), materials, false,
                        false, false, false, false }
         << ReportInfo{ ReportId::Usage, QStringLiteral("RM-2"), ReportService::tr("Ingredient usage"), materials, true,
                        false, false, false, false }
         << ReportInfo{ ReportId::TheoreticalVsActual, QStringLiteral("RM-3"),
                        ReportService::tr("Theoretical against actual usage"), materials, true, false, false, false, false }
         << ReportInfo{ ReportId::Waste, QStringLiteral("RM-4"), ReportService::tr("Waste"), materials, true, false, false,
                        false, false }
         << ReportInfo{ ReportId::PurchasePrices, QStringLiteral("RM-5"), ReportService::tr("Purchase prices"), materials,
                        true, false, true, false, false }
         << ReportInfo{ ReportId::MovementHistory, QStringLiteral("RM-6"), ReportService::tr("Movement history"), materials,
                        true, false, true, false, false }
         << ReportInfo{ ReportId::SupplierRanking, QStringLiteral("RS-1"), ReportService::tr("Supplier ranking and tiers"),
                        suppliers, true, false, false, false, false }
         << ReportInfo{ ReportId::SpendTrend, QStringLiteral("RS-3"), ReportService::tr("Spend trend"), suppliers, true,
                        false, false, false, false }
         << ReportInfo{ ReportId::SupplierStatement, QStringLiteral("RS-4"), ReportService::tr("Supplier statement"),
                        suppliers, true, false, false, true, false }
         << ReportInfo{ ReportId::PriceComparison, QStringLiteral("RS-5"), ReportService::tr("Price comparison"),
                        suppliers, false, false, true, false, false };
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
        return ReportService::tr("Star");
    case MenuClass::Plowhorse:
        return ReportService::tr("Plowhorse");
    case MenuClass::Puzzle:
        return ReportService::tr("Puzzle");
    case MenuClass::Dog:
        return ReportService::tr("Dog");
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
                             ListService &lists, const Clock &clock)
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
    , m_clock(clock)
{
}

QString ReportService::money(qint64 minor) const
{
    return formatMoney(minor, m_currencies.home());
}

Report ReportService::run(ReportId id, const ReportOptions &o) const
{
    const ReportInfo info = reportInfo(id);
    if (info.usesPeriod && !o.period.isValid())
        throw Error(tr("Choose a period whose start isn't after its end."));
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
    }
    r.title = QStringLiteral("%1 %2").arg(info.code, info.title);
    if (r.subtitle.isEmpty())
        r.subtitle = info.usesPeriod ? periodText(o.period)
                                     : tr("As of %1").arg(toDateText(localToday(m_clock)));
    return r;
}

// --- Figures ---

SalesFigures ReportService::salesFigures(const QDate &from, const QDate &to) const
{
    SalesFigures f;
    Query days(m_db, QStringLiteral("SELECT count(*), coalesce(sum(other_revenue), 0) FROM sales_days "
                                    "WHERE business_date >= :from AND business_date <= :to"));
    bindPeriod(days, from, to);
    days.exec();
    if (days.next()) {
        f.days = int(days.int64(0));
        f.otherRevenue = days.int64(1);
    }
    Query lines(m_db, QStringLiteral("SELECT coalesce(sum(revenue), 0), coalesce(sum(cost), 0), "
                                     "coalesce(sum(quantity), 0) FROM sales_lines "
                                     "WHERE business_date >= :from AND business_date <= :to"));
    bindPeriod(lines, from, to);
    lines.exec();
    if (lines.next()) {
        f.dishRevenue = lines.int64(0);
        f.cost = lines.int64(1);
        f.portions = lines.int64(2);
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
            throw Error(tr("Give each tier a name."));
        if (t.name.size() > 40)
            throw Error(tr("A tier's name can have at most 40 characters."));
        if (t.minShare <= 0 || t.minShare > 10000)
            throw Error(tr("The share of spend for %1 must be above 0% and at most 100%.").arg(t.name));
        if (names.contains(t.name.toLower()))
            throw Error(tr("There are two tiers called %1.").arg(t.name));
        if (shares.contains(t.minShare))
            throw Error(tr("Two tiers start at %1.").arg(pct(t.minShare)));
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
        qint64 other = 0, revenue = 0, cost = 0, portions = 0;
    };
    QMap<QDate, Day> days;
    Query q(m_db, QStringLiteral("SELECT d.business_date, d.other_revenue, "
                                 "(SELECT coalesce(sum(revenue), 0) FROM sales_lines l WHERE l.business_date = d.business_date), "
                                 "(SELECT coalesce(sum(cost), 0) FROM sales_lines l WHERE l.business_date = d.business_date), "
                                 "(SELECT coalesce(sum(quantity), 0) FROM sales_lines l WHERE l.business_date = d.business_date) "
                                 "FROM sales_days d WHERE d.business_date >= :from AND d.business_date <= :to"));
    bindPeriod(q, o.period.from, o.period.to);
    q.exec();
    while (q.next()) {
        Day d;
        d.other = q.int64(1);
        d.revenue = q.int64(2);
        d.cost = q.int64(3);
        d.portions = q.int64(4);
        days.insert(fromDateText(q.text(0)), d);
    }

    Report r;
    ReportSection s;
    s.columns << tr("Period") << tr("Days entered") << tr("Portions") << tr("Dish sales") << tr("Other revenue")
              << tr("Revenue") << tr("Food cost") << tr("Food cost %");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = tr("Revenue");
    r.chart.seriesNames << tr("Revenue");
    r.chart.series << QList<qint64>();
    r.chart.decimals = home.decimals;
    r.chart.unit = home.symbol;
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
            ++entered;
        }
        s.addRow(QStringList() << groupLabel(start, o.grouping) << QString::number(entered) << QString::number(sum.portions)
                               << money(sum.revenue) << money(sum.other) << money(sum.revenue + sum.other)
                               << money(sum.cost) << (sum.revenue > 0 ? pct(share(sum.cost, sum.revenue)) : QString()));
        r.chart.labels << groupLabel(start, o.grouping);
        r.chart.series[0] << sum.revenue + sum.other;
        total.other += sum.other;
        total.revenue += sum.revenue;
        total.cost += sum.cost;
        total.portions += sum.portions;
        totalDays += entered;
    }
    s.addRow(QStringList() << tr("Total") << QString::number(totalDays) << QString::number(total.portions)
                           << money(total.revenue) << money(total.other) << money(total.revenue + total.other)
                           << money(total.cost) << (total.revenue > 0 ? pct(share(total.cost, total.revenue)) : QString()),
             true);
    r.sections << s;

    const ReportPeriod before = previousPeriod(o.period);
    const SalesFigures previous = salesFigures(before.from, before.to);
    const qint64 revenue = total.revenue + total.other;
    r.summary << tr("Revenue %1. The previous period, %2, had %3: %4.")
                     .arg(money(revenue), periodText(before), money(previous.revenue()), change(revenue, previous.revenue()));
    r.summary << tr("Portions sold: %1 (previous period %2). Sales entered on %3 of %4 days; average revenue per day "
                    "entered: %5.")
                     .arg(total.portions)
                     .arg(previous.portions)
                     .arg(totalDays)
                     .arg(o.period.days())
                     .arg(money(totalDays > 0 ? mulDiv(revenue, 1, totalDays) : 0));
    if (total.revenue > 0)
        r.summary << tr("Food cost from recipes: %1, %2 of dish sales.").arg(money(total.cost), pct(share(total.cost, total.revenue)));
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
    s.columns << tr("Dish") << tr("Category") << tr("Portions") << tr("Revenue") << tr("Share of revenue")
              << tr("Cost per portion") << tr("Total cost") << tr("Gross profit") << tr("Food cost") << tr("Class");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 9);
    QMap<MenuClass, int> classes;
    r.chart.kind = ReportChart::Bars;
    r.chart.title = tr("Revenue by dish");
    r.chart.seriesNames << tr("Revenue");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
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
        s.addRow(QStringList() << tr("Total") << QString() << QString::number(portions) << money(revenue)
                               << QStringLiteral("100%") << money(portions > 0 ? mulDiv(cost, 1, portions) : 0)
                               << money(cost) << money(revenue - cost)
                               << (revenue > 0 ? pct(share(cost, revenue)) : QString()) << QString(),
                 true);
    r.sections << s;
    r.summary << tr("%n dish(es) sold. Revenue %1, gross profit %2.", nullptr, dishes.size())
                     .arg(money(revenue), money(revenue - cost));
    if (!dishes.isEmpty())
        r.summary << tr("Stars %1, plowhorses %2, puzzles %3, dogs %4.")
                         .arg(classes.value(MenuClass::Star))
                         .arg(classes.value(MenuClass::Plowhorse))
                         .arg(classes.value(MenuClass::Puzzle))
                         .arg(classes.value(MenuClass::Dog));
    r.notes << tr("Menu engineering: a dish is popular when it sells at least 70% of an equal share of the portions, "
                  "and has a high margin when its gross profit per portion is at least the average. Stars are popular "
                  "with a high margin, plowhorses popular with a low one, puzzles unpopular with a high one, and dogs "
                  "unpopular with a low one.");
    r.notes << tr("Costs are the food cost from each dish's recipe when its sales were saved.");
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
    s.columns << tr("Category") << tr("Dishes sold") << tr("Portions") << tr("Revenue") << tr("Share of revenue")
              << tr("Total cost") << tr("Gross profit") << tr("Food cost");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = tr("Revenue by category");
    r.chart.seriesNames << tr("Revenue");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    for (const QString &name : names) {
        const Category &c = byName[name];
        s.addRow(QStringList() << name << QString::number(c.dishes) << QString::number(c.portions) << money(c.revenue)
                               << pct(share(c.revenue, revenue)) << money(c.cost) << money(c.revenue - c.cost)
                               << (c.revenue > 0 ? pct(share(c.cost, c.revenue)) : QString()));
        r.chart.labels << name;
        r.chart.series[0] << c.revenue;
    }
    if (!names.isEmpty())
        s.addRow(QStringList() << tr("Total") << QString() << QString::number(portions) << money(revenue)
                               << QStringLiteral("100%") << money(cost) << money(revenue - cost)
                               << (revenue > 0 ? pct(share(cost, revenue)) : QString()),
                 true);
    r.sections << s;
    r.summary << tr("Revenue %1 from %n categor(ies).", nullptr, names.size()).arg(money(revenue));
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
    s.columns << tr("Line") << tr("Amount") << tr("Share of revenue");
    s.numeric = numericColumns(3, QList<int>() << 0);
    auto line = [&](const QString &name, qint64 amount, bool bold) {
        s.addRow(QStringList() << name << money(amount) << (revenue != 0 ? pct(share(amount, revenue)) : QString()), bold);
    };
    line(tr("Dish sales"), f.dishRevenue, false);
    line(tr("Other revenue"), f.otherRevenue, false);
    line(tr("Revenue"), revenue, true);
    line(tr("Food cost from recipes"), -f.cost, false);
    line(tr("Gross profit"), gross, true);
    line(tr("Waste"), -wasteValue, false);
    for (auto it = expenses.constBegin(); it != expenses.constEnd(); ++it)
        line(tr("Expenses: %1").arg(it.key()), -it.value(), false);
    line(tr("Operating result"), result, true);
    r.sections << s;

    ReportSection other;
    other.title = tr("Not in the operating result");
    other.columns << tr("Line") << tr("Amount");
    other.numeric = numericColumns(2, QList<int>() << 0);
    other.addRow(QStringList() << tr("Staff meals, at cost") << money(out.value(QStringLiteral("staff_meal"))));
    other.addRow(QStringList() << tr("Kitchen use, at cost") << money(out.value(QStringLiteral("kitchen_use"))));
    const qint64 exchange = m_payments.exchangeDifference(from, to);
    other.addRow(QStringList() << tr("Exchange gains less losses on supplier payments") << money(exchange));
    r.sections << other;

    r.summary << tr("Operating result %1 on revenue of %2.").arg(money(result), money(revenue));
    if (revenue > 0)
        r.summary << tr("Food cost from recipes is %1 of revenue.").arg(pct(share(f.cost, revenue)));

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
        a.title = tr("Actual food cost, from the counts");
        a.columns << tr("Line") << tr("Amount") << tr("Share of revenue");
        a.numeric = numericColumns(3, QList<int>() << 0);
        auto actualLine = [&](const QString &name, qint64 amount, bool bold) {
            a.addRow(QStringList() << name << money(amount) << (revenue != 0 ? pct(share(amount, revenue)) : QString()),
                     bold);
        };
        actualLine(tr("Opening stock, counted %1").arg(toDateText(opening)), openingValue, false);
        actualLine(tr("Purchases, less returns"), purchases, false);
        actualLine(tr("Closing stock, counted %1").arg(toDateText(to)), -closingValue, false);
        actualLine(tr("Actual food cost"), actual, true);
        actualLine(tr("From recipes, plus waste, staff meals and kitchen use"), recorded, false);
        actualLine(tr("Not explained by sales or recorded use"), actual - recorded, true);
        r.sections << a;
        r.summary << tr("Actual food cost from the counts: %1.").arg(money(actual));
    } else {
        r.notes << tr("The actual food cost is shown when a count of all ingredients was posted for %1 and for %2.")
                       .arg(toDateText(opening), toDateText(to));
    }
    r.notes << tr("Operating result = revenue - food cost from recipes - waste - other expenses.");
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
            key = o.byLocation ? tr("No location") : tr("No category");
        groups[key] << i;
    }
    Report r;
    ReportSection s;
    s.columns << (o.byLocation ? tr("Location") : tr("Category")) << tr("Ingredient") << tr("On hand")
              << tr("Average cost") << tr("Value") << tr("Reorder level") << tr("Status");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 6);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = o.byLocation ? tr("Stock value by location") : tr("Stock value by category");
    r.chart.seriesNames << tr("Value");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    qint64 total = 0;
    int low = 0;
    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it) {
        qint64 groupValue = 0;
        for (const Ingredient &i : it.value()) {
            QString status;
            if (i.onHand < 0)
                status = tr("Below zero");
            else if (i.isLow())
                status = tr("Low");
            if (i.isLow())
                ++low;
            s.addRow(QStringList() << it.key() << i.name << formatQuantity(i.onHand, i.unit())
                                   << (i.hasCost() ? tr("%1 per %2").arg(money(i.averageCostPerUnit()), i.unit().symbol)
                                                   : tr("no cost"))
                                   << money(i.stockValue)
                                   << (i.reorderLevel > 0 ? formatQuantity(i.reorderLevel, i.unit()) : QString())
                                   << status);
            groupValue += i.stockValue;
        }
        s.addRow(QStringList() << tr("Total %1").arg(it.key()) << QString() << QString() << QString() << money(groupValue)
                               << QString() << QString(),
                 true);
        r.chart.labels << it.key();
        r.chart.series[0] << groupValue;
        total += groupValue;
    }
    s.addRow(QStringList() << tr("Total") << QString() << QString() << QString() << money(total) << QString() << QString(),
             true);
    r.sections << s;
    r.summary << tr("Stock value %1 across %n ingredient(s); %2 at or below the reorder level.", nullptr, all.size())
                     .arg(money(total))
                     .arg(low);
    r.notes << tr("Stock is valued at weighted average cost in the home currency.");
    return r;
}

Report ReportService::lowStockReport() const
{
    Report r;
    ReportSection s;
    s.columns << tr("Ingredient") << tr("On hand") << tr("Reorder level") << tr("Suggested order")
              << tr("Preferred supplier");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 4);
    const QList<StockService::LowStock> low = m_stock.lowStock();
    for (const StockService::LowStock &l : low) {
        const Ingredient &i = l.ingredient;
        s.addRow(QStringList() << i.name << formatQuantity(i.onHand, i.unit()) << formatQuantity(i.reorderLevel, i.unit())
                               << formatQuantity(l.suggested, i.unit()) << i.supplierName);
    }
    r.sections << s;
    r.summary << (low.isEmpty() ? tr("No ingredient is at or below its reorder level.")
                                : tr("%n ingredient(s) at or below the reorder level.", nullptr, low.size()));
    r.notes << tr("The suggested order is the reorder quantity, or enough to bring the stock to twice the reorder level.");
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
    s.columns << tr("Ingredient") << tr("Sales") << tr("Waste") << tr("Staff meals") << tr("Kitchen use")
              << tr("Count differences") << tr("Total used") << tr("Value");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = tr("Value used");
    r.chart.seriesNames << tr("Value");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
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
        s.addRow(QStringList() << tr("Total") << QString() << QString() << QString() << QString() << QString() << QString()
                               << money(total),
                 true);
    r.sections << s;
    r.summary << tr("Stock used in the period: %1 at cost.").arg(money(total));
    r.notes << tr("Count differences are losses found by stock counts; a gain shows as a negative amount.");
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
    s.columns << tr("Ingredient") << tr("Opening") << tr("Received") << tr("Closing") << tr("Actual usage")
              << tr("Used by sales") << tr("Waste and other recorded use") << tr("Variance") << tr("Variance value")
              << tr("Variance %");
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
        s.addRow(QStringList() << tr("Total") << QString() << QString() << QString() << QString() << QString() << QString()
                               << QString() << money(totalValue)
                               << (salesValue > 0 ? pct(share(totalValue, salesValue)) : QString()),
                 true);
    r.sections << s;
    r.summary << (fullCountPosted(opening)
                      ? tr("Opening: the count of all ingredients posted for %1.").arg(toDateText(opening))
                      : tr("Opening: no count of all ingredients was posted for %1, so the opening is the ledger's "
                           "figure.")
                            .arg(toDateText(opening)));
    r.summary << (fullCountPosted(o.period.to)
                      ? tr("Closing: the count of all ingredients posted for %1.").arg(toDateText(o.period.to))
                      : tr("Closing: no count of all ingredients was posted for %1, so the closing is the ledger's "
                           "figure.")
                            .arg(toDateText(o.period.to)));
    r.summary << tr("Variance at cost: %1.").arg(money(totalValue));
    r.notes << tr("Actual usage = opening + received - closing. The variance is what neither sales nor recorded waste, "
                  "staff meals and kitchen use explain: over-portioning, waste that wasn't recorded, or theft. A loss is "
                  "positive. Choose a period that starts the day after one posted count and ends on the day of another.");
    return r;
}

// --- RM-4 Waste ---

Report ReportService::waste(const ReportOptions &o) const
{
    Report r;
    ReportSection byReason;
    byReason.title = tr("By reason");
    byReason.columns << tr("Reason") << tr("Entries") << tr("Value");
    byReason.numeric = numericColumns(3, QList<int>() << 0);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = tr("Waste by reason");
    r.chart.seriesNames << tr("Value");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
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
            const QString reason = q.text(0).isEmpty() ? tr("No reason") : q.text(0);
            byReason.addRow(QStringList() << reason << QString::number(q.int64(2)) << money(q.int64(1)));
            r.chart.labels << reason;
            r.chart.series[0] << q.int64(1);
            total += q.int64(1);
        }
    }
    if (!byReason.rows.isEmpty())
        byReason.addRow(QStringList() << tr("Total") << QString() << money(total), true);
    ReportSection byIngredient;
    byIngredient.title = tr("By ingredient");
    byIngredient.columns << tr("Ingredient") << tr("Quantity") << tr("Value");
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
    r.summary << (f.revenue() > 0 ? tr("Waste %1 at cost, %2 of revenue.").arg(money(total), pct(share(total, f.revenue())))
                                  : tr("Waste %1 at cost.").arg(money(total)));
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
        history.title = tr("Prices paid for %1").arg(ingredient.name);
        history.columns << tr("Date") << tr("Delivery") << tr("Supplier") << tr("Item") << tr("Price per pack")
                        << tr("Per %1, home currency").arg(unit.symbol) << tr("Change");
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
        r.chart.title = tr("Price per %1 of %2").arg(unit.symbol, ingredient.name);
        r.chart.decimals = m_currencies.home().decimals;
        r.chart.unit = m_currencies.home().symbol;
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
        r.summary << tr("%n deliver(ies) of %1 in the period.", nullptr, points.size()).arg(ingredient.name);
    } else {
        r.summary << tr("Choose an ingredient to see its price history.");
    }
    ReportSection changes;
    changes.title = tr("Price changes in the period");
    changes.columns << tr("Date") << tr("Supplier") << tr("Ingredient") << tr("Item") << tr("Change");
    changes.numeric = numericColumns(changes.columns.size(), QList<int>() << 0 << 1 << 2 << 3);
    for (const PriceChange &c : m_receipts.priceChanges(o.period.from, o.period.to, false)) {
        changes.addRow(QStringList() << toDateText(c.date) << c.supplierName << c.ingredientName << c.description
                                     << (c.priceChange > 0 ? QStringLiteral("+") : QString())
                                            + formatScaled(c.priceChange, 2, 0) + QLatin1Char('%'));
    }
    r.sections << changes;
    r.notes << tr("The price per unit includes each delivery's share of discounts and charges, at that day's rate.");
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
    s.columns << tr("Date") << tr("Ingredient") << tr("What") << tr("Quantity") << tr("Value") << tr("Note");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 2 << 5);
    const QList<Movement> movements = m_stock.movements(filter);
    for (const Movement &m : movements) {
        QString what = movementKindName(m.kind);
        if (m.reversesId != 0)
            what = tr("%1 (reversal)").arg(what);
        QString note = m.note;
        if (!m.reasonName.isEmpty())
            note = note.isEmpty() ? m.reasonName : QStringLiteral("%1: %2").arg(m.reasonName, note);
        s.addRow(QStringList() << toDateText(m.date) << m.ingredientName << what << formatQuantity(m.quantity, m.unit)
                               << money(m.value) << note);
    }
    r.sections << s;
    r.summary << tr("%n movement(s), newest first.", nullptr, movements.size());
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
    s.columns << tr("Supplier") << tr("Tier") << tr("Purchases, less returns") << tr("Share of spend")
              << tr("Deliveries") << tr("Items") << tr("Average delivery") << tr("Returns") << tr("Price rises")
              << tr("On time") << tr("Rating") << tr("Owed");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 11);
    r.chart.kind = ReportChart::Bars;
    r.chart.title = tr("Purchases by supplier");
    r.chart.seriesNames << tr("Purchases");
    r.chart.series << QList<qint64>();
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
    for (const SupplierFigures &f : figures) {
        QStringList owed;
        for (const SupplierBalance &b : m_payments.balances(f.supplierId))
            owed << formatMoney(b.balance(), m_currencies.find(b.currency), MoneyLabel::Code);
        s.addRow(QStringList() << f.name << tierBySupplier.value(f.supplierId) << money(f.net())
                               << pct(share(f.net(), total)) << QString::number(f.deliveries) << QString::number(f.items)
                               << (f.deliveries > 0 ? money(mulDiv(f.purchases, 1, f.deliveries)) : QString())
                               << (f.purchases > 0 ? pct(share(f.returns, f.purchases)) : QString())
                               << QString::number(f.priceRises)
                               << (f.withExpectedDate > 0 ? pct(share(f.onTime, f.withExpectedDate)) : tr("n/a"))
                               << (f.rating > 0 ? tr("%1 of 5").arg(f.rating) : QString())
                               << owed.join(QStringLiteral("; ")));
        r.chart.labels << f.name;
        r.chart.series[0] << f.net();
    }
    if (!figures.isEmpty())
        s.addRow(QStringList() << tr("Total") << QString() << money(total) << QStringLiteral("100%") << QString() << QString()
                               << QString() << QString() << QString() << QString() << QString() << QString(),
                 true);
    r.sections << s;
    r.summary << tr("Spend %1 with %n supplier(s), less returns.", nullptr, figures.size()).arg(money(total));
    QStringList tierText;
    for (const SupplierTier &t : tiers())
        tierText << tr("%1 at %2 or more").arg(t.name, pct(t.minShare));
    r.notes << (tierText.isEmpty() ? tr("No supplier tiers are set up; add them in Settings.")
                                   : tr("Tiers are by share of spend over the last 12 months: %1. They are the suppliers "
                                        "you buy most from, and so the ones to ask for a better price or credit.")
                                         .arg(tierText.join(QStringLiteral(", "))));
    r.notes << tr("On time is the share of deliveries against a purchase order that arrived by its expected date.");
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
    s.title = tr("Spend by month, less returns");
    s.columns << tr("Supplier");
    for (const QDate &m : months)
        s.columns << groupLabel(m, Grouping::Month);
    s.columns << tr("Total");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0);
    r.chart.kind = ReportChart::Lines;
    r.chart.title = tr("Monthly spend of the top suppliers");
    r.chart.decimals = m_currencies.home().decimals;
    r.chart.unit = m_currencies.home().symbol;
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
        cells << tr("Total");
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
    c.title = tr("Spend by supplier and ingredient category");
    c.columns << tr("Supplier") << tr("Category") << tr("Spend") << tr("Share of the supplier's spend");
    c.numeric = numericColumns(4, QList<int>() << 0 << 1);
    QMap<qint64, qint64> supplierTotals;
    for (auto it = byCategory.constBegin(); it != byCategory.constEnd(); ++it)
        supplierTotals[it.key().first] += it.value();
    QList<QStringList> categoryRows;
    for (auto it = byCategory.constBegin(); it != byCategory.constEnd(); ++it) {
        categoryRows << (QStringList() << m_suppliers.get(it.key().first).name
                                       << (it.key().second.isEmpty() ? tr("No category") : it.key().second)
                                       << money(it.value()) << pct(share(it.value(), supplierTotals.value(it.key().first))));
    }
    std::stable_sort(categoryRows.begin(), categoryRows.end(), [](const QStringList &a, const QStringList &b) {
        const int bySupplier = a.at(0).compare(b.at(0), Qt::CaseInsensitive);
        return bySupplier != 0 ? bySupplier < 0 : a.at(1).compare(b.at(1), Qt::CaseInsensitive) < 0;
    });
    for (const QStringList &row : categoryRows)
        c.addRow(row);
    r.sections << c;
    r.summary << tr("Spend %1, less returns.").arg(money(grand));
    return r;
}

// --- RS-4 Supplier statement ---

Report ReportService::supplierStatement(const ReportOptions &o) const
{
    Report r;
    if (o.supplierId == 0) {
        r.summary << tr("Choose a supplier.");
        return r;
    }
    const Statement st = m_payments.statement(o.supplierId, o.period.from, o.period.to);
    r.subtitle = tr("%1, %2").arg(st.supplierName, periodText(o.period));
    ReportSection s;
    s.columns << tr("Date") << tr("Number") << tr("Details") << tr("Currency") << tr("Owed") << tr("Paid or credited")
              << tr("Balance");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 2 << 3);
    for (auto it = st.opening.constBegin(); it != st.opening.constEnd(); ++it) {
        const Currency currency = m_currencies.find(it.key());
        s.addRow(QStringList() << toDateText(o.period.from) << QString() << tr("Opening balance") << it.key() << QString()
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
        s.addRow(QStringList() << toDateText(o.period.to) << QString() << tr("Closing balance") << it.key() << QString()
                               << QString() << formatAmount(it.value(), currency),
                 true);
        closing << formatMoney(it.value(), currency, MoneyLabel::Code);
    }
    r.sections << s;
    r.summary << tr("Closing balance: %1.").arg(closing.isEmpty() ? tr("nothing") : closing.join(QStringLiteral(", ")));
    r.notes << tr("Reversed deliveries and returns and voided payments are shown but not counted.");
    return r;
}

// --- RS-5 Price comparison ---

Report ReportService::priceComparison(const ReportOptions &o) const
{
    Report r;
    if (o.ingredientId == 0) {
        r.summary << tr("Choose an ingredient.");
        return r;
    }
    const Ingredient ingredient = m_ingredients.get(o.ingredientId);
    const Currency home = m_currencies.home();
    ReportSection s;
    s.title = ingredient.name;
    s.columns << tr("Supplier") << tr("Item") << tr("Pack holds") << tr("Last price") << tr("Per unit, home currency")
              << tr("Since");
    s.numeric = numericColumns(s.columns.size(), QList<int>() << 0 << 1 << 5);
    const QList<SupplierItem> items = m_suppliers.compare(o.ingredientId);
    for (const SupplierItem &item : items) {
        const Currency currency = m_currencies.find(item.lastCurrency);
        s.addRow(QStringList() << item.supplierName << item.description() << formatQuantity(item.packSize, item.unit)
                               << formatMoney(item.lastPrice, currency, MoneyLabel::Code)
                               << tr("%1 per %2").arg(money(item.homePricePerUnit()), item.unit.symbol)
                               << toDateText(item.lastPriceDate));
    }
    r.sections << s;
    r.summary << (items.isEmpty() ? tr("No supplier has a price for %1 yet.").arg(ingredient.name)
                                  : tr("Cheapest first, at the exchange rate of each price's date."));
    Q_UNUSED(home);
    return r;
}

// --- Dashboard ---

Dashboard ReportService::dashboard() const
{
    Dashboard d;
    const QDate today = localToday(m_clock);
    d.today.current = salesFigures(today, today).revenue();
    d.today.previous = salesFigures(today.addDays(-1), today.addDays(-1)).revenue();
    const QDate weekStart = groupStart(today, Grouping::Week);
    d.week.current = salesFigures(weekStart, today).revenue();
    d.week.previous = salesFigures(weekStart.addDays(-7), today.addDays(-7)).revenue();
    const QDate monthStart(today.year(), today.month(), 1);
    const SalesFigures month = salesFigures(monthStart, today);
    d.month.current = month.revenue();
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
    return d;
}

} // namespace rm
