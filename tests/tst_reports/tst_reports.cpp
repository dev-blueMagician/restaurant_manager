// Build step 6: the reports, the dashboard and supplier tiers (section 9).

#include "clock.h"
#include "currencies.h"
#include "error.h"
#include "expenses.h"
#include "ingredients.h"
#include "lists.h"
#include "menu.h"
#include "orders.h"
#include "payments.h"
#include "receipts.h"
#include "reports.h"
#include "sales.h"
#include "services.h"
#include "stock.h"
#include "stockcount.h"
#include "suppliers.h"
#include "testsupport.h"

#include <QScopedPointer>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;
using namespace rm::test;

namespace {

const qint64 kKg = 1000000;
const qint64 kLitre = 1000000;
const qint64 kPack = 1000;

QDate day(int month, int d)
{
    return QDate(2026, month, d);
}

} // namespace

class TestReports : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void periods();
    void salesSummary();
    void dishPerformance();
    void categoryPerformance();
    void profitSummary();
    void stockOnHand();
    void lowStock();
    void usage();
    void theoreticalVsActual();
    void waste();
    void purchasePrices();
    void movementHistory();
    void supplierRanking();
    void spendTrend();
    void supplierTiers();
    void dashboard();
    void exports();
    void everyReportRuns();

private:
    Services &s() { return *m_services; }
    qint64 listId(ListKind kind, const QString &name);
    void postCounts();
    Report run(ReportId id, const QDate &from, const QDate &to, qint64 ingredientId = 0, qint64 supplierId = 0,
               Grouping grouping = Grouping::Day);
    void sell(const QDate &date, const QList<QPair<qint64, qint64>> &lines, qint64 other = 0);

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock; // 2026-11-15, a Sunday
    QScopedPointer<Services> m_services;
    qint64 m_noodles = 0;
    qint64 m_oil = 0;
    qint64 m_farm = 0;
    qint64 m_global = 0;
    qint64 m_soup = 0;
    qint64 m_tea = 0;
    qint64 m_dessert = 0;
    qint64 m_wasteId = 0;
};

void TestReports::initTestCase()
{
    useFastPasswordHashing();
}

qint64 TestReports::listId(ListKind kind, const QString &name)
{
    for (const ListItem &item : s().lists().items(kind, true)) {
        if (item.name == name)
            return item.id;
    }
    return 0;
}

void TestReports::sell(const QDate &date, const QList<QPair<qint64, qint64>> &lines, qint64 other)
{
    SalesDayInput in;
    in.date = date;
    for (const auto &l : lines) {
        SalesLineInput line;
        line.dishId = l.first;
        line.quantity = l.second;
        line.unitPrice = s().menu().dish(l.first).price;
        in.lines << line;
    }
    in.otherRevenue = other;
    in.otherNote = other != 0 ? QStringLiteral("Catering") : QString();
    s().sales().save(in);
}

