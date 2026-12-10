#include "customers.h"
#include "texts.h"

#include "account.h"
#include "audit.h"
#include "bills.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"

#include <QMap>
#include <QPair>

#include <algorithm>

namespace rm {

QString Customer::label() const
{
    return phone.isEmpty() ? name : T("customers.name_phone").arg(name, phone);
}

qint64 CustomerPayment::usedA() const
{
    qint64 sum = 0;
    for (const CustomerAllocation &a : allocations)
        sum = checkedAdd(sum, a.amountA);
    return sum;
}

qint64 CustomerPayment::usedC() const
{
    qint64 sum = 0;
    for (const CustomerAllocation &a : allocations)
        sum = checkedAdd(sum, a.amountC);
    return sum;
}

qint64 CustomerPayment::usedB() const
{
    qint64 sum = 0;
    for (const CustomerAllocation &a : allocations)
        sum = checkedAdd(sum, a.amountB);
    return sum;
}

CustomerService::CustomerService(Database &db, AuditLog &audit, CurrencyService &currencies, AccountService &account,
                                 BillService &bills, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_currencies(currencies)
    , m_account(account)
    , m_bills(bills)
    , m_clock(clock)
{
}

// --- Customers (FR-K1) ---

QList<Customer> CustomerService::customers(bool includeInactive) const
{
    Query q(m_db, QStringLiteral("SELECT id, name, phone, contact, note, active FROM customers WHERE active = 1 OR :all = 1 "
                                 "ORDER BY name COLLATE NOCASE, phone, id"));
    q.bind(QStringLiteral(":all"), includeInactive ? 1 : 0);
    q.exec();
    QList<Customer> list;
    while (q.next()) {
        Customer c;
        c.id = q.int64(0);
        c.name = q.text(1);
        c.phone = q.text(2);
        c.contact = q.text(3);
        c.note = q.text(4);
        c.active = q.int64(5) != 0;
        list << c;
    }
    return list;
}

Customer CustomerService::customer(qint64 id) const
{
    for (const Customer &c : customers(true)) {
        if (c.id == id)
            return c;
    }
    throw Error(T("customers.no_such_customer"));
}

Customer CustomerService::checked(const Customer &in) const
{
    Customer c = in;
    c.name = in.name.simplified();
    c.phone = in.phone.simplified();
    c.contact = in.contact.trimmed();
    c.note = in.note.trimmed();
    if (c.name.isEmpty())
        throw Error(T("customers.enter_name"));
    if (c.name.size() > 100)
        throw Error(T("customers.name_too_long"));
    if (c.phone.size() > 50)
        throw Error(T("customers.phone_too_long"));
    if (c.contact.size() > 500 || c.note.size() > 1000)
        throw Error(T("customers.details_too_long"));
    for (const Customer &other : customers(true)) {
        if (other.id != c.id && other.name.compare(c.name, Qt::CaseInsensitive) == 0 && other.phone == c.phone)
            throw Error(T("customers.exists").arg(other.label()));
    }
    return c;
}

qint64 CustomerService::add(const Customer &customer)
{
    Customer c = customer;
    c.id = 0;
    c = checked(c);
    const QString now = toIsoUtc(m_clock.nowUtc());
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO customers (name, phone, contact, note, created_at, updated_at) VALUES (:name, "
                                 ":phone, :contact, :note, :created, :updated)"));
    q.bind(QStringLiteral(":name"), c.name);
    q.bind(QStringLiteral(":phone"), c.phone);
    q.bind(QStringLiteral(":contact"), c.contact);
    q.bind(QStringLiteral(":note"), c.note);
    q.bind(QStringLiteral(":created"), now);
    q.bind(QStringLiteral(":updated"), now);
    q.exec();
    const qint64 id = q.lastInsertId();
    m_audit.record(audit::CustomerChanged, QStringLiteral("Customer %1 added.").arg(c.label()), QStringLiteral("customer"), id);
    transaction.commit();
    return id;
}

void CustomerService::update(const Customer &customer)
{
    this->customer(customer.id);
    const Customer c = checked(customer);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE customers SET name = :name, phone = :phone, contact = :contact, note = :note, "
                                 "updated_at = :now WHERE id = :id"));
    q.bind(QStringLiteral(":name"), c.name);
    q.bind(QStringLiteral(":phone"), c.phone);
    q.bind(QStringLiteral(":contact"), c.contact);
    q.bind(QStringLiteral(":note"), c.note);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.bind(QStringLiteral(":id"), c.id);
    q.exec();
    m_audit.record(audit::CustomerChanged, QStringLiteral("Customer %1 changed.").arg(c.label()), QStringLiteral("customer"),
                   c.id);
    transaction.commit();
}

