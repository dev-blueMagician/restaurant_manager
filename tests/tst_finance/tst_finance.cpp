// Build step 5: payables, payments, credit, exchange differences, expenses and supplier statements (section 8).

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "error.h"
#include "expenses.h"
#include "ingredients.h"
#include "lists.h"
#include "payments.h"
#include "receipts.h"
#include "services.h"
#include "suppliers.h"
#include "testsupport.h"

#include <QScopedPointer>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;
using namespace rm::test;

namespace {

const qint64 kKg = 1000000;
const qint64 kPack = 1000;

qint64 rate(const char *text)
{
    qint64 value = 0;
    parseRate(QString::fromLatin1(text), &value);
    return value;
}

} // namespace

class TestFinance : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void payables();
    void autoAllocation();
    void creditUsedLater();
    void manualAllocation();
    void voidPayment();
    void paidDeliveryCantBeReversed();
    void returnAfterPayment();
    void exchangeDifference();
    void statement();
    void expenses();
    void expenseRules();
    void currencyFixedByPayments();
    void usage();
    void recordsAreProtected();

private:
    Services &s() { return *m_services; }
    QDate today() const { return localToday(m_clock); }
    qint64 deliver(qint64 supplierId, qint64 itemId, qint64 price, int daysAgo, const QString &currency = QString());
    PaymentInput payment(qint64 supplierId, qint64 amount, int daysAgo = 0);
    qint64 category(const QString &name);

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
    qint64 m_flour = 0;
    qint64 m_farm = 0;   // TWD, 30 days
    qint64 m_global = 0; // USD, 14 days
    qint64 m_farmFlour = 0;
    qint64 m_globalFlour = 0;
};

void TestFinance::initTestCase()
{
    useFastPasswordHashing();
}

void TestFinance::init()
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
    s().currencies().add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    s().currencies().saveRate(QStringLiteral("USD"), today().addDays(-90), rate("32"));

    Ingredient flour;
    flour.name = QStringLiteral("Flour");
    flour.displayUnit = QStringLiteral("kg");
    m_flour = s().ingredients().create(flour);

    Supplier farm;
    farm.name = QStringLiteral("Fresh Farm");
    farm.currency = QStringLiteral("TWD");
    farm.paymentTerms = 30;
    m_farm = s().suppliers().create(farm);
    Supplier global;
    global.name = QStringLiteral("Global Foods");
    global.currency = QStringLiteral("USD");
    global.paymentTerms = 14;
    m_global = s().suppliers().create(global);
    SupplierItem item;
    item.supplierId = m_farm;
    item.ingredientId = m_flour;
    item.pack = QStringLiteral("Bag 25 kg");
    item.packSize = 25 * kKg;
    m_farmFlour = s().suppliers().addItem(item);
    item.supplierId = m_global;
    m_globalFlour = s().suppliers().addItem(item);
}

void TestFinance::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

qint64 TestFinance::deliver(qint64 supplierId, qint64 itemId, qint64 price, int daysAgo, const QString &currency)
{
    ReceiptInput in;
    in.supplierId = supplierId;
    in.date = today().addDays(-daysAgo);
    in.invoiceDate = in.date;
    in.invoiceNumber = QStringLiteral("INV-%1").arg(daysAgo);
    in.currency = currency.isEmpty() ? s().suppliers().get(supplierId).currency : currency;
    ExchangeRate found;
    in.rate = in.currency == QLatin1String("TWD") ? kRateOne
                                                   : (s().currencies().rateOn(in.currency, in.date, &found) ? found.rate : 0);
    ReceiptLineInput line;
    line.itemId = itemId;
    line.packs = kPack;
    line.price = price;
    in.lines << line;
    return s().receipts().post(in);
}

PaymentInput TestFinance::payment(qint64 supplierId, qint64 amount, int daysAgo)
{
    PaymentInput in;
    in.supplierId = supplierId;
    in.date = today().addDays(-daysAgo);
    in.currency = s().suppliers().get(supplierId).currency;
    in.amount = amount;
    in.rate = in.currency == QLatin1String("TWD") ? kRateOne : rate("32");
    in.method = PaymentMethod::BankTransfer;
    in.reference = QStringLiteral("TRF-1");
    return in;
}