void TestReports::init()
{
    m_dir.reset(new QTemporaryDir);
    QVERIFY(m_dir->isValid());
    m_clock = FakeClock();
    m_services.reset(new Services(m_dir->path(), m_clock));
    AccountService::NewAccount account;
    account.restaurantName = QStringLiteral("Golden Dragon");
    account.homeCurrency = commonCurrencies().first(); // TWD, no decimals
    account.username = QStringLiteral("manager");
    account.password = QStringLiteral("dumplings 42");
    account.passwordAgain = account.password;
    s().account().createAccount(account);

    Ingredient noodles;
    noodles.name = QStringLiteral("Noodles");
    noodles.displayUnit = QStringLiteral("kg");
    noodles.categoryId = listId(ListKind::IngredientCategory, QStringLiteral("Dry goods"));
    noodles.locationId = listId(ListKind::Location, QStringLiteral("Freezer"));
    m_noodles = s().ingredients().create(noodles);
    Ingredient oil;
    oil.name = QStringLiteral("Oil");
    oil.baseUnit = BaseUnit::Millilitre;
    oil.displayUnit = QStringLiteral("L");
    oil.categoryId = listId(ListKind::IngredientCategory, QStringLiteral("Sauces and condiments"));
    oil.reorderLevel = 3 * kLitre;
    m_oil = s().ingredients().create(oil);

    Supplier farm;
    farm.name = QStringLiteral("Fresh Farm");
    farm.currency = QStringLiteral("TWD");
    farm.paymentTerms = 30;
    farm.rating = 4;
    m_farm = s().suppliers().create(farm);
    Supplier global;
    global.name = QStringLiteral("Global Foods");
    global.currency = QStringLiteral("TWD");
    global.paymentTerms = 14;
    m_global = s().suppliers().create(global);
    SupplierItem bag;
    bag.supplierId = m_farm;
    bag.ingredientId = m_noodles;
    bag.pack = QStringLiteral("Bag 10 kg");
    bag.packSize = 10 * kKg;
    const qint64 bagId = s().suppliers().addItem(bag);
    SupplierItem bottle;
    bottle.supplierId = m_global;
    bottle.ingredientId = m_oil;
    bottle.pack = QStringLiteral("Bottle 1 L");
    bottle.packSize = kLitre;
    const qint64 bottleId = s().suppliers().addItem(bottle);

    // Ordered from Fresh Farm for 2 November, delivered on the 1st: on time.
    PurchaseOrder order;
    order.supplierId = m_farm;
    order.orderDate = day(10, 30);
    order.expectedDate = day(11, 2);
    order.currency = QStringLiteral("TWD");
    OrderLine orderLine;
    orderLine.itemId = bagId;
    orderLine.packs = 2 * kPack;
    orderLine.price = 500;
    order.lines << orderLine;
    const qint64 orderId = s().orders().create(order);
    s().orders().markSent(orderId);

    ReceiptInput in;
    in.supplierId = m_farm;
    in.orderId = orderId;
    in.date = day(11, 1);
    in.invoiceDate = in.date;
    in.invoiceNumber = QStringLiteral("FF-1");
    in.currency = QStringLiteral("TWD");
    in.rate = kRateOne;
    ReceiptLineInput line;
    line.itemId = bagId;
    line.orderLineId = s().orders().get(orderId).lines.first().id;
    line.packs = 2 * kPack;
    line.price = 500; // 20 kg for NT$ 1,000: 50 a kg
    in.lines << line;
    s().receipts().post(in);

    in = ReceiptInput();
    in.supplierId = m_global;
    in.date = day(11, 3);
    in.invoiceDate = in.date;
    in.invoiceNumber = QStringLiteral("GF-1");
    in.currency = QStringLiteral("TWD");
    in.rate = kRateOne;
    line = ReceiptLineInput();
    line.itemId = bottleId;
    line.packs = kPack;
    line.price = 250;
    in.lines << line;
    s().receipts().post(in);
    in.date = day(11, 8);
    in.invoiceDate = in.date;
    in.invoiceNumber = QStringLiteral("GF-2");
    in.lines.first().price = 300; // +20%
    const qint64 second = s().receipts().post(in);
    ReturnInput ret;
    ret.receiptLineId = s().receipts().get(second).lines.first().id;
    ret.date = day(11, 9);
    ret.quantity = kLitre / 2; // credit 150
    ret.reason = QStringLiteral("Leaking");
    s().receipts().postReturn(ret);

    const qint64 mains = s().menu().categories().at(1).id;
    const qint64 desserts = s().menu().categories().at(2).id;
    const qint64 drinks = s().menu().categories().at(3).id;
    Dish soup;
    soup.name = QStringLiteral("Noodle soup");
    soup.categoryId = mains;
    soup.price = 150;
    RecipeLine recipe;
    recipe.componentId = m_noodles;
    recipe.quantity = 200000; // 200 g: NT$ 10
    soup.lines << recipe;
    m_soup = s().menu().createDish(soup);
    Dish tea;
    tea.name = QStringLiteral("Tea");
    tea.categoryId = drinks;
    tea.price = 40;
    m_tea = s().menu().createDish(tea);
    Dish dessert;
    dessert.name = QStringLiteral("Mango pudding");
    dessert.categoryId = desserts;
    dessert.price = 100;
    m_dessert = s().menu().createDish(dessert);

    sell(day(11, 10), QList<QPair<qint64, qint64>>() << qMakePair(m_soup, qint64(10)) << qMakePair(m_tea, qint64(5)));
    sell(day(11, 12),
         QList<QPair<qint64, qint64>>() << qMakePair(m_soup, qint64(4)) << qMakePair(m_tea, qint64(20))
                                        << qMakePair(m_dessert, qint64(1)),
         300);

    m_wasteId = s().stock().takeOut(m_noodles, day(11, 13), MovementKind::Waste, kKg,
                                    listId(ListKind::WasteReason, QStringLiteral("Spoiled")), QString());
    s().stock().takeOut(m_noodles, day(11, 13), MovementKind::StaffMeal, kKg / 2, 0, QString());

    ExpenseInput rent;
    rent.date = day(11, 5);
    rent.categoryId = listId(ListKind::ExpenseCategory, QStringLiteral("Rent"));
    rent.description = QStringLiteral("Rent for November");
    rent.currency = QStringLiteral("TWD");
    rent.amount = 1000;
    s().expenses().record(rent);

    PaymentInput pay;
    pay.supplierId = m_farm;
    pay.date = day(11, 14);
    pay.currency = QStringLiteral("TWD");
    pay.amount = 600;
    s().payments().record(pay);
}

