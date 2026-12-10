// Build step 12: rooms and tables, bills, customers and their payments (sections 15.4 to 15.6).

#include "bills.h"
#include "clock.h"
#include "currencies.h"
#include "customers.h"
#include "db/database.h"
#include "db/migrations.h"
#include "error.h"
#include "ingredients.h"
#include "menu.h"
#include "reports.h"
#include "rooms.h"
#include "sales.h"
#include "services.h"
#include "stock.h"
#include "stockcount.h"
#include "testsupport.h"
#include "units.h"

#include <QScopedPointer>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;
using namespace rm::test;

namespace {
const qint64 kKg = 1000000; // grams are stored in thousandths
}

class TestBills : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void billArithmetic();
    void roomsAndTables();
    void billsDriveSales();
    void sheetDaysAndBillDays();
    void lockedDays();
    void unpaidBillNeedsCustomer();
    void customerPayments();
    void chosenBills();
    void voidedPayment();
    void clerkRules();
    void statement();
    void upgradeKeepsSheetSales();
    void statistics();
    void threeCurrencyArithmetic();
    void threeCurrencyBills();
    void upgradeToThreeCurrencies();

private:
    Services &s() { return *m_services; }
    QDate today() const { return localToday(m_clock); }
    BillLine rice(qint64 quantity) { return s().bills().dishLine(m_rice, quantity); }
    BillLine tea(qint64 quantity) { return s().bills().dishLine(m_tea, quantity); }
    BillInput bill(const QList<BillLine> &lines, qint64 paidA = 0, qint64 paidB = 0, qint64 customerId = 0);
    qint64 customer(const QString &name);

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
    qint64 m_riceStock = 0;
    qint64 m_rice = 0; // Fried rice: NT$ 150 | CN¥ 35.00, 200 g of rice
    qint64 m_tea = 0;  // Tea: NT$ 40 | CN¥ 9.00, no recipe
    qint64 m_hall = 0;
    qint64 m_table1 = 0;
};

void TestBills::initTestCase()
{
    useFastPasswordHashing();
}

void TestBills::init()
{
    m_dir.reset(new QTemporaryDir);
    m_clock = FakeClock();
    m_services.reset(new Services(m_dir->path(), m_clock));
    AccountService::NewAccount account;
    account.restaurantName = QStringLiteral("Golden Dragon");
    account.homeCurrency = commonCurrencies().first(); // TWD, no decimals
    account.username = QStringLiteral("manager");
    account.password = QStringLiteral("dumplings 42");
    account.passwordAgain = account.password;
    s().account().createAccount(account);
    s().currencies().add(Currency(QStringLiteral("CNY"), QStringLiteral("Chinese yuan"), QStringLiteral("CN¥"), 2));
    s().currencies().setSecond(QStringLiteral("CNY"));

    Ingredient rice;
    rice.name = QStringLiteral("Rice");
    rice.baseUnit = BaseUnit::Gram;
    rice.displayUnit = QStringLiteral("kg");
    m_riceStock = s().ingredients().create(rice);
    s().stock().addOpeningStock(m_riceStock, today().addDays(-30), 10 * kKg, 1000, QString());

    Dish d;
    d.name = QStringLiteral("Fried rice");
    d.categoryId = s().menu().categories().at(1).id;
    d.price = 150;
    d.priceB = 3500;
    RecipeLine line;
    line.componentId = m_riceStock;
    line.quantity = 200000; // 200 g
    d.lines << line;
    m_rice = s().menu().createDish(d);
    Dish t;
    t.name = QStringLiteral("Tea");
    t.categoryId = s().menu().categories().at(3).id;
    t.price = 40;
    t.priceB = 900;
    m_tea = s().menu().createDish(t);

    m_hall = s().rooms().addRoom(QStringLiteral("Main hall"));
    m_table1 = s().rooms().addTable(m_hall, QStringLiteral("1"), 4);
}

void TestBills::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

BillInput TestBills::bill(const QList<BillLine> &lines, qint64 paidA, qint64 paidB, qint64 customerId)
{
    BillInput in;
    in.date = today();
    in.roomId = m_hall;
    in.tableId = m_table1;
    in.customerId = customerId;
    in.lines = lines;
    in.paidNowA = paidA;
    in.paidNowB = paidB;
    return in;
}

qint64 TestBills::customer(const QString &name)
{
    Customer c;
    c.name = name;
    c.phone = QStringLiteral("0912 345 678");
    return s().customers().add(c);
}

void TestBills::billArithmetic()
{
    // NT$ 450 or CN¥ 100.00: one fen is worth NT$ 0.045.
    BillDue due = billDue(450, 10000, 0, 0);
    QVERIFY(!due.settled);
    QCOMPARE(due.a, 450LL);
    QCOMPARE(due.b, 10000LL);
    // Half in each currency settles it exactly (FR-M3).
    QVERIFY(billDue(450, 10000, 225, 5000).settled);
    // NT$ 1 left is CN¥ 0.22.
    due = billDue(450, 10000, 449, 0);
    QVERIFY(!due.settled);
    QCOMPARE(due.a, 1LL);
    QCOMPARE(due.b, 22LL);
    // Less than one minor unit left in either currency counts as paid.
    QVERIFY(billDue(450, 10000, 0, 9999).settled);
    QVERIFY(!billDue(450, 10000, 0, 9999).overpaid);
    QVERIFY(billDue(450, 10000, 451, 0).overpaid);
    QVERIFY(!billDue(450, 10000, 0, 10001).overpaid); // less than NT$ 1 too much
    // A bill in one currency only.
    due = billDue(450, 0, 100, 0);
    QCOMPARE(due.a, 350LL);
    QCOMPARE(due.b, 0LL);
    QVERIFY(billDue(0, 0, 0, 0).settled);
    QVERIFY(billDue(0, 0, 1, 0).overpaid);

    // A first, then B, no more than settles it.
    qint64 a = 0, b = 0;
    payTowards(450, 10000, 0, 0, 300, 10000, &a, &b);
    QCOMPARE(a, 300LL);
    QCOMPARE(b, 3333LL); // NT$ 150 is CN¥ 33.33
    QVERIFY(billDue(450, 10000, a, b).settled);
    payTowards(450, 10000, 450, 0, 100, 100, &a, &b);
    QCOMPARE(a, 0LL);
    QCOMPARE(b, 0LL);
}