void CustomerService::setActive(qint64 id, bool active)
{
    if (!m_account.may(QStringLiteral("void_payments")))
        throw Error(T("customers.admins_only"));
    const Customer c = customer(id);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE customers SET active = :active, updated_at = :now WHERE id = :id"));
    q.bind(QStringLiteral(":active"), active ? 1 : 0);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::CustomerChanged,
                   QStringLiteral("Customer %1 %2.").arg(c.label(), active ? QStringLiteral("activated")
                                                                           : QStringLiteral("deactivated")),
                   QStringLiteral("customer"), id);
    transaction.commit();
}

// --- Balances (FR-K2) ---

CustomerBalance CustomerService::balance(qint64 customerId) const
{
    CustomerBalance balance;
    balance.customer = customer(customerId);
    for (const Bill &b : m_bills.customerBills(customerId, true)) {
        const BillDue due = b.due();
        balance.owedA = checkedAdd(balance.owedA, due.a);
        balance.owedB = checkedAdd(balance.owedB, due.b);
        balance.owedC = checkedAdd(balance.owedC, due.c);
        if (balance.unpaidBills++ == 0)
            balance.oldestUnpaid = b.date;
    }
    Query q(m_db, QStringLiteral("SELECT COALESCE(SUM(p.amount_a), 0) - COALESCE((SELECT SUM(a.amount_a) FROM "
                                 "customer_allocations a JOIN customer_payments x ON x.id = a.payment_id WHERE "
                                 "x.customer_id = :id1 AND x.voided = 0), 0), COALESCE(SUM(p.amount_b), 0) - "
                                 "COALESCE((SELECT SUM(a.amount_b) FROM customer_allocations a JOIN customer_payments x "
                                 "ON x.id = a.payment_id WHERE x.customer_id = :id2 AND x.voided = 0), 0), "
                                 "COALESCE(SUM(p.amount_c), 0) - COALESCE((SELECT SUM(a.amount_c) FROM customer_allocations a "
                                 "JOIN customer_payments x ON x.id = a.payment_id WHERE x.customer_id = :id4 AND "
                                 "x.voided = 0), 0) "
                                 "FROM customer_payments p WHERE p.customer_id = :id3 AND p.voided = 0"));
    q.bind(QStringLiteral(":id1"), customerId);
    q.bind(QStringLiteral(":id2"), customerId);
    q.bind(QStringLiteral(":id3"), customerId);
    q.bind(QStringLiteral(":id4"), customerId);
    q.exec();
    if (q.next()) {
        balance.creditA = q.int64(0);
        balance.creditB = q.int64(1);
        balance.creditC = q.int64(2);
    }
    return balance;
}

QList<CustomerBalance> CustomerService::balances(bool includeInactive) const
{
    QList<CustomerBalance> list;
    for (const Customer &c : customers(includeInactive))
        list << balance(c.id);
    return list;
}

// --- Payments (FR-K3) ---

QList<CustomerAllocation> CustomerService::planFor(const QList<qint64> &billIds, qint64 customerId, qint64 amountA,
                                                   qint64 amountB, qint64 amountC, qint64 *leftA, qint64 *leftB,
                                                   qint64 *leftC) const
{
    QList<Bill> bills;
    if (billIds.isEmpty()) {
        bills = m_bills.customerBills(customerId, true);
    } else {
        for (qint64 id : billIds) {
            const Bill b = m_bills.bill(id);
            if (b.customerId != customerId || b.cancelled)
                throw Error(T("customers.bill_not_theirs").arg(b.number).arg(toDateText(b.date)));
            bills << b;
        }
    }
    QList<CustomerAllocation> plan;
    qint64 a = amountA, b = amountB, c = amountC;
    for (const Bill &bill : bills) {
        qint64 takeA = 0, takeB = 0, takeC = 0;
        payTowards(bill.totalA, bill.totalB, bill.totalC, bill.paidA(), bill.paidB(), bill.paidC(), a, b, c, &takeA,
                   &takeB, &takeC);
        if (takeA == 0 && takeB == 0 && takeC == 0)
            continue;
        CustomerAllocation allocation;
        allocation.billId = bill.id;
        allocation.billDate = bill.date;
        allocation.billNumber = bill.number;
        allocation.amountA = takeA;
        allocation.amountB = takeB;
        allocation.amountC = takeC;
        plan << allocation;
        a -= takeA;
        b -= takeB;
        c -= takeC;
    }
    if (leftA)
        *leftA = a;
    if (leftB)
        *leftB = b;
    if (leftC)
        *leftC = c;
    return plan;
}