void TestReports::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

void TestReports::postCounts()
{
    // A count of everything at the end of 31 October (nothing then), and one today that finds 0.5 kg of noodles
    // missing.
    const qint64 opening = s().counts().create(day(10, 31), CountScope::All, 0, QString());
    s().counts().post(opening);
    const qint64 closing = s().counts().create(day(11, 15), CountScope::All, 0, QString());
    s().counts().setCounted(closing, m_noodles, true, 15200000);
    s().counts().post(closing);
}

Report TestReports::run(ReportId id, const QDate &from, const QDate &to, qint64 ingredientId, qint64 supplierId,
                        Grouping grouping)
{
    ReportOptions o;
    o.period.from = from;
    o.period.to = to;
    o.ingredientId = ingredientId;
    o.supplierId = supplierId;
    o.grouping = grouping;
    return s().reports().run(id, o);
}

// --- Periods ---

void TestReports::periods()
{
    const QDate today = localToday(m_clock);
    QCOMPARE(today, day(11, 15));
    ReportPeriod p = presetPeriod(PeriodPreset::Today, today);
    QCOMPARE(p.from, today);
    p = presetPeriod(PeriodPreset::ThisWeek, today);
    QCOMPARE(p.from, day(11, 9));
    QCOMPARE(p.to, today);
    QCOMPARE(previousPeriod(p).from, day(11, 2));
    QCOMPARE(previousPeriod(p).to, day(11, 8));
    p = presetPeriod(PeriodPreset::ThisMonth, today);
    QCOMPARE(p.from, day(11, 1));
    QCOMPARE(previousPeriod(p).from, day(10, 17)); // the same 15 days before
    p = presetPeriod(PeriodPreset::LastMonth, today);
    QCOMPARE(p.from, day(10, 1));
    QCOMPARE(p.to, day(10, 31));
    QCOMPARE(previousPeriod(p).from, day(9, 1));
    QCOMPARE(previousPeriod(p).to, day(9, 30));
    p = presetPeriod(PeriodPreset::ThisYear, today);
    QCOMPARE(p.from, QDate(2026, 1, 1));
    ReportPeriod year;
    year.from = QDate(2026, 1, 1);
    year.to = QDate(2026, 12, 31);
    QCOMPARE(previousPeriod(year).from, QDate(2025, 1, 1));
    QCOMPARE(previousPeriod(year).to, QDate(2025, 12, 31));
    QCOMPARE(periodText(p), QStringLiteral("2026-01-01 to 2026-11-15"));

    QCOMPARE(groupStart(today, Grouping::Week), day(11, 9));
    QCOMPARE(groupStart(today, Grouping::Month), day(11, 1));
    QCOMPARE(groupLabel(day(11, 9), Grouping::Week), QStringLiteral("Week of 2026-11-09"));
    QCOMPARE(groupLabel(day(11, 1), Grouping::Month), QStringLiteral("2026-11"));

    // A period that ends before it starts is refused.
    QVERIFY_EXCEPTION_THROWN(run(ReportId::SalesSummary, today, today.addDays(-1)), Error);
}

// --- Performance ---