void TestBills::roomsAndTables()
{
    RoomService &rooms = s().rooms();
    const qint64 room8 = rooms.addRoom(QStringLiteral("  Room   8 "));
    QCOMPARE(rooms.room(room8).name, QStringLiteral("Room 8"));
    QVERIFY_EXCEPTION_THROWN(rooms.addRoom(QStringLiteral("main HALL")), Error);
    QVERIFY_EXCEPTION_THROWN(rooms.addRoom(QString()), Error);
    QCOMPARE(rooms.rooms().size(), 2);
    rooms.moveRoom(room8, -1);
    QCOMPARE(rooms.rooms().first().id, room8);

    const qint64 a1 = rooms.addTable(room8, QStringLiteral("A1"), 2);
    rooms.addTable(room8, QStringLiteral("A2"));
    QVERIFY_EXCEPTION_THROWN(rooms.addTable(room8, QStringLiteral("a1")), Error);
    rooms.addTable(m_hall, QStringLiteral("A1")); // another room may have its own A1
    QVERIFY_EXCEPTION_THROWN(rooms.addTable(room8, QStringLiteral("B1"), -1), Error);
    rooms.updateTable(a1, QStringLiteral("A1"), 6);
    QCOMPARE(rooms.table(a1).seats, 6);
    rooms.moveTable(a1, 1);
    QCOMPARE(rooms.tables(room8).last().id, a1);
    rooms.setTableActive(a1, false);
    QCOMPARE(rooms.tables(room8).size(), 1);
    QCOMPARE(rooms.tables(room8, true).size(), 2);

    // Unused rooms and tables can be deleted; used ones can only be deactivated.
    rooms.removeTable(a1);
    s().bills().save(bill(QList<BillLine>() << tea(1), 40));
    QVERIFY(rooms.isRoomUsed(m_hall));
    QVERIFY_EXCEPTION_THROWN(rooms.removeRoom(m_hall), Error);
    QVERIFY_EXCEPTION_THROWN(rooms.removeTable(m_table1), Error);
    rooms.setRoomActive(m_hall, false);
    QCOMPARE(rooms.rooms().size(), 1);
    rooms.removeRoom(room8);
    QCOMPARE(rooms.rooms(true).size(), 1);
    // A deactivated room can't be chosen for a new bill.
    QVERIFY_EXCEPTION_THROWN(s().bills().save(bill(QList<BillLine>() << tea(1), 40)), Error);
}

void TestBills::billsDriveSales()
{
    BillService &bills = s().bills();
    QCOMPARE(bills.nextNumber(today()), 1);
    const qint64 first = bills.save(bill(QList<BillLine>() << rice(2) << tea(3), 420));
    Bill b = bills.bill(first);
    QCOMPARE(b.number, 1);
    QCOMPARE(b.totalA, 420LL);
    QCOMPARE(b.totalB, 9700LL);
    QVERIFY(b.due().settled);
    QCOMPARE(b.place(), QStringLiteral("Main hall, table 1"));
    QCOMPARE(b.createdBy, QStringLiteral("manager"));

    // FR-B2: the day's sales are the sum of its bills, and the stock follows.
    SalesDay day = s().sales().day(today());
    QVERIFY(day.saved);
    QVERIFY(day.fromBills);
    QCOMPARE(day.portions(), 5LL);
    QCOMPARE(day.dishRevenue(), 420LL);
    QCOMPARE(day.dishRevenueB(), 9700LL);
    QCOMPARE(s().ingredients().get(m_riceStock).onHand, 10 * kKg - 400000);

    // An extra charge is the day's other revenue (FR-B6); an admin may change a price.
    BillLine fee;
    fee.description = QStringLiteral("Room fee");
    fee.priceA = 100;
    fee.priceB = 2200;
    BillLine cheapRice = rice(1);
    cheapRice.priceA = 120;
    cheapRice.priceB = 2800;
    BillInput second = bill(QList<BillLine>() << cheapRice << fee, 0, 5000);
    second.roomId = 0;
    second.tableId = 0;
    const qint64 secondId = bills.save(second);
    QCOMPARE(bills.bill(secondId).number, 2);
    QCOMPARE(bills.bill(secondId).place(), QString());
    day = s().sales().day(today());
    QCOMPARE(day.otherRevenue, 100LL);
    QCOMPARE(day.otherRevenueB, 2200LL);
    QCOMPARE(day.dishRevenue(), 540LL); // 2 at 150 and 1 at 120, plus the tea
    QCOMPARE(s().ingredients().get(m_riceStock).onHand, 10 * kKg - 600000);
    // More portions only take out their own stock: nothing was reversed.
    QCOMPARE(scalar(s().database(), QStringLiteral("SELECT count(*) FROM stock_movements WHERE reverses_id IS NOT NULL")).toInt(), 0);

    // Changing a bill changes the day.
    BillInput change = bill(QList<BillLine>() << rice(1) << tea(3), 270);
    change.id = first;
    bills.save(change);
    QCOMPARE(s().sales().day(today()).portions(), 5LL);
    QCOMPARE(s().ingredients().get(m_riceStock).onHand, 10 * kKg - 400000);

    // Cancelling one takes it out of the day; its number isn't used again.
    QVERIFY_EXCEPTION_THROWN(bills.cancel(first, QStringLiteral("  ")), Error);
    bills.cancel(first, QStringLiteral("Entered twice"));
    QVERIFY(bills.bill(first).cancelled);
    QVERIFY_EXCEPTION_THROWN(bills.cancel(first, QStringLiteral("Again")), Error);
    QVERIFY_EXCEPTION_THROWN(bills.save(change), Error);
    day = s().sales().day(today());
    QCOMPARE(day.portions(), 1LL);
    QCOMPARE(s().ingredients().get(m_riceStock).onHand, 10 * kKg - 200000);
    QCOMPARE(bills.bills(today()).size(), 2);
    QCOMPARE(bills.nextNumber(today()), 3);
    QCOMPARE(s().audit().recent(1).first().action, QString::fromLatin1(audit::BillCancelled));

    // Bills must make sense.
    QVERIFY_EXCEPTION_THROWN(bills.save(bill(QList<BillLine>())), Error);
    QVERIFY_EXCEPTION_THROWN(bills.save(bill(QList<BillLine>() << rice(0))), Error);
    QVERIFY_EXCEPTION_THROWN(bills.save(bill(QList<BillLine>() << tea(1), 41)), Error); // paid too much
    BillLine nameless;
    nameless.priceA = 10;
    QVERIFY_EXCEPTION_THROWN(bills.save(bill(QList<BillLine>() << nameless, 10)), Error);
    const qint64 otherRoom = s().rooms().addRoom(QStringLiteral("Room 8"));
    BillInput wrongTable = bill(QList<BillLine>() << tea(1), 40);
    wrongTable.roomId = otherRoom;
    QVERIFY_EXCEPTION_THROWN(bills.save(wrongTable), Error);
}