qint64 TestFinance::category(const QString &name)
{
    for (const ListItem &item : s().lists().items(ListKind::ExpenseCategory, true)) {
        if (item.name == name)
            return item.id;
    }
    return 0;
}

// --- Payables (FR-F1) ---

void TestFinance::payables()
{
    const qint64 old = deliver(m_farm, m_farmFlour, 1000, 40); // due 10 days ago
    const qint64 recent = deliver(m_farm, m_farmFlour, 500, 5); // due in 25 days
    deliver(m_global, m_globalFlour, 10000, 3);                 // USD 100.00, due in 11 days

    const QList<Payable> all = s().payments().payables();
    QCOMPARE(all.size(), 3);
    QCOMPARE(all.at(0).receiptId, old); // oldest due first
    QCOMPARE(all.at(0).dueDate, today().addDays(-10));
    QCOMPARE(all.at(0).daysOverdue(today()), 10);
    QCOMPARE(all.at(0).outstanding, 1000LL);
    QCOMPARE(all.at(2).receiptId, recent);
    QCOMPARE(all.at(2).daysOverdue(today()), 0);

    // The home screen's list: overdue, or due within 7 days.
    QCOMPARE(s().payments().dueBy(today().addDays(7)).size(), 1);
    QCOMPARE(s().payments().dueBy(today().addDays(11)).size(), 2);

    // Balances are per supplier and currency.
    const QList<SupplierBalance> balances = s().payments().balances();
    QCOMPARE(balances.size(), 2);
    QCOMPARE(balances.at(0).supplierName, QStringLiteral("Fresh Farm"));
    QCOMPARE(balances.at(0).owed, 1500LL);
    QCOMPARE(balances.at(0).overdue, 1000LL);
    QCOMPARE(balances.at(0).credit, 0LL);
    QCOMPARE(balances.at(1).currency, QStringLiteral("USD"));
    QCOMPARE(balances.at(1).owed, 10000LL);
    QCOMPARE(s().payments().balances(m_global).size(), 1);
}

// --- Payments (FR-F2) ---

void TestFinance::autoAllocation()
{
    const qint64 old = deliver(m_farm, m_farmFlour, 1000, 40);
    const qint64 recent = deliver(m_farm, m_farmFlour, 500, 5);

    const QList<AllocationInput> suggested = s().payments().suggestAllocation(m_farm, QStringLiteral("TWD"), 1200);
    QCOMPARE(suggested.size(), 2);
    QCOMPARE(suggested.at(0).receiptId, old);
    QCOMPARE(suggested.at(0).amount, 1000LL);
    QCOMPARE(suggested.at(1).amount, 200LL);

    const qint64 id = s().payments().record(payment(m_farm, 1200));
    const Payment p = s().payments().get(id);
    QCOMPARE(p.number(), QStringLiteral("PAY-00001"));
    QCOMPARE(p.amountHome, 1200LL);
    QCOMPARE(p.allocated, 1200LL);
    QCOMPARE(p.unallocated(), 0LL);
    QCOMPARE(p.allocations.size(), 2);
    QCOMPARE(p.method, PaymentMethod::BankTransfer);
    QCOMPARE(s().payments().payable(old).outstanding, 0LL);
    QCOMPARE(s().payments().payable(recent).outstanding, 300LL);
    QCOMPARE(s().payments().payables().size(), 1);
    QCOMPARE(s().audit().recent(1).first().action, QString::fromLatin1(audit::PaymentRecorded));

    // A payment can't be in the future, or nothing.
    PaymentInput bad = payment(m_farm, 100);
    bad.date = today().addDays(1);
    QVERIFY_EXCEPTION_THROWN(s().payments().record(bad), Error);
    bad = payment(m_farm, 0);
    QVERIFY_EXCEPTION_THROWN(s().payments().record(bad), Error);
}