void TestReports::salesSummary()
{
    const Report r = run(ReportId::SalesSummary, day(11, 9), day(11, 15));
    QCOMPARE(r.title, QStringLiteral("RP-1 Sales summary"));
    QCOMPARE(r.subtitle, QStringLiteral("2026-11-09 to 2026-11-15"));
    const ReportSection &sec = r.sections.first();
    QCOMPARE(sec.rows.size(), 8); // 7 days and the total
    QCOMPARE(sec.rows.at(1), QStringList() << QStringLiteral("2026-11-10") << QStringLiteral("1") << QStringLiteral("15")
                                         << QStringLiteral("NT$ 1,700") << QStringLiteral("NT$ 0")
                                         << QStringLiteral("NT$ 1,700") << QStringLiteral("NT$ 100")
                                         << QStringLiteral("5.88%"));
    QCOMPARE(sec.rows.at(3).at(5), QStringLiteral("NT$ 1,800")); // 1,500 of dishes and 300 other
    QCOMPARE(sec.rows.last(), QStringList() << QStringLiteral("Total") << QStringLiteral("2") << QStringLiteral("40")
                                          << QStringLiteral("NT$ 3,200") << QStringLiteral("NT$ 300")
                                          << QStringLiteral("NT$ 3,500") << QStringLiteral("NT$ 140")
                                          << QStringLiteral("4.38%"));
    QCOMPARE(sec.boldRows, QList<int>() << 7);
    QCOMPARE(r.chart.kind, ReportChart::Bars);
    QCOMPARE(r.chart.labels.size(), 7);
    QCOMPARE(r.chart.series.first().at(1), 1700LL);
    QVERIFY2(r.summary.first().contains(QStringLiteral("The previous period, 2026-11-02 to 2026-11-08, had NT$ 0: n/a.")),
             qPrintable(r.summary.first()));
    QVERIFY(r.summary.at(1).contains(QStringLiteral("average revenue per day entered: NT$ 1,750")));

    // By week, for the month: the first week starts on 26 October.
    const Report weeks = run(ReportId::SalesSummary, day(11, 1), day(11, 15), 0, 0, Grouping::Week);
    QCOMPARE(weeks.sections.first().rows.size(), 4);
    QCOMPARE(weeks.sections.first().rows.first().first(), QStringLiteral("Week of 2026-10-26"));
    QCOMPARE(weeks.sections.first().rows.at(2).at(5), QStringLiteral("NT$ 3,500"));

    // Against the week before, once that has sales too.
    sell(day(11, 3), QList<QPair<qint64, qint64>>() << qMakePair(m_tea, qint64(25))); // NT$ 1,000
    const Report again = run(ReportId::SalesSummary, day(11, 9), day(11, 15));
    QVERIFY2(again.summary.first().contains(QStringLiteral("had NT$ 1,000: +250%")), qPrintable(again.summary.first()));
}

void TestReports::dishPerformance()
{
    const QList<DishFigures> dishes = s().reports().dishFigures(day(11, 1), day(11, 15));
    QCOMPARE(dishes.size(), 3);
    QCOMPARE(dishes.at(0).name, QStringLiteral("Noodle soup"));
    QCOMPARE(dishes.at(0).portions, 14LL);
    QCOMPARE(dishes.at(0).revenue, 2100LL);
    QCOMPARE(dishes.at(0).cost, 140LL);
    // Soup sells well with a high margin; tea sells well with a low one; one pudding is unpopular but profitable.
    QCOMPARE(dishes.at(0).menuClass, MenuClass::Star);
    QCOMPARE(dishes.at(1).menuClass, MenuClass::Plowhorse);
    QCOMPARE(dishes.at(2).menuClass, MenuClass::Puzzle);

    const Report r = run(ReportId::DishPerformance, day(11, 1), day(11, 15));
    const ReportSection &sec = r.sections.first();
    QCOMPARE(sec.rows.size(), 4);
    QCOMPARE(sec.rows.at(0), QStringList() << QStringLiteral("Noodle soup") << QStringLiteral("Mains") << QStringLiteral("14")
                                         << QStringLiteral("NT$ 2,100") << QStringLiteral("65.63%")
                                         << QStringLiteral("NT$ 10") << QStringLiteral("NT$ 140")
                                         << QStringLiteral("NT$ 1,960") << QStringLiteral("6.67%") << QStringLiteral("Star"));
    QCOMPARE(sec.rows.at(1).at(8), QStringLiteral("0%")); // no recipe
    QCOMPARE(sec.rows.last().at(3), QStringLiteral("NT$ 3,200"));
    QVERIFY(r.summary.at(1).contains(QStringLiteral("Stars 1, plowhorses 1, puzzles 1, dogs 0")));
    QCOMPARE(r.chart.labels.size(), 3);

    // Dogs: unpopular, with a low margin.
    Dish cheap;
    cheap.name = QStringLiteral("Plain rice");
    cheap.categoryId = s().menu().categories().at(1).id;
    cheap.price = 10;
    const qint64 rice = s().menu().createDish(cheap);
    sell(day(11, 11), QList<QPair<qint64, qint64>>() << qMakePair(rice, qint64(1)));
    for (const DishFigures &d : s().reports().dishFigures(day(11, 1), day(11, 15))) {
        if (d.dishId == rice)
            QCOMPARE(d.menuClass, MenuClass::Dog);
    }
}

void TestReports::categoryPerformance()
{
    const Report r = run(ReportId::CategoryPerformance, day(11, 1), day(11, 15));
    const ReportSection &sec = r.sections.first();
    QCOMPARE(sec.rows.size(), 4);
    QCOMPARE(sec.rows.at(0).first(), QStringLiteral("Mains"));
    QCOMPARE(sec.rows.at(1).first(), QStringLiteral("Drinks"));
    QCOMPARE(sec.rows.at(1).at(3), QStringLiteral("NT$ 1,000"));
    QCOMPARE(sec.rows.at(2).first(), QStringLiteral("Desserts"));
    QCOMPARE(sec.rows.last().at(6), QStringLiteral("NT$ 3,060"));
}