void TestBills::sheetDaysAndBillDays()
{
    // A day entered on the version 1 sheet can't have bills.
    SalesDayInput sheet;
    sheet.date = today().addDays(-1);
    SalesLineInput line;
    line.dishId = m_tea;
    line.quantity = 4;
    line.unitPrice = 40;
    sheet.lines << line;
    s().sales().save(sheet);
    QVERIFY(s().sales().isSheetDay(sheet.date));
    QVERIFY(!s().bills().whyLocked(sheet.date).isEmpty());
    BillInput in = bill(QList<BillLine>() << tea(1), 40);
    in.date = sheet.date;
    QVERIFY_EXCEPTION_THROWN(s().bills().save(in), Error);

    // A day from bills can't be entered on the sheet.
    s().bills().save(bill(QList<BillLine>() << tea(1), 40));
    sheet.date = today();
    QVERIFY_EXCEPTION_THROWN(s().sales().save(sheet), Error);
    QCOMPARE(s().sales().day(today()).portions(), 1LL);
}

void TestBills::lockedDays()
{
    BillInput future = bill(QList<BillLine>() << tea(1), 40);
    future.date = today().addDays(1);
    QVERIFY_EXCEPTION_THROWN(s().bills().save(future), Error);

    BillInput earlier = bill(QList<BillLine>() << tea(1), 40);
    earlier.date = today().addDays(-2);
    const qint64 id = s().bills().save(earlier); // an admin may enter an earlier day
    QCOMPARE(s().bills().bill(id).date, today().addDays(-2));

    // A posted stock count closes the day (FR-B2).
    const qint64 count = s().counts().create(today().addDays(-1), CountScope::All, 0, QString());
    s().counts().post(count);
    QVERIFY(!s().bills().whyLocked(today().addDays(-2)).isEmpty());
    QVERIFY_EXCEPTION_THROWN(s().bills().cancel(id, QStringLiteral("Wrong day")), Error);
    QVERIFY_EXCEPTION_THROWN(s().bills().save(earlier), Error);
    QVERIFY(s().bills().whyLocked(today()).isEmpty());
}

void TestBills::unpaidBillNeedsCustomer()
{
    // FR-B4
    QVERIFY_EXCEPTION_THROWN(s().bills().save(bill(QList<BillLine>() << rice(3), 100)), Error);
    const qint64 chen = customer(QStringLiteral("Mr Chen"));
    const qint64 id = s().bills().save(bill(QList<BillLine>() << rice(3), 100, 0, chen));
    const Bill b = s().bills().bill(id);
    QCOMPARE(b.customerName, QStringLiteral("Mr Chen"));
    QCOMPARE(b.due().a, 350LL);
    QCOMPARE(b.due().b, 8167LL); // 350/450 of CN¥ 105.00
    const CustomerBalance balance = s().customers().balance(chen);
    QCOMPARE(balance.unpaidBills, 1);
    QCOMPARE(balance.owedA, 350LL);
    QCOMPARE(balance.oldestUnpaid, today());

    // Customers are unique by name and phone, and kept.
    QVERIFY_EXCEPTION_THROWN(customer(QStringLiteral("mr chen")), Error);
    Customer other;
    other.name = QStringLiteral("Mr Chen");
    s().customers().add(other); // no phone: someone else
    QCOMPARE(s().customers().customers().size(), 2);
    s().customers().setActive(chen, false);
    QCOMPARE(s().customers().customers().size(), 1);
    QVERIFY_EXCEPTION_THROWN(s().bills().save(bill(QList<BillLine>() << rice(1), 0, 0, chen)), Error);
}