void TestFinance::creditUsedLater()
{
    deliver(m_farm, m_farmFlour, 1000, 40);
    const qint64 id = s().payments().record(payment(m_farm, 1500));
    QCOMPARE(s().payments().get(id).unallocated(), 500LL);
    QCOMPARE(s().payments().availableCredit(m_farm, QStringLiteral("TWD")), 500LL);
    QList<SupplierBalance> balances = s().payments().balances(m_farm);
    QCOMPARE(balances.size(), 1);
    QCOMPARE(balances.first().owed, 0LL);
    QCOMPARE(balances.first().credit, 500LL);
    QCOMPARE(balances.first().balance(), -500LL);

    // The next delivery uses the credit.
    const qint64 next = deliver(m_farm, m_farmFlour, 300, 0);
    QCOMPARE(s().payments().payable(next).paid, 300LL);
    QCOMPARE(s().payments().payable(next).outstanding, 0LL);
    QCOMPARE(s().payments().availableCredit(m_farm, QStringLiteral("TWD")), 200LL);
    const qint64 bigger = deliver(m_farm, m_farmFlour, 700, 0);
    QCOMPARE(s().payments().payable(bigger).paid, 200LL);
    QCOMPARE(s().payments().payable(bigger).outstanding, 500LL);
    QCOMPARE(s().payments().availableCredit(m_farm, QStringLiteral("TWD")), 0LL);
    QCOMPARE(s().payments().get(id).allocations.size(), 3);
    // Using credit by hand when there is none does nothing.
    QCOMPARE(s().payments().applyCredit(bigger, today()), 0LL);
}

void TestFinance::manualAllocation()
{
    const qint64 old = deliver(m_farm, m_farmFlour, 1000, 40);
    const qint64 recent = deliver(m_farm, m_farmFlour, 500, 5);
    const qint64 usd = deliver(m_global, m_globalFlour, 10000, 3);

    PaymentInput in = payment(m_farm, 600);
    in.autoAllocate = false;
    AllocationInput a;
    a.receiptId = recent;
    a.amount = 600;
    in.allocations << a;
    QVERIFY_EXCEPTION_THROWN(s().payments().record(in), Error); // more than owed on it
    in.allocations.first().amount = 400;
    a.receiptId = old;
    a.amount = 300;
    in.allocations << a;
    QVERIFY_EXCEPTION_THROWN(s().payments().record(in), Error); // more than the payment
    in.allocations.removeLast();
    a.receiptId = usd;
    a.amount = 100;
    in.allocations << a;
    QVERIFY_EXCEPTION_THROWN(s().payments().record(in), Error); // another supplier's delivery
    in.allocations.removeLast();
    in.allocations << in.allocations.first();
    QVERIFY_EXCEPTION_THROWN(s().payments().record(in), Error); // listed twice
    in.allocations.removeLast();

    const qint64 id = s().payments().record(in);
    QCOMPARE(s().payments().payable(recent).outstanding, 100LL);
    QCOMPARE(s().payments().payable(old).outstanding, 1000LL); // not chosen
    QCOMPARE(s().payments().get(id).unallocated(), 200LL);     // credit
    QCOMPARE(s().payments().availableCredit(m_farm, QStringLiteral("TWD")), 200LL);

    // Credit can be used by hand against an open delivery.
    QCOMPARE(s().payments().applyCredit(old, today()), 200LL);
    QCOMPARE(s().payments().payable(old).outstanding, 800LL);
}

void TestFinance::voidPayment()
{
    const qint64 old = deliver(m_farm, m_farmFlour, 1000, 40);
    const qint64 id = s().payments().record(payment(m_farm, 1000));
    QCOMPARE(s().payments().payables().size(), 0);

    QVERIFY_EXCEPTION_THROWN(s().payments().voidPayment(id, QStringLiteral("  ")), Error); // a reason is needed
    s().payments().voidPayment(id, QStringLiteral("Paid twice by mistake"));
    const Payment p = s().payments().get(id);
    QVERIFY(p.voided);
    QCOMPARE(p.voidReason, QStringLiteral("Paid twice by mistake"));
    QVERIFY(p.voidedAt.isValid());
    QVERIFY_EXCEPTION_THROWN(s().payments().voidPayment(id, QStringLiteral("Again")), Error);

    // The delivery is owed again; the voided payment stays visible but counts for nothing.
    QCOMPARE(s().payments().payable(old).outstanding, 1000LL);
    QCOMPARE(s().payments().allocatedTo(old), 0LL);
    QCOMPARE(s().payments().availableCredit(m_farm, QStringLiteral("TWD")), 0LL);
    PaymentFilter filter;
    QCOMPARE(s().payments().list(filter).size(), 1);
    filter.includeVoided = false;
    QCOMPARE(s().payments().list(filter).size(), 0);
    filter.includeVoided = true;
    filter.supplierId = m_global;
    QCOMPARE(s().payments().list(filter).size(), 0);
    QCOMPARE(s().audit().recent(1).first().action, QString::fromLatin1(audit::PaymentVoided));
}