void TestReports::profitSummary()
{
    Report r = run(ReportId::ProfitSummary, day(11, 1), day(11, 15));
    ReportSection sec = r.sections.first();
    QStringList lines, amounts;
    for (const QStringList &row : sec.rows) {
        lines << row.at(0);
        amounts << row.at(1);
    }
    QCOMPARE(lines, QStringList() << QStringLiteral("Dish sales") << QStringLiteral("Other revenue")
                                  << QStringLiteral("Revenue") << QStringLiteral("Food cost from recipes")
                                  << QStringLiteral("Gross profit") << QStringLiteral("Waste")
                                  << QStringLiteral("Expenses: Rent") << QStringLiteral("Operating result"));
    QCOMPARE(amounts, QStringList() << QStringLiteral("NT$ 3,200") << QStringLiteral("NT$ 300")
                                    << QStringLiteral("NT$ 3,500") << QStringLiteral("NT$ -140")
                                    << QStringLiteral("NT$ 3,360") << QStringLiteral("NT$ -50")
                                    << QStringLiteral("NT$ -1,000") << QStringLiteral("NT$ 2,310"));
    QCOMPARE(r.sections.at(1).rows.at(0).at(1), QStringLiteral("NT$ 25")); // staff meals
    QCOMPARE(r.sections.size(), 2); // no counts, so no actual food cost
    QVERIFY(r.notes.first().contains(QStringLiteral("2026-10-31")));

    postCounts();
    r = run(ReportId::ProfitSummary, day(11, 1), day(11, 15));
    QCOMPARE(r.sections.size(), 3);
    sec = r.sections.at(2);
    QCOMPARE(sec.rows.at(0).at(1), QStringLiteral("NT$ 0"));     // opening stock
    QCOMPARE(sec.rows.at(1).at(1), QStringLiteral("NT$ 1,412")); // 1,000 + 250 + 300 - the return at cost, 138
    QCOMPARE(sec.rows.at(2).at(1), QStringLiteral("NT$ -1,172")); // closing: noodles 760, oil 412
    QCOMPARE(sec.rows.at(3).at(1), QStringLiteral("NT$ 240"));
    QCOMPARE(sec.rows.at(4).at(1), QStringLiteral("NT$ 215")); // 140 + 50 + 25
    QCOMPARE(sec.rows.at(5).at(1), QStringLiteral("NT$ 25"));  // the count's loss
    QCOMPARE(this->s().reports().stockValueAt(day(11, 15)), 1172LL);
}

// --- Materials ---

void TestReports::stockOnHand()
{
    ReportOptions o;
    Report r = s().reports().run(ReportId::StockOnHand, o);
    QCOMPARE(r.subtitle, QStringLiteral("As of 2026-11-15"));
    const ReportSection &sec = r.sections.first();
    QCOMPARE(sec.rows.size(), 5); // noodles, its total, oil, its total, the total
    QCOMPARE(sec.rows.at(0), QStringList() << QStringLiteral("Dry goods") << QStringLiteral("Noodles")
                                         << QStringLiteral("15.7 kg") << QStringLiteral("NT$ 50 per kg")
                                         << QStringLiteral("NT$ 785") << QString() << QString());
    QCOMPARE(sec.rows.at(2).at(6), QStringLiteral("Low"));
    QCOMPARE(sec.rows.last().at(4), QStringLiteral("NT$ 1,197"));
    QCOMPARE(r.chart.labels, QStringList() << QStringLiteral("Dry goods") << QStringLiteral("Sauces and condiments"));

    o.byLocation = true;
    r = s().reports().run(ReportId::StockOnHand, o);
    QCOMPARE(r.sections.first().rows.at(0).first(), QStringLiteral("Freezer"));
    QCOMPARE(r.sections.first().rows.at(2).first(), QStringLiteral("No location"));
}

void TestReports::lowStock()
{
    const Report r = s().reports().run(ReportId::LowStock, ReportOptions());
    QCOMPARE(r.sections.first().rows.size(), 1);
    QCOMPARE(r.sections.first().rows.first(), QStringList() << QStringLiteral("Oil") << QStringLiteral("1.5 L")
                                                            << QStringLiteral("3 L") << QStringLiteral("4.5 L")
                                                            << QString());
}