void TestBills::customerPayments()
{
    const qint64 chen = customer(QStringLiteral("Mr Chen"));
    const qint64 first = s().bills().save(bill(QList<BillLine>() << rice(3), 0, 0, chen)); // 450 | 105.00
    const qint64 second = s().bills().save(bill(QList<BillLine>() << tea(1), 0, 0, chen)); // 40 | 9.00

    // The oldest bill first (FR-K3).
    CustomerPaymentInput pay;
    pay.customerId = chen;
    pay.date = today();
    pay.amountA = 300;
    qint64 leftA = -1, leftB = -1;
    const QList<CustomerAllocation> plan = s().customers().plan(pay, &leftA, &leftB);
    QCOMPARE(plan.size(), 1);
    QCOMPARE(plan.first().billId, first);
    QCOMPARE(leftA, 0LL);
    s().customers().takePayment(pay);
    QCOMPARE(s().bills().bill(first).due().a, 150LL);
    QCOMPARE(s().bills().bill(first).due().b, 3500LL);

    // The rest in yuan, at the bill's own ratio.
    pay.amountA = 0;
    pay.amountB = 3500;
    pay.method = PaymentMethod::Card;
    s().customers().takePayment(pay);
    QVERIFY(s().bills().bill(first).due().settled);
    QCOMPARE(s().customers().balance(chen).unpaidBills, 1);

    // Paying more leaves credit, which pays the next bill.
    pay.amountA = 100;
    pay.amountB = 0;
    s().customers().takePayment(pay);
    QVERIFY(s().bills().bill(second).due().settled);
    CustomerBalance balance = s().customers().balance(chen);
    QVERIFY(!balance.owes());
    QCOMPARE(balance.creditA, 60LL);
    const qint64 third = s().bills().save(bill(QList<BillLine>() << rice(1), 0, 0, chen));
    QCOMPARE(s().bills().bill(third).paidLaterA, 60LL);
    balance = s().customers().balance(chen);
    QCOMPARE(balance.creditA, 0LL);
    QCOMPARE(balance.owedA, 90LL);

    // Payments must make sense.
    pay.amountA = 0;
    QVERIFY_EXCEPTION_THROWN(s().customers().takePayment(pay), Error);
    pay.amountA = 10;
    pay.date = today().addDays(1);
    QVERIFY_EXCEPTION_THROWN(s().customers().takePayment(pay), Error);
    QCOMPARE(s().customers().payments(chen).size(), 3);
    QCOMPARE(s().customers().payments(chen).first().amountA, 100LL); // newest first
    QCOMPARE(s().customers().paymentsBetween(today(), today()).size(), 3);
}

void TestBills::chosenBills()
{
    const qint64 chen = customer(QStringLiteral("Mr Chen"));
    s().bills().save(bill(QList<BillLine>() << rice(1), 0, 0, chen));
    const qint64 newer = s().bills().save(bill(QList<BillLine>() << tea(2), 0, 0, chen));
    CustomerPaymentInput pay;
    pay.customerId = chen;
    pay.date = today();
    pay.amountA = 100;
    pay.billIds << newer;
    s().customers().takePayment(pay);
    // Only the chosen bill is paid; the rest is credit until the next bill.
    QVERIFY(s().bills().bill(newer).due().settled);
    const CustomerBalance balance = s().customers().balance(chen);
    QCOMPARE(balance.owedA, 150LL);
    QCOMPARE(balance.creditA, 20LL);

    const qint64 stranger = customer(QStringLiteral("Mrs Lin"));
    pay.customerId = stranger;
    QVERIFY_EXCEPTION_THROWN(s().customers().takePayment(pay), Error);
}

void TestBills::voidedPayment()
{
    const qint64 chen = customer(QStringLiteral("Mr Chen"));
    const qint64 id = s().bills().save(bill(QList<BillLine>() << rice(1), 0, 0, chen));
    CustomerPaymentInput pay;
    pay.customerId = chen;
    pay.date = today();
    pay.amountA = 150;
    const qint64 payment = s().customers().takePayment(pay);
    QVERIFY(s().bills().bill(id).due().settled);
    QVERIFY_EXCEPTION_THROWN(s().customers().voidPayment(payment, QString()), Error);
    s().customers().voidPayment(payment, QStringLiteral("The card was declined"));
    // What it paid is owed again; the payment stays, marked voided.
    QCOMPARE(s().bills().bill(id).due().a, 150LL);
    const CustomerPayment voided = s().customers().payment(payment);
    QVERIFY(voided.voided);
    QCOMPARE(voided.voidReason, QStringLiteral("The card was declined"));
    QVERIFY_EXCEPTION_THROWN(s().customers().voidPayment(payment, QStringLiteral("Again")), Error);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("DELETE FROM customer_payments")), DatabaseError);
    QCOMPARE(s().customers().paymentsBetween(today(), today()).size(), 0);
}