void TestFinance::paidDeliveryCantBeReversed()
{
    const qint64 receipt = deliver(m_farm, m_farmFlour, 1000, 4);
    QString why;
    QVERIFY(s().receipts().canReverse(receipt, &why));
    const qint64 id = s().payments().record(payment(m_farm, 400));
    QVERIFY(!s().receipts().canReverse(receipt, &why));
    QVERIFY(why.contains(QStringLiteral("payment")));
    QVERIFY_EXCEPTION_THROWN(s().receipts().reverse(receipt, QStringLiteral("Wrong price")), Error);

    // The database refuses it too.
    QVERIFY_EXCEPTION_THROWN(Query(s().database(), QStringLiteral("UPDATE receipts SET status = 'reversed', "
                                                                  "reversed_at = 'x', reversal_reason = 'x'"))
                                 .exec(),
                             DatabaseError);

    s().payments().voidPayment(id, QStringLiteral("Wrong supplier"));
    QVERIFY(s().receipts().canReverse(receipt, &why));
    s().receipts().reverse(receipt, QStringLiteral("Wrong price"));
    QCOMPARE(s().payments().payables().size(), 0);
}

void TestFinance::returnAfterPayment()
{
    const qint64 receipt = deliver(m_farm, m_farmFlour, 1000, 4); // 25 kg at 40 per kg
    const qint64 id = s().payments().record(payment(m_farm, 1000));
    QCOMPARE(s().payments().payable(receipt).outstanding, 0LL);

    ReturnInput ret;
    ret.receiptLineId = s().receipts().get(receipt).lines.first().id;
    ret.date = today();
    ret.quantity = 5 * kKg;
    ret.reason = QStringLiteral("Wet bags");
    const qint64 returnId = s().receipts().postReturn(ret); // credit 200
    const Payable p = s().payments().payable(receipt);
    QCOMPARE(p.credited, 200LL);
    QCOMPARE(p.paid, 800LL);
    QCOMPARE(p.outstanding, 0LL);
    QCOMPARE(s().payments().get(id).unallocated(), 200LL);
    QCOMPARE(s().payments().availableCredit(m_farm, QStringLiteral("TWD")), 200LL);

    // Reversing the return makes the 200 owed again; the credit is still there to use.
    s().receipts().reverseReturn(returnId);
    QCOMPARE(s().payments().payable(receipt).outstanding, 200LL);
    QCOMPARE(s().payments().applyCredit(receipt, today()), 200LL);
    QCOMPARE(s().payments().payable(receipt).outstanding, 0LL);
}

// --- Exchange differences (FR-F3) ---

void TestFinance::exchangeDifference()
{
    const qint64 receipt = deliver(m_global, m_globalFlour, 10000, 10); // USD 100.00 at 32: NT$ 3,200
    QCOMPARE(s().receipts().get(receipt).totalHome, 3200LL);

    PaymentInput in = payment(m_global, 10000);
    in.rate = rate("31.5"); // NT$ 3,150
    const qint64 id = s().payments().record(in, true);
    const Payment p = s().payments().get(id);
    QCOMPARE(p.amountHome, 3150LL);
    QCOMPARE(p.allocations.first().receiptHome, 3200LL);
    QCOMPARE(p.allocations.first().amountHome, 3150LL);
    QCOMPARE(s().payments().exchangeDifference(today().addDays(-1), today()), 50LL); // a gain
    QCOMPARE(s().payments().exchangeDifference(today().addDays(-30), today().addDays(-1)), 0LL);
    ExchangeRate saved;
    QVERIFY(s().currencies().rateOn(QStringLiteral("USD"), today(), &saved));
    QCOMPARE(saved.rate, rate("31.5"));
    QCOMPARE(saved.date, today());

    // A loss at a higher rate; a foreign payment needs a rate.
    deliver(m_global, m_globalFlour, 5000, 2); // USD 50.00 at the rate of 2 days ago, 32: NT$ 1,600
    in = payment(m_global, 5000);
    in.rate = 0;
    QVERIFY_EXCEPTION_THROWN(s().payments().record(in), Error);
    in.rate = rate("33"); // NT$ 1,650
    s().payments().record(in);
    QCOMPARE(s().payments().exchangeDifference(today(), today()), 50LL - 50LL);

    // Voided payments don't count.
    s().payments().voidPayment(id, QStringLiteral("Bank rejected it"));
    QCOMPARE(s().payments().exchangeDifference(today(), today()), -50LL);
}