QList<CustomerAllocation> CustomerService::plan(const CustomerPaymentInput &input, qint64 *leftA, qint64 *leftB,
                                                qint64 *leftC) const
{
    return planFor(input.billIds, input.customerId, qMax<qint64>(0, input.amountA), qMax<qint64>(0, input.amountB),
                   qMax<qint64>(0, input.amountC), leftA, leftB, leftC);
}

qint64 CustomerService::takePayment(const CustomerPaymentInput &input)
{
    const Customer c = customer(input.customerId);
    if (!input.date.isValid())
        throw Error(T("customers.choose_date"));
    if (input.date > localToday(m_clock))
        throw Error(T("customers.payment_future"));
    if (input.amountA < 0 || input.amountB < 0 || input.amountC < 0)
        throw Error(T("customers.amount_below_zero"));
    if (input.amountA == 0 && input.amountB == 0 && input.amountC == 0)
        throw Error(T("customers.enter_amount"));
    const Currency home = m_currencies.home();
    const Currency second = m_currencies.second();
    const Currency third = m_currencies.third();
    if ((input.amountB > 0 && !second.isValid()) || (input.amountC > 0 && !third.isValid()))
        throw Error(T("bills.no_second_currency"));
    const QString note = input.note.simplified();
    if (note.size() > 500)
        throw Error(T("customers.note_too_long"));

    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO customer_payments (customer_id, payment_date, amount_a, amount_b, amount_c, method, "
                                 "note, created_by, created_at) VALUES (:customer, :date, :a, :b, :c, :method, :note, :user, "
                                 ":now)"));
    q.bind(QStringLiteral(":customer"), c.id);
    q.bind(QStringLiteral(":date"), toDateText(input.date));
    q.bind(QStringLiteral(":a"), input.amountA);
    q.bind(QStringLiteral(":b"), input.amountB);
    q.bind(QStringLiteral(":c"), input.amountC);
    q.bind(QStringLiteral(":method"), paymentMethodCode(input.method));
    q.bind(QStringLiteral(":note"), note);
    q.bind(QStringLiteral(":user"), m_account.username());
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.exec();
    const qint64 id = q.lastInsertId();
    if (input.billIds.isEmpty()) {
        // The oldest bills first; any other unused credit of the customer is used too.
        m_bills.settle(c.id);
    } else {
        for (const CustomerAllocation &a : planFor(input.billIds, c.id, input.amountA, input.amountB, input.amountC,
                                                   nullptr, nullptr, nullptr)) {
            Query insert(m_db, QStringLiteral("INSERT INTO customer_allocations (payment_id, bill_id, amount_a, amount_b, "
                                              "amount_c, created_at) VALUES (:payment, :bill, :a, :b, :c, :now)"));
            insert.bind(QStringLiteral(":payment"), id);
            insert.bind(QStringLiteral(":bill"), a.billId);
            insert.bind(QStringLiteral(":a"), a.amountA);
            insert.bind(QStringLiteral(":b"), a.amountB);
            insert.bind(QStringLiteral(":c"), a.amountC);
            insert.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
            insert.exec();
        }
    }
    QString amount = formatMoney(input.amountA, home, MoneyLabel::Code);
    if (second.isValid())
        amount += QStringLiteral(" | ") + formatMoney(input.amountB, second, MoneyLabel::Code);
    if (third.isValid())
        amount += QStringLiteral(" | ") + formatMoney(input.amountC, third, MoneyLabel::Code);
    m_audit.record(audit::CustomerPaymentRecorded,
                   QStringLiteral("%1 from %2 on %3 by %4.")
                       .arg(amount, c.label(), toDateText(input.date), paymentMethodCode(input.method)),
                   QStringLiteral("customer_payment"), id);
    transaction.commit();
    return id;
}