void TestBills::clerkRules()
{
    BillInput yesterday = bill(QList<BillLine>() << tea(1), 40);
    yesterday.date = today().addDays(-1);
    const qint64 old = s().bills().save(yesterday);
    const qint64 chen = customer(QStringLiteral("Mr Chen"));
    s().account().addUser(QStringLiteral("mary"), Role::Clerk, QStringLiteral("noodles 123"),
                          QStringLiteral("noodles 123"));
    s().account().signOut();
    int wait = 0;
    QCOMPARE(s().account().signIn(QStringLiteral("mary"), QStringLiteral("noodles 123"), &wait),
             AccountService::Result::Ok);

    // FR-B3, FR-U4: today's bills, at the menu prices.
    QVERIFY(!s().bills().canChangePrices());
    const qint64 id = s().bills().save(bill(QList<BillLine>() << rice(1), 150));
    QCOMPARE(s().bills().bill(id).createdBy, QStringLiteral("mary"));
    BillLine cheap = rice(1);
    cheap.priceA = 100;
    QVERIFY_EXCEPTION_THROWN(s().bills().save(bill(QList<BillLine>() << cheap, 100)), Error);
    QVERIFY(!s().bills().whyLocked(today().addDays(-1)).isEmpty());
    QVERIFY_EXCEPTION_THROWN(s().bills().save(yesterday), Error);
    QVERIFY_EXCEPTION_THROWN(s().bills().cancel(old, QStringLiteral("Mistake")), Error);
    s().bills().cancel(id, QStringLiteral("Mistake"));

    // Clerks add customers and take payments, but don't void them or deactivate customers.
    const qint64 lin = customer(QStringLiteral("Mrs Lin"));
    s().bills().save(bill(QList<BillLine>() << tea(1), 0, 0, lin));
    CustomerPaymentInput pay;
    pay.customerId = lin;
    pay.date = today();
    pay.amountA = 40;
    const qint64 payment = s().customers().takePayment(pay);
    QVERIFY_EXCEPTION_THROWN(s().customers().voidPayment(payment, QStringLiteral("Mistake")), Error);
    QVERIFY_EXCEPTION_THROWN(s().customers().setActive(chen, false), Error);

    // FR-U4: an admin can allow clerks more.
    s().account().signOut();
    QCOMPARE(s().account().signIn(QStringLiteral("manager"), QStringLiteral("dumplings 42"), &wait),
             AccountService::Result::Ok);
    s().account().setClerkAccess(QStringList() << QStringLiteral("sales") << QStringLiteral("customers")
                                               << QStringLiteral("change_prices") << QStringLiteral("earlier_days")
                                               << QStringLiteral("void_payments"));
    s().account().signOut();
    QCOMPARE(s().account().signIn(QStringLiteral("mary"), QStringLiteral("noodles 123"), &wait),
             AccountService::Result::Ok);
    QVERIFY(s().bills().canChangePrices());
    s().bills().save(bill(QList<BillLine>() << cheap, 100));
    QVERIFY(s().bills().whyLocked(today().addDays(-1)).isEmpty());
    s().bills().cancel(old, QStringLiteral("Mistake"));
    s().customers().voidPayment(payment, QStringLiteral("Mistake"));
    s().customers().setActive(chen, false);
}

void TestBills::statement()
{
    const qint64 chen = customer(QStringLiteral("Mr Chen"));
    m_clock.advance(-5 * 24 * 3600);
    s().bills().save(bill(QList<BillLine>() << rice(1), 0, 0, chen)); // 5 days ago: 150 | 35.00
    m_clock.advance(3 * 24 * 3600);
    CustomerPaymentInput pay;
    pay.customerId = chen;
    pay.date = today();
    pay.amountA = 200; // 2 days ago: pays it, 50 credit
    s().customers().takePayment(pay);
    m_clock.advance(2 * 24 * 3600);
    const qint64 cancelled = s().bills().save(bill(QList<BillLine>() << tea(1), 0, 0, chen));
    s().bills().cancel(cancelled, QStringLiteral("Wrong customer"));
    s().bills().save(bill(QList<BillLine>() << rice(1), 0, 0, chen)); // today: credit 50 pays part of it

    const CustomerStatement st = s().customers().statement(chen, today().addDays(-3), today());
    // Before the period: the first bill, unpaid.
    QCOMPARE(st.opening.owedA, 150LL);
    QCOMPARE(st.opening.creditA, 0LL);
    QCOMPARE(st.lines.size(), 3);
    QCOMPARE(st.lines.at(0).kind, CustomerStatementLine::Payment);
    QCOMPARE(st.lines.at(0).paidA, 200LL);
    QCOMPARE(st.lines.at(0).owedA, 0LL);
    QCOMPARE(st.lines.at(0).creditA, 50LL);
    QVERIFY(!st.lines.at(1).counts);
    QVERIFY(st.lines.at(1).description.contains(QStringLiteral("Wrong customer")));
    QCOMPARE(st.lines.at(2).chargedA, 150LL);
    QCOMPARE(st.lines.at(2).owedA, 100LL);
    QCOMPARE(st.lines.at(2).creditA, 0LL);
}