void TestReports::usage()
{
    const Report r = run(ReportId::Usage, day(11, 1), day(11, 15));
    const ReportSection &sec = r.sections.first();
    QCOMPARE(sec.rows.size(), 2);
    QCOMPARE(sec.rows.first(), QStringList() << QStringLiteral("Noodles") << QStringLiteral("2.8 kg") << QStringLiteral("1 kg")
                                           << QStringLiteral("0.5 kg") << QString() << QString()
                                           << QStringLiteral("4.3 kg") << QStringLiteral("NT$ 215"));
}

void TestReports::theoreticalVsActual()
{
    postCounts();
    const Report r = run(ReportId::TheoreticalVsActual, day(11, 1), day(11, 15));
    const ReportSection &sec = r.sections.first();
    QCOMPARE(sec.rows.first(), QStringList() << QStringLiteral("Noodles") << QStringLiteral("0 kg") << QStringLiteral("20 kg")
                                           << QStringLiteral("15.2 kg") << QStringLiteral("4.8 kg")
                                           << QStringLiteral("2.8 kg") << QStringLiteral("1.5 kg")
                                           << QStringLiteral("0.5 kg") << QStringLiteral("NT$ 25")
                                           << QStringLiteral("17.86%"));
    QCOMPARE(sec.rows.at(1).at(7), QStringLiteral("0 L")); // oil: nothing unexplained
    QVERIFY(r.summary.at(0).contains(QStringLiteral("count of all ingredients posted for 2026-10-31")));
    QVERIFY(r.summary.at(1).contains(QStringLiteral("count of all ingredients posted for 2026-11-15")));
    QVERIFY(r.summary.at(2).contains(QStringLiteral("NT$ 25")));

    const Report noCounts = run(ReportId::TheoreticalVsActual, day(11, 2), day(11, 14));
    QVERIFY(noCounts.summary.at(0).contains(QStringLiteral("no count")));
}

void TestReports::waste()
{
    Report r = run(ReportId::Waste, day(11, 1), day(11, 15));
    QCOMPARE(r.sections.size(), 2);
    QCOMPARE(r.sections.at(0).rows.first(), QStringList() << QStringLiteral("Spoiled") << QStringLiteral("1")
                                                          << QStringLiteral("NT$ 50"));
    QCOMPARE(r.sections.at(1).rows.first(), QStringList() << QStringLiteral("Noodles") << QStringLiteral("1 kg")
                                                          << QStringLiteral("NT$ 50"));
    QVERIFY(r.summary.first().contains(QStringLiteral("1.43% of revenue")));

    // A reversed entry no longer counts.
    s().stock().reverse(m_wasteId);
    r = run(ReportId::Waste, day(11, 1), day(11, 15));
    QCOMPARE(r.sections.at(0).rows.size(), 0);
    QCOMPARE(r.sections.at(1).rows.size(), 0);
}

void TestReports::purchasePrices()
{
    const Report r = run(ReportId::PurchasePrices, day(11, 1), day(11, 15), m_oil);
    const ReportSection &history = r.sections.first();
    QCOMPARE(history.rows.size(), 2);
    QCOMPARE(history.rows.at(0).at(2), QStringLiteral("Global Foods"));
    QCOMPARE(history.rows.at(0).at(5), QStringLiteral("NT$ 250"));
    QCOMPARE(history.rows.at(1).at(5), QStringLiteral("NT$ 300"));
    QCOMPARE(history.rows.at(1).at(6), QStringLiteral("+20%"));
    QCOMPARE(r.chart.kind, ReportChart::Lines);
    QCOMPARE(r.chart.seriesNames, QStringList() << QStringLiteral("Global Foods"));
    QCOMPARE(r.chart.series.first(), QList<qint64>() << 250 << 300);
    QCOMPARE(r.sections.at(1).rows.size(), 1); // the price change
    QCOMPARE(r.sections.at(1).rows.first().at(4), QStringLiteral("+20%"));

    // Without an ingredient, only the list of changes.
    const Report all = run(ReportId::PurchasePrices, day(11, 1), day(11, 15));
    QCOMPARE(all.sections.size(), 1);
}

void TestReports::movementHistory()
{
    const Report r = run(ReportId::MovementHistory, day(11, 1), day(11, 15), m_noodles);
    const ReportSection &sec = r.sections.first();
    QCOMPARE(sec.rows.size(), 5); // delivery, two sales, waste, staff meal
    QCOMPARE(sec.rows.last().at(0), QStringLiteral("2026-11-01"));
    QCOMPARE(sec.rows.last().at(3), QStringLiteral("20 kg"));
    QCOMPARE(sec.rows.last().at(4), QStringLiteral("NT$ 1,000"));
}