void CustomerService::voidPayment(qint64 id, const QString &reason)
{
    if (!m_account.may(QStringLiteral("void_payments")))
        throw Error(T("customers.admins_only"));
    const CustomerPayment p = payment(id);
    if (p.voided)
        throw Error(T("customers.already_voided"));
    const QString why = reason.simplified();
    if (why.isEmpty())
        throw Error(T("customers.void_reason"));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE customer_payments SET voided = 1, void_reason = :reason, voided_at = :now "
                                 "WHERE id = :id"));
    q.bind(QStringLiteral(":reason"), why.left(500));
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    Query remove(m_db, QStringLiteral("DELETE FROM customer_allocations WHERE payment_id = :id"));
    remove.bind(QStringLiteral(":id"), id);
    remove.exec();
    m_bills.settle(p.customerId);
    m_audit.record(audit::CustomerPaymentVoided,
                   QStringLiteral("Payment of %1 from %2 voided: %3").arg(toDateText(p.date), p.customerName, why),
                   QStringLiteral("customer_payment"), id);
    transaction.commit();
}

QList<CustomerPayment> CustomerService::readPayments(const QString &where, qint64 id, const QDate &from,
                                                     const QDate &to) const
{
    Query q(m_db, QStringLiteral("SELECT p.id, p.customer_id, c.name, p.payment_date, p.amount_a, p.amount_b, p.method, "
                                 "p.note, p.voided, p.void_reason, p.created_by, p.amount_c FROM customer_payments p JOIN customers c "
                                 "ON c.id = p.customer_id WHERE ")
                      + where + QStringLiteral(" ORDER BY p.payment_date, p.id"));
    if (where.contains(QLatin1String(":id")))
        q.bind(QStringLiteral(":id"), id);
    if (where.contains(QLatin1String(":from")))
        q.bind(QStringLiteral(":from"), toDateText(from));
    if (where.contains(QLatin1String(":to")))
        q.bind(QStringLiteral(":to"), toDateText(to));
    q.exec();
    QList<CustomerPayment> list;
    while (q.next()) {
        CustomerPayment p;
        p.id = q.int64(0);
        p.customerId = q.int64(1);
        p.customerName = q.text(2);
        p.date = fromDateText(q.text(3));
        p.amountA = q.int64(4);
        p.amountB = q.int64(5);
        p.method = paymentMethodFromCode(q.text(6));
        p.note = q.text(7);
        p.voided = q.int64(8) != 0;
        p.voidReason = q.text(9);
        p.createdBy = q.text(10);
        p.amountC = q.int64(11);
        list << p;
    }
    for (CustomerPayment &p : list) {
        Query a(m_db, QStringLiteral("SELECT a.bill_id, b.business_date, b.number, a.amount_a, a.amount_b, a.amount_c FROM "
                                     "customer_allocations a JOIN bills b ON b.id = a.bill_id WHERE a.payment_id = :id "
                                     "ORDER BY a.id"));
        a.bind(QStringLiteral(":id"), p.id);
        a.exec();
        while (a.next()) {
            CustomerAllocation allocation;
            allocation.billId = a.int64(0);
            allocation.billDate = fromDateText(a.text(1));
            allocation.billNumber = int(a.int64(2));
            allocation.amountA = a.int64(3);
            allocation.amountB = a.int64(4);
            allocation.amountC = a.int64(5);
            p.allocations << allocation;
        }
    }
    return list;
}

QList<CustomerPayment> CustomerService::payments(qint64 customerId) const
{
    QList<CustomerPayment> list = readPayments(QStringLiteral("p.customer_id = :id"), customerId, QDate(), QDate());
    std::reverse(list.begin(), list.end());
    return list;
}

CustomerPayment CustomerService::payment(qint64 id) const
{
    const QList<CustomerPayment> found = readPayments(QStringLiteral("p.id = :id"), id, QDate(), QDate());
    if (found.isEmpty())
        throw Error(T("customers.no_such_payment"));
    return found.first();
}

QList<CustomerPayment> CustomerService::paymentsBetween(const QDate &from, const QDate &to) const
{
    return readPayments(QStringLiteral("p.voided = 0 AND p.payment_date >= :from AND p.payment_date <= :to"), 0, from, to);
}

// --- Statement (FR-K4) ---