void TestBills::upgradeKeepsSheetSales()
{
    // A version 2 database (schema 8) with a sales day, whose stock movement refers to its sales line.
    QTemporaryDir dir;
    {
        Database db(dir.filePath(QStringLiteral("restaurant.db")));
        migrate(db, 8);
        const QString now = QStringLiteral("'2026-11-01T10:00:00Z'");
        execSql(db, QStringLiteral("INSERT INTO ingredients (id, name, base_unit, display_unit, created_at) "
                                   "VALUES (1, 'Rice', 0, 'kg', %1)").arg(now));
        execSql(db, QStringLiteral("INSERT INTO dishes (id, name, price, created_at) VALUES (1, 'Fried rice', 150, %1)").arg(now));
        execSql(db, QStringLiteral("INSERT INTO sales_days (business_date, created_at, updated_at) "
                                   "VALUES ('2026-11-01', %1, %1)").arg(now));
        execSql(db, QStringLiteral("INSERT INTO sales_lines (id, business_date, dish_id, dish_name, quantity, unit_price, "
                                   "revenue, cost) VALUES (7, '2026-11-01', 1, 'Fried rice', 2, 150, 300, 40)"));
        execSql(db, QStringLiteral("INSERT INTO stock_movements (ingredient_id, business_date, kind, quantity, value, "
                                   "sales_line_id, created_at) VALUES (1, '2026-11-01', 'sale', -400000, -40, 7, %1)").arg(now));
    }
    Database db(dir.filePath(QStringLiteral("restaurant.db")));
    migrate(db);
    QCOMPARE(schemaVersion(db), latestSchemaVersion());
    QCOMPARE(scalar(db, QStringLiteral("SELECT revenue FROM sales_lines WHERE id = 7")).toInt(), 300);
    QCOMPARE(scalar(db, QStringLiteral("SELECT revenue_b FROM sales_lines WHERE id = 7")).toInt(), 0);
    QCOMPARE(scalar(db, QStringLiteral("SELECT source FROM sales_days")).toString(), QStringLiteral("sheet"));
    QCOMPARE(scalar(db, QStringLiteral("SELECT sales_line_id FROM stock_movements")).toInt(), 7);
    QCOMPARE(scalar(db, QStringLiteral("PRAGMA foreign_keys")).toInt(), 1);
    // The sheet's rule still holds for its days, and the rebuilt table's triggers are back.
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE sales_lines SET revenue = 100 WHERE id = 7")),
                             DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("DELETE FROM sales_lines")), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("DELETE FROM sales_days")), DatabaseError);
}

// Step 13: RP-1 in both currencies, RP-5, RP-6, RC-1 and the home screen (section 15.7).
void TestBills::statistics()
{
    const qint64 chen = customer(QStringLiteral("Mr Chen"));
    const qint64 room8 = s().rooms().addRoom(QStringLiteral("Room 8"));
    // 40 days ago: Mr Chen didn't pay, in Room 8.
    m_clock.advance(-40 * 24 * 3600);
    BillInput old = bill(QList<BillLine>() << rice(2), 0, 0, chen); // 300 | 70.00
    old.roomId = room8;
    old.tableId = 0;
    s().bills().save(old);
    m_clock.advance(40 * 24 * 3600);
    // Today: one paid in NT$ in the hall, one paid in yuan with no room, and NT$ 100 from Mr Chen.
    s().bills().save(bill(QList<BillLine>() << tea(1), 40));
    BillInput yuan = bill(QList<BillLine>() << rice(1), 0, 3500);
    yuan.roomId = 0;
    yuan.tableId = 0;
    s().bills().save(yuan);
    CustomerPaymentInput pay;
    pay.customerId = chen;
    pay.date = today();
    pay.amountA = 100;
    s().customers().takePayment(pay);

    ReportOptions o;
    o.period.from = today().addDays(-60);
    o.period.to = today();
    o.grouping = Grouping::Month;
    // 1 yuan = NT$ 4, for amounts shown in the other currency.
    qint64 four = 0;
    QVERIFY(parseRate(QStringLiteral("4"), &four));
    s().currencies().saveRate(QStringLiteral("CNY"), today().addDays(-60), four);
    const ReportOptions inHome = o;
    ReportOptions inYuan = o;
    inYuan.currency = 1;

    // RP-1: revenue in the home currency, or as it was charged in yuan.
    Report r = s().reports().run(ReportId::SalesSummary, inHome);
    QCOMPARE(r.sections.first().rows.last().at(5), QStringLiteral("NT$ 490"));
    r = s().reports().run(ReportId::SalesSummary, inYuan);
    QCOMPARE(r.sections.first().rows.last().at(5), QString::fromUtf8("CN\xC2\xA5" " 114.00"));

    // RP-5
    r = s().reports().run(ReportId::SalesByRoom, inHome);
    const ReportSection rooms = r.sections.first();
    QCOMPARE(rooms.rows.size(), 4);
    QCOMPARE(rooms.rows.at(0).at(0), QStringLiteral("Main hall"));
    QCOMPARE(rooms.rows.at(1).at(2), QStringLiteral("NT$ 300"));
    QCOMPARE(rooms.rows.at(2).at(0), QStringLiteral("(no room)"));
    QCOMPARE(rooms.rows.at(3).at(1), QStringLiteral("3"));
    QCOMPARE(r.chart.series.size(), 3);
    QVERIFY(r.sections.at(1).rows.size() >= 3);
    r = s().reports().run(ReportId::SalesByRoom, inYuan);
    QCOMPARE(r.sections.first().rows.at(1).at(2), QString::fromUtf8("CN\xC2\xA5" " 70.00"));

    // RP-6: what came in, in every currency, added up in the one shown.
    r = s().reports().run(ReportId::MoneyReceived, inHome);
    QStringList received = r.sections.first().rows.last();
    QCOMPARE(received.at(1), QStringLiteral("NT$ 180")); // NT$ 40 and 35 yuan
    QCOMPARE(received.at(2), QStringLiteral("NT$ 100"));
    QCOMPARE(received.at(3), QStringLiteral("NT$ 280"));
    QCOMPARE(r.sections.size(), 2); // and by method
    QCOMPARE(r.sections.at(1).rows.first().at(0), QStringLiteral("Cash"));
    QCOMPARE(r.chart.series.at(0).last(), 180LL);
    r = s().reports().run(ReportId::MoneyReceived, inYuan);
    received = r.sections.first().rows.last();
    QCOMPARE(received.at(1), QString::fromUtf8("CN\xC2\xA5" " 45.00"));
    QCOMPARE(received.at(2), QString::fromUtf8("CN\xC2\xA5" " 25.00"));
    QCOMPARE(received.at(3), QString::fromUtf8("CN\xC2\xA5" " 70.00"));
    QCOMPARE(r.chart.series.at(0).last(), 4500LL);
    QCOMPARE(r.chart.decimals, 2);

    // RC-1: every customer, whatever they paid in.
    r = s().reports().run(ReportId::CustomerBalances, inHome);
    QStringList chenRow = r.sections.first().rows.first();
    QCOMPARE(chenRow.at(0), QStringLiteral("Mr Chen"));
    QCOMPARE(chenRow.at(2), QStringLiteral("NT$ 300"));
    QCOMPARE(chenRow.at(3), QStringLiteral("NT$ 100"));
    QCOMPARE(chenRow.at(4), QStringLiteral("NT$ 200"));
    QCOMPARE(chenRow.at(6), toDateText(today().addDays(-40)));
    QCOMPARE(chenRow.at(7), QStringLiteral("40"));
    QVERIFY(r.summary.join(QLatin1Char(' ')).contains(QStringLiteral("1 of them has owed for more than 30 days")));
    r = s().reports().run(ReportId::CustomerBalances, inYuan);
    chenRow = r.sections.first().rows.first();
    QCOMPARE(chenRow.at(2), QString::fromUtf8("CN\xC2\xA5" " 70.00"));
    QCOMPARE(chenRow.at(3), QString::fromUtf8("CN\xC2\xA5" " 25.00"));
    QCOMPARE(chenRow.at(4), QString::fromUtf8("CN\xC2\xA5" " 46.67"));

    // The home screen.
    const Dashboard d = s().reports().dashboard();
    QCOMPARE(d.overdueCustomers.size(), 1);
    QCOMPARE(d.overdueCustomers.first().customer.id, chen);
    QVERIFY(d.today.currentHasB);
    QCOMPARE(d.today.current, 190LL);
    QCOMPARE(d.today.currentB, 4400LL);
}