// --- Suppliers ---

void TestReports::supplierRanking()
{
    const QList<SupplierFigures> figures = s().reports().supplierFigures(day(11, 1), day(11, 15));
    QCOMPARE(figures.size(), 2);
    QCOMPARE(figures.at(1).purchases, 550LL);
    QCOMPARE(figures.at(1).returns, 150LL);
    QCOMPARE(figures.at(1).priceRises, 1);

    const Report r = run(ReportId::SupplierRanking, day(11, 1), day(11, 15));
    const ReportSection &sec = r.sections.first();
    QCOMPARE(sec.rows.size(), 3);
    QCOMPARE(sec.rows.at(0), QStringList() << QStringLiteral("Fresh Farm") << QStringLiteral("Gold") << QStringLiteral("NT$ 1,000")
                                         << QStringLiteral("71.43%") << QStringLiteral("1") << QStringLiteral("1")
                                         << QStringLiteral("NT$ 1,000") << QStringLiteral("0%") << QStringLiteral("0")
                                         << QStringLiteral("100%") << QStringLiteral("4 of 5") << QStringLiteral("TWD 400"));
    QCOMPARE(sec.rows.at(1), QStringList() << QStringLiteral("Global Foods") << QStringLiteral("Silver")
                                         << QStringLiteral("NT$ 400") << QStringLiteral("28.57%") << QStringLiteral("2")
                                         << QStringLiteral("1") << QStringLiteral("NT$ 275") << QStringLiteral("27.27%")
                                         << QStringLiteral("1") << QStringLiteral("n/a") << QString()
                                         << QStringLiteral("TWD 400"));
    QVERIFY(r.notes.first().contains(QStringLiteral("Gold at 30% or more")));
}

void TestReports::spendTrend()
{
    const Report r = run(ReportId::SpendTrend, day(10, 1), day(11, 15));
    const ReportSection &months = r.sections.at(0);
    QCOMPARE(months.columns, QStringList() << QStringLiteral("Supplier") << QStringLiteral("2026-10")
                                           << QStringLiteral("2026-11") << QStringLiteral("Total"));
    QCOMPARE(months.rows.at(0), QStringList() << QStringLiteral("Fresh Farm") << QStringLiteral("NT$ 0")
                                              << QStringLiteral("NT$ 1,000") << QStringLiteral("NT$ 1,000"));
    QCOMPARE(months.rows.at(1).at(2), QStringLiteral("NT$ 400"));
    QCOMPARE(months.rows.last().at(3), QStringLiteral("NT$ 1,400"));
    QCOMPARE(r.chart.seriesNames.size(), 2);
    const ReportSection &categories = r.sections.at(1);
    QCOMPARE(categories.rows.size(), 2);
    QCOMPARE(categories.rows.at(0), QStringList() << QStringLiteral("Fresh Farm") << QStringLiteral("Dry goods")
                                                  << QStringLiteral("NT$ 1,000") << QStringLiteral("100%"));
    QCOMPARE(categories.rows.at(1).at(2), QStringLiteral("NT$ 400"));
}

void TestReports::supplierTiers()
{
    QList<SupplierTier> tiers = s().reports().tiers();
    QCOMPARE(tiers.size(), 3);
    QCOMPARE(tiers.first().name, QStringLiteral("Gold"));
    QCOMPARE(tiers.first().minShare, 3000);
    QMap<qint64, QString> bySupplier = s().reports().supplierTiers();
    QCOMPARE(bySupplier.value(m_farm), QStringLiteral("Gold"));
    QCOMPARE(bySupplier.value(m_global), QStringLiteral("Silver"));

    SupplierTier bad;
    bad.name = QStringLiteral("Gold");
    bad.minShare = 2000;
    QList<SupplierTier> list = tiers;
    list << bad;
    QVERIFY_EXCEPTION_THROWN(s().reports().setTiers(list), Error); // the same name twice
    bad.name = QStringLiteral("Platinum");
    bad.minShare = 3000;
    list.last() = bad;
    QVERIFY_EXCEPTION_THROWN(s().reports().setTiers(list), Error); // the same share twice
    bad.minShare = 0;
    list.last() = bad;
    QVERIFY_EXCEPTION_THROWN(s().reports().setTiers(list), Error);

    SupplierTier top;
    top.name = QStringLiteral("Key supplier");
    top.minShare = 5000;
    s().reports().setTiers(QList<SupplierTier>() << top);
    QCOMPARE(s().reports().tiers().size(), 1);
    bySupplier = s().reports().supplierTiers();
    QCOMPARE(bySupplier.value(m_farm), QStringLiteral("Key supplier"));
    QVERIFY(!bySupplier.contains(m_global));
    s().reports().setTiers(QList<SupplierTier>());
    QVERIFY(s().reports().supplierTiers().isEmpty());
}