// --- Statements (FR-F5) ---

void TestFinance::statement()
{
    deliver(m_farm, m_farmFlour, 1000, 40);
    const qint64 paidBefore = s().payments().record(payment(m_farm, 400, 35));
    Q_UNUSED(paidBefore);
    const qint64 inPeriod = deliver(m_farm, m_farmFlour, 500, 10);
    const qint64 wrong = deliver(m_farm, m_farmFlour, 50, 8);
    s().receipts().reverse(wrong, QStringLiteral("Entered twice"));
    const qint64 voided = s().payments().record(payment(m_farm, 100, 5));
    s().payments().voidPayment(voided, QStringLiteral("Cheque bounced"));
    s().payments().record(payment(m_farm, 300, 2));
    ReturnInput ret;
    ret.receiptLineId = s().receipts().get(inPeriod).lines.first().id;
    ret.date = today().addDays(-1);
    ret.quantity = 5 * kKg; // 5 of 25 kg at 500: credit 100
    ret.reason = QStringLiteral("Torn");
    s().receipts().postReturn(ret);

    const Statement st = s().payments().statement(m_farm, today().addDays(-20), today());
    QCOMPARE(st.supplierName, QStringLiteral("Fresh Farm"));
    QCOMPARE(st.opening.value(QStringLiteral("TWD")), 600LL); // 1000 - 400
    QCOMPARE(st.lines.size(), 5);
    QCOMPARE(st.lines.at(0).kind, StatementLine::Delivery);
    QCOMPARE(st.lines.at(0).debit, 500LL);
    QCOMPARE(st.lines.at(0).balance, 1100LL);
    QVERIFY(st.lines.at(1).excluded); // the reversed delivery
    QCOMPARE(st.lines.at(1).balance, 1100LL);
    QVERIFY(st.lines.at(2).excluded); // the voided payment
    QCOMPARE(st.lines.at(3).kind, StatementLine::Payment);
    QCOMPARE(st.lines.at(3).credit, 300LL);
    QCOMPARE(st.lines.at(3).balance, 800LL);
    QCOMPARE(st.lines.at(4).kind, StatementLine::Return);
    QCOMPARE(st.lines.at(4).balance, 700LL);
    QCOMPARE(st.closing.value(QStringLiteral("TWD")), 700LL);
    // The closing balance is what the payables say.
    QCOMPARE(s().payments().balances(m_farm).first().balance(), 700LL);

    const QString html = s().payments().statementHtml(st);
    QVERIFY(html.contains(QStringLiteral("Fresh Farm")));
    QVERIFY(html.contains(QStringLiteral("(voided)")));
    QVERIFY(html.contains(QStringLiteral("(reversed)")));
    QVERIFY(html.contains(QStringLiteral("TWD 700")));
    const QString csv = s().payments().statementCsv(st);
    const QStringList rows = csv.split(QStringLiteral("\r\n"), QString::SkipEmptyParts);
    QCOMPARE(rows.size(), 1 + 1 + 5 + 1); // header, opening, lines, closing
    QVERIFY(rows.at(1).contains(QStringLiteral("Opening balance")));
    QVERIFY(rows.at(1).endsWith(QStringLiteral(",600,Yes")));
    QVERIFY(rows.at(3).endsWith(QStringLiteral(",1100,No")));
}

// --- Expenses (FR-F4) ---