// 2026-12-10: a bill priced in three currencies, paid in any mix of them.
void TestBills::threeCurrencyArithmetic()
{
    // 450 or $ 15.00 or RMB 100.00.
    BillDue due = billDue(450, 1500, 10000, 0, 0, 0);
    QVERIFY(!due.settled);
    QCOMPARE(due.a, 450LL);
    QCOMPARE(due.b, 1500LL);
    QCOMPARE(due.c, 10000LL);
    // A third in each settles it; less than one minor unit left counts as paid.
    QVERIFY(billDue(450, 1500, 10000, 150, 500, 3333).settled);
    QVERIFY(!billDue(450, 1500, 10000, 150, 500, 3334).overpaid);
    QVERIFY(billDue(450, 1500, 10000, 150, 500, 3400).overpaid);
    // 300 in A leaves a third, in any of them.
    due = billDue(450, 1500, 10000, 300, 0, 0);
    QCOMPARE(due.a, 150LL);
    QCOMPARE(due.b, 500LL);
    QCOMPARE(due.c, 3333LL);
    // A bill without prices in B.
    due = billDue(450, 0, 10000, 0, 0, 5000);
    QCOMPARE(due.a, 225LL);
    QCOMPARE(due.b, 0LL);
    QCOMPARE(due.c, 5000LL);
    // A first, then B, then C, no more than settles it.
    qint64 a = 0, b = 0, c = 0;
    payTowards(450, 1500, 10000, 0, 0, 0, 100, 1000, 10000, &a, &b, &c);
    QCOMPARE(a, 100LL);
    QCOMPARE(b, 1000LL);
    QCOMPARE(c, 1111LL);
    QVERIFY(billDue(450, 1500, 10000, a, b, c).settled);
    // Large totals don't overflow.
    QVERIFY(billDue(9000000000LL, 300000000LL, 2000000000LL, 3000000000LL, 100000000LL, 666666667LL).settled);
}