// --- The home screen ---

void TestReports::dashboard()
{
    PurchaseOrder draft;
    draft.supplierId = m_global;
    draft.orderDate = day(11, 15);
    draft.currency = QStringLiteral("TWD");
    OrderLine line;
    line.itemId = s().suppliers().items(m_global).first().id;
    line.packs = kPack;
    line.price = 300;
    draft.lines << line;
    s().orders().create(draft);
    s().counts().create(day(11, 15), CountScope::All, 0, QString());

    const Dashboard d = s().reports().dashboard();
    QCOMPARE(d.today.current, 0LL);
    QCOMPARE(d.week.current, 3500LL);
    QCOMPARE(d.week.previous, 0LL);
    QCOMPARE(d.month.current, 3500LL);
    QCOMPARE(d.monthDishRevenue, 3200LL);
    QCOMPARE(d.monthFoodCost, 140LL);
    QCOMPARE(d.lowStock.size(), 1);
    QCOMPARE(d.payablesDue.size(), 2); // Global Foods' deliveries, due on the 17th and 22nd
    QCOMPARE(d.priceRises.size(), 1);
    QCOMPARE(d.missingSalesDays, QList<QDate>() << day(11, 11) << day(11, 13) << day(11, 14));
    QCOMPARE(d.draftCounts, 1);
    QCOMPARE(d.draftOrders, 1);
    QCOMPARE(d.openOrders, 0); // the order from Fresh Farm was delivered in full
}

// --- Exports ---

void TestReports::exports()
{
    const Report r = run(ReportId::SalesSummary, day(11, 9), day(11, 15));
    const QString csv = reportCsv(r);
    const QStringList lines = csv.split(QStringLiteral("\r\n"));
    QCOMPARE(lines.at(0), QStringLiteral("RP-1 Sales summary"));
    QCOMPARE(lines.at(1), QStringLiteral("2026-11-09 to 2026-11-15"));
    QVERIFY(csv.contains(QStringLiteral("Period,Days entered,Portions,Dish sales")));
    QVERIFY(csv.contains(QStringLiteral("2026-11-10,1,15,\"NT$ 1,700\"")));
    QVERIFY(csv.contains(QStringLiteral("Total,2,40,\"NT$ 3,200\"")));

    const QString html = reportHtml(r, QStringLiteral("Golden <Dragon>"), QStringLiteral("chart"));
    QVERIFY(html.contains(QStringLiteral("Golden &lt;Dragon&gt;")));
    QVERIFY(html.contains(QStringLiteral("<img src=\"chart\">")));
    QVERIFY(html.contains(QStringLiteral("<b>NT$ 3,500</b>")));
}

void TestReports::everyReportRuns()
{
    ReportOptions o;
    o.period.from = day(1, 1);
    o.period.to = day(11, 15);
    o.ingredientId = m_noodles;
    o.supplierId = m_farm;
    for (const ReportInfo &info : reportList()) {
        for (Grouping g : { Grouping::Day, Grouping::Week, Grouping::Month }) {
            o.grouping = g;
            const Report r = s().reports().run(info.id, o);
            QVERIFY2(!r.sections.isEmpty() || !r.summary.isEmpty(), qPrintable(info.title));
            QVERIFY(r.title.startsWith(info.code));
            for (const ReportSection &section : r.sections) {
                for (const QStringList &row : section.rows)
                    QCOMPARE(row.size(), section.columns.size());
            }
            for (const QList<qint64> &series : r.chart.series)
                QCOMPARE(series.size(), r.chart.labels.size());
        }
    }

    // And on an empty database.
    QTemporaryDir emptyDir;
    Services empty(emptyDir.path(), m_clock);
    AccountService::NewAccount account;
    account.restaurantName = QStringLiteral("New place");
    account.homeCurrency = commonCurrencies().first();
    account.username = QStringLiteral("manager");
    account.password = QStringLiteral("dumplings 42");
    account.passwordAgain = account.password;
    empty.account().createAccount(account);
    o.ingredientId = 0;
    o.supplierId = 0;
    for (const ReportInfo &info : reportList())
        empty.reports().run(info.id, o);
    const Dashboard d = empty.reports().dashboard();
    QCOMPARE(d.month.current, 0LL);
    QVERIFY(d.missingSalesDays.isEmpty());
}

QTEST_GUILESS_MAIN(TestReports)
#include "tst_reports.moc"