CustomerStatement CustomerService::statement(qint64 customerId, const QDate &from, const QDate &to) const
{
    CustomerStatement st;
    st.customer = customer(customerId);
    st.from = from;
    st.to = to;

    struct Event
    {
        QDate date;
        int order; // bills before payments on the same day
        qint64 sequence;
        int index;
    };
    const QList<Bill> bills = m_bills.customerBills(customerId, false, true);
    const QList<CustomerPayment> payments = readPayments(QStringLiteral("p.customer_id = :id"), customerId, QDate(), QDate());
    QList<Event> events;
    for (int i = 0; i < bills.size(); ++i)
        events << Event{ bills.at(i).date, 0, bills.at(i).number, i };
    for (int i = 0; i < payments.size(); ++i)
        events << Event{ payments.at(i).date, 1, payments.at(i).id, i };
    std::stable_sort(events.begin(), events.end(), [](const Event &x, const Event &y) {
        if (x.date != y.date)
            return x.date < y.date;
        if (x.order != y.order)
            return x.order < y.order;
        return x.sequence < y.sequence;
    });

    // Bills seen so far, with what had been paid on them by then; payments for bills not seen yet are credit.
    QMap<qint64, Bill> seen;
    struct Three
    {
        qint64 a = 0, b = 0, c = 0;
    };
    QMap<qint64, Three> pending;
    qint64 creditA = 0, creditB = 0, creditC = 0;
    for (const Event &e : events) {
        CustomerStatementLine line;
        line.date = e.date;
        if (e.order == 0) {
            Bill b = bills.at(e.index);
            line.kind = CustomerStatementLine::Bill;
            line.id = b.id;
            line.description = T("customers.statement_bill").arg(b.number);
            if (!b.place().isEmpty())
                line.description += QStringLiteral(", ") + b.place();
            line.chargedA = b.totalA;
            line.chargedB = b.totalB;
            line.chargedC = b.totalC;
            line.paidA = b.paidNowA;
            line.paidB = b.paidNowB;
            line.paidC = b.paidNowC;
            line.counts = !b.cancelled;
            if (b.cancelled) {
                line.description += QStringLiteral(" ") + T("customers.cancelled_because").arg(b.cancelReason);
            } else {
                b.paidLaterA = 0;
                b.paidLaterB = 0;
                b.paidLaterC = 0;
                const Three early = pending.take(b.id);
                b.paidLaterA += early.a;
                b.paidLaterB += early.b;
                b.paidLaterC += early.c;
                creditA -= early.a;
                creditB -= early.b;
                creditC -= early.c;
                seen.insert(b.id, b);
            }
        } else {
            const CustomerPayment &p = payments.at(e.index);
            line.kind = CustomerStatementLine::Payment;
            line.id = p.id;
            line.description = T("customers.statement_payment").arg(paymentMethodName(p.method));
            if (!p.note.isEmpty())
                line.description += QStringLiteral(": ") + p.note;
            line.paidA = p.amountA;
            line.paidB = p.amountB;
            line.paidC = p.amountC;
            line.counts = !p.voided;
            if (p.voided) {
                line.description += QStringLiteral(" ") + T("customers.voided_because").arg(p.voidReason);
            } else {
                creditA += p.amountA;
                creditB += p.amountB;
                creditC += p.amountC;
                for (const CustomerAllocation &a : p.allocations) {
                    if (seen.contains(a.billId)) {
                        seen[a.billId].paidLaterA += a.amountA;
                        seen[a.billId].paidLaterB += a.amountB;
                        seen[a.billId].paidLaterC += a.amountC;
                        creditA -= a.amountA;
                        creditB -= a.amountB;
                        creditC -= a.amountC;
                    } else {
                        pending[a.billId].a += a.amountA;
                        pending[a.billId].b += a.amountB;
                        pending[a.billId].c += a.amountC;
                    }
                }
            }
        }
        for (const Bill &b : seen) {
            const BillDue due = b.due();
            line.owedA = checkedAdd(line.owedA, due.a);
            line.owedB = checkedAdd(line.owedB, due.b);
            line.owedC = checkedAdd(line.owedC, due.c);
        }
        line.creditA = creditA;
        line.creditB = creditB;
        line.creditC = creditC;
        if (e.date < from) {
            st.opening.owedA = line.owedA;
            st.opening.owedB = line.owedB;
            st.opening.owedC = line.owedC;
            st.opening.creditA = line.creditA;
            st.opening.creditB = line.creditB;
            st.opening.creditC = line.creditC;
        } else if (e.date <= to) {
            st.lines << line;
        }
    }
    st.opening.date = from;
    st.opening.description = T("customers.brought_forward");
    return st;
}

} // namespace rm