void TestBills::threeCurrencyBills()
{
    s().currencies().add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    s().currencies().setThird(QStringLiteral("USD"));
    // 1 yuan = NT$ 4, 1 dollar = NT$ 30.
    qint64 rate = 0;
    QVERIFY(parseRate(QStringLiteral("4"), &rate));
    s().currencies().saveRate(QStringLiteral("CNY"), today().addDays(-10), rate);
    QVERIFY(parseRate(QStringLiteral("30"), &rate));
    s().currencies().saveRate(QStringLiteral("USD"), today().addDays(-10), rate);
    Dish d = s().menu().dish(m_rice);
    d.priceC = 500; // $ 5.00
    s().menu().updateDish(d);
    const BillLine line = rice(2);
    QCOMPARE(line.priceC, 500LL);
    QCOMPARE(line.amountC(), 1000LL);

    // Half paid in yuan, the rest left on Mr Chen's account, then paid in dollars.
    const qint64 chen = customer(QStringLiteral("Mr Chen"));
    BillInput in = bill(QList<BillLine>() << line, 0, 3500, chen); // of 300 | 70.00 | 10.00
    const qint64 id = s().bills().save(in);
    Bill saved = s().bills().bill(id);
    QCOMPARE(saved.totalC, 1000LL);
    BillDue due = saved.due();
    QCOMPARE(due.a, 150LL);
    QCOMPARE(due.c, 500LL);
    // Paying in a currency the bill has no prices in is refused.
    BillInput tea = bill(QList<BillLine>() << this->tea(1), 0, 0, 0);
    tea.paidNowC = 100;
    QVERIFY_EXCEPTION_THROWN(s().bills().save(tea), Error);

    CustomerPaymentInput pay;
    pay.customerId = chen;
    pay.date = today();
    pay.amountC = 600; // $ 6.00: $ 5.00 pays the bill, $ 1.00 is credit
    qint64 leftA = 0, leftB = 0, leftC = 0;
    const QList<CustomerAllocation> plan = s().customers().plan(pay, &leftA, &leftB, &leftC);
    QCOMPARE(plan.size(), 1);
    QCOMPARE(plan.first().amountC, 500LL);
    QCOMPARE(leftC, 100LL);
    s().customers().takePayment(pay);
    saved = s().bills().bill(id);
    QVERIFY(saved.due().settled);
    QCOMPARE(saved.paidLaterC, 500LL);
    const CustomerBalance balance = s().customers().balance(chen);
    QVERIFY(!balance.owes());
    QCOMPARE(balance.creditC, 100LL);
    QCOMPARE(s().customers().payments(chen).first().usedC(), 500LL);
    const CustomerStatement st = s().customers().statement(chen, today().addDays(-1), today());
    QCOMPARE(st.lines.last().paidC, 600LL);
    QCOMPARE(st.lines.last().creditC, 100LL);

    // The day's sales have revenue in all three.
    const SalesDay day = s().sales().day(today());
    QCOMPARE(day.total(), 300LL);
    QCOMPARE(day.totalB(), 7000LL);
    QCOMPARE(day.totalC(), 1000LL);

    // Reports in each currency: RC-1 shows what was paid in any currency, converted.
    ReportOptions o;
    o.period.from = today();
    o.period.to = today();
    o.currency = 2;
    Report r = s().reports().run(ReportId::CustomerBalances, o);
    QStringList row = r.sections.first().rows.first();
    QCOMPARE(row.at(2), QStringLiteral("$ 10.00"));        // charged, as charged in dollars
    QCOMPARE(row.at(3), QStringLiteral("$ 10.67"));        // 35 yuan is NT$ 140, $ 4.67; and $ 6.00
    QCOMPARE(row.at(5), QStringLiteral("$ 1.00"));         // credit
    r = s().reports().run(ReportId::MoneyReceived, o);
    QCOMPARE(r.sections.first().rows.last().at(3), QStringLiteral("$ 10.67"));
    r = s().reports().run(ReportId::SalesSummary, o);
    QCOMPARE(r.sections.first().rows.last().at(5), QStringLiteral("$ 10.00"));
    QCOMPARE(s().reports().dashboard().today.currentC, 1000LL);

    // A payment is voided with all three amounts.
    s().customers().voidPayment(s().customers().payments(chen).first().id, QStringLiteral("Wrong amount"));
    QCOMPARE(s().customers().balance(chen).owedC, 500LL);
    QCOMPARE(s().customers().balance(chen).creditC, 0LL);
}

void TestBills::upgradeToThreeCurrencies()
{
    // A database of schema 9, with a payment used on a bill.
    QTemporaryDir dir;
    {
        Database db(dir.filePath(QStringLiteral("restaurant.db")));
        migrate(db, 9);
        const QString now = QStringLiteral("'2026-11-01T10:00:00Z'");
        execSql(db, QStringLiteral("INSERT INTO customers (id, name, created_at, updated_at) VALUES (1, 'Mr Chen', %1, %1)")
                        .arg(now));
        execSql(db, QStringLiteral("INSERT INTO bills (id, business_date, number, customer_id, total_a, total_b, "
                                   "created_at, updated_at) VALUES (1, '2026-11-01', 1, 1, 300, 7000, %1, %1)").arg(now));
        execSql(db, QStringLiteral("INSERT INTO customer_payments (id, customer_id, payment_date, amount_a, amount_b, "
                                   "method, created_at) VALUES (1, 1, '2026-11-02', 100, 0, 'cash', %1)").arg(now));
        execSql(db, QStringLiteral("INSERT INTO customer_allocations (payment_id, bill_id, amount_a, amount_b, created_at) "
                                   "VALUES (1, 1, 100, 0, %1)").arg(now));
    }
    Database db(dir.filePath(QStringLiteral("restaurant.db")));
    migrate(db);
    QCOMPARE(schemaVersion(db), latestSchemaVersion());
    QCOMPARE(scalar(db, QStringLiteral("SELECT amount_a FROM customer_payments")).toInt(), 100);
    QCOMPARE(scalar(db, QStringLiteral("SELECT amount_c FROM customer_payments")).toInt(), 0);
    QCOMPARE(scalar(db, QStringLiteral("SELECT amount_a FROM customer_allocations")).toInt(), 100);
    QCOMPARE(scalar(db, QStringLiteral("SELECT total_c FROM bills")).toInt(), 0);
    QCOMPARE(scalar(db, QStringLiteral("PRAGMA foreign_keys")).toInt(), 1);
    // Payments are still kept as they were entered.
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE customer_payments SET amount_c = 5")), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("DELETE FROM customer_payments")), DatabaseError);
    // A payment in the third currency alone is allowed now.
    execSql(db, QStringLiteral("INSERT INTO customer_payments (customer_id, payment_date, amount_a, amount_b, amount_c, "
                               "method, created_at) VALUES (1, '2026-11-03', 0, 0, 500, 'cash', '2026-11-03T10:00:00Z')"));
}

QTEST_GUILESS_MAIN(TestBills)
#include "tst_bills.moc"