void TestFinance::expenses()
{
    const qint64 rent = category(QStringLiteral("Rent"));
    const qint64 utilities = category(QStringLiteral("Utilities"));
    QVERIFY(rent != 0 && utilities != 0);
    ExpenseInput in;
    in.date = today().addDays(-3);
    in.categoryId = rent;
    in.description = QStringLiteral("Rent for November");
    in.currency = QStringLiteral("TWD");
    in.amount = 30000;
    in.method = PaymentMethod::BankTransfer;
    in.reference = QStringLiteral("TRF-77");
    const qint64 rentId = s().expenses().record(in);
    in.date = today();
    in.categoryId = utilities;
    in.description = QStringLiteral("Electricity");
    in.amount = 2500;
    in.method = PaymentMethod::Cash;
    in.supplierId = m_farm;
    s().expenses().record(in);
    // A foreign expense at its rate.
    in.currency = QStringLiteral("USD");
    in.description = QStringLiteral("Software subscription");
    in.amount = 1000; // USD 10.00
    in.rate = rate("32");
    in.supplierId = 0;
    const qint64 usd = s().expenses().record(in);
    QCOMPARE(s().expenses().get(usd).amountHome, 320LL);

    const Expense e = s().expenses().get(rentId);
    QCOMPARE(e.number(), QStringLiteral("EX-00001"));
    QCOMPARE(e.categoryName, QStringLiteral("Rent"));
    QCOMPARE(e.amountHome, 30000LL);
    QCOMPARE(e.reference, QStringLiteral("TRF-77"));
    QCOMPARE(s().expenses().list().size(), 3);
    QCOMPARE(s().expenses().list().first().supplierName, QString()); // newest first: the USD one
    ExpenseFilter filter;
    filter.categoryId = utilities;
    QCOMPARE(s().expenses().list(filter).size(), 2);
    filter = ExpenseFilter();
    filter.supplierId = m_farm;
    QCOMPARE(s().expenses().list(filter).size(), 1);
    QCOMPARE(s().expenses().list(filter).first().supplierName, QStringLiteral("Fresh Farm"));

    QCOMPARE(s().expenses().totalHome(today().addDays(-7), today()), 30000LL + 2500 + 320);
    QCOMPARE(s().expenses().totalsByCategory(today().addDays(-7), today()).value(QStringLiteral("Utilities")), 2820LL);

    // FR-F6: voided, never deleted, and left out of totals.
    QVERIFY_EXCEPTION_THROWN(s().expenses().voidExpense(rentId, QString()), Error);
    s().expenses().voidExpense(rentId, QStringLiteral("Paid by the landlord's mistake"));
    QVERIFY(s().expenses().get(rentId).voided);
    QCOMPARE(s().expenses().list().size(), 3);
    filter = ExpenseFilter();
    filter.includeVoided = false;
    QCOMPARE(s().expenses().list(filter).size(), 2);
    QCOMPARE(s().expenses().totalHome(today().addDays(-7), today()), 2820LL);
    QVERIFY(!s().expenses().totalsByCategory(today().addDays(-7), today()).contains(QStringLiteral("Rent")));
    QCOMPARE(s().audit().recent(1).first().action, QString::fromLatin1(audit::ExpenseVoided));
}

void TestFinance::expenseRules()
{
    ExpenseInput in;
    in.date = today();
    in.categoryId = category(QStringLiteral("Wages"));
    in.description = QStringLiteral("Part-time staff");
    in.currency = QStringLiteral("TWD");
    in.amount = 8000;

    ExpenseInput bad = in;
    bad.date = today().addDays(1);
    QVERIFY_EXCEPTION_THROWN(s().expenses().record(bad), Error);
    bad = in;
    bad.description = QStringLiteral("   ");
    QVERIFY_EXCEPTION_THROWN(s().expenses().record(bad), Error);
    bad = in;
    bad.amount = 0;
    QVERIFY_EXCEPTION_THROWN(s().expenses().record(bad), Error);
    bad = in;
    bad.categoryId = s().lists().items(ListKind::WasteReason).first().id; // not an expense category
    QVERIFY_EXCEPTION_THROWN(s().expenses().record(bad), Error);
    bad = in;
    bad.currency = QStringLiteral("USD");
    bad.rate = 0;
    QVERIFY_EXCEPTION_THROWN(s().expenses().record(bad), Error);

    // A category of your own, and one that has been deactivated.
    const qint64 cleaning = s().lists().add(ListKind::ExpenseCategory, QStringLiteral("Cleaning"));
    in.categoryId = cleaning;
    s().expenses().record(in);
    s().lists().setActive(cleaning, false);
    QVERIFY_EXCEPTION_THROWN(s().expenses().record(in), Error);
}

void TestFinance::currencyFixedByPayments()
{
    s().currencies().add(Currency(QStringLiteral("EUR"), QStringLiteral("Euro"), QStringLiteral("E"), 2));
    QVERIFY(s().currencies().canChangeCodeAndDecimals(QStringLiteral("EUR")));
    ExpenseInput in;
    in.date = today();
    in.categoryId = category(QStringLiteral("Other"));
    in.description = QStringLiteral("Trade fair ticket");
    in.currency = QStringLiteral("EUR");
    in.amount = 2000;
    in.rate = rate("35");
    s().expenses().record(in);
    QVERIFY(!s().currencies().canChangeCodeAndDecimals(QStringLiteral("EUR")));
    QVERIFY_EXCEPTION_THROWN(Query(s().database(), QStringLiteral("UPDATE currencies SET decimals = 3 WHERE code = 'EUR'"))
                                 .exec(),
                             DatabaseError);
    QVERIFY(s().currencies().anyMoneyRecorded());
}

void TestFinance::usage()
{
    // An expense category or supplier that has been used can only be deactivated.
    const qint64 marketing = category(QStringLiteral("Marketing"));
    Supplier printer;
    printer.name = QStringLiteral("Quick Print");
    printer.currency = QStringLiteral("TWD");
    const qint64 printerId = s().suppliers().create(printer);
    QVERIFY(!s().suppliers().isUsed(printerId));
    QVERIFY(!s().lists().isUsed(marketing));
    ExpenseInput in;
    in.date = today();
    in.categoryId = marketing;
    in.description = QStringLiteral("Flyers");
    in.currency = QStringLiteral("TWD");
    in.amount = 1200;
    in.supplierId = printerId;
    s().expenses().record(in);
    QVERIFY(s().suppliers().isUsed(printerId));
    QVERIFY(s().lists().isUsed(marketing));

    Supplier other;
    other.name = QStringLiteral("Paid once");
    other.currency = QStringLiteral("TWD");
    const qint64 otherId = s().suppliers().create(other);
    s().payments().record(payment(otherId, 100)); // all credit
    QVERIFY(s().suppliers().isUsed(otherId));
}

void TestFinance::recordsAreProtected()
{
    deliver(m_farm, m_farmFlour, 1000, 4);
    s().payments().record(payment(m_farm, 600));
    ExpenseInput in;
    in.date = today();
    in.categoryId = category(QStringLiteral("Rent"));
    in.description = QStringLiteral("Rent");
    in.currency = QStringLiteral("TWD");
    in.amount = 100;
    s().expenses().record(in);

    Database &db = s().database();
    QVERIFY_EXCEPTION_THROWN(Query(db, QStringLiteral("UPDATE payments SET amount = 1")).exec(), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(Query(db, QStringLiteral("DELETE FROM payments")).exec(), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(Query(db, QStringLiteral("UPDATE payments SET status = 'voided', voided_at = 'x'")).exec(),
                             DatabaseError); // no reason
    QVERIFY_EXCEPTION_THROWN(Query(db, QStringLiteral("UPDATE payment_allocations SET amount = 1")).exec(), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(Query(db, QStringLiteral("DELETE FROM payment_allocations")).exec(), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(Query(db, QStringLiteral("UPDATE expenses SET amount = 1")).exec(), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(Query(db, QStringLiteral("DELETE FROM expenses")).exec(), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(Query(db, QStringLiteral("INSERT INTO payment_allocations (payment_id, receipt_id, "
                                                      "allocation_date, amount, amount_home, receipt_home, created_at) "
                                                      "VALUES (1, 999, '2026-11-15', 1, 1, 1, 'x')"))
                                 .exec(),
                             DatabaseError); // no such delivery
    QVERIFY_EXCEPTION_THROWN(Query(db, QStringLiteral("UPDATE payments SET status = 'posted', note = 'x'")).exec(),
                             DatabaseError);
}

QTEST_GUILESS_MAIN(TestFinance)
#include "tst_finance.moc"
