#include "payments.h"
#include "texts.h"

#include "audit.h"
#include "clock.h"
#include "csv.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "money.h"
#include "receipts.h"
#include "settings.h"
#include "suppliers.h"

#include <QSet>

#include <algorithm>

namespace rm {

namespace {

const char *const kMethodCodes[] = { "cash", "bank_transfer", "card", "cheque", "other" };

QString esc(const QString &text)
{
    return text.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
}

const char kPayablesSql[] =
    "SELECT r.id, r.supplier_id, s.name, r.invoice_number, r.invoice_date, r.due_date, r.currency, r.rate, r.total, "
    "(SELECT coalesce(sum(x.credit), 0) FROM supplier_returns x JOIN receipt_lines l ON l.id = x.receipt_line_id "
    " WHERE l.receipt_id = r.id AND x.status = 'posted'), "
    "(SELECT coalesce(sum(a.amount), 0) FROM payment_allocations a JOIN payments p ON p.id = a.payment_id "
    " WHERE a.receipt_id = r.id AND p.status = 'posted') "
    "FROM receipts r JOIN suppliers s ON s.id = r.supplier_id WHERE r.status = 'posted' ";

Payable readPayable(const Query &q)
{
    Payable p;
    p.receiptId = q.int64(0);
    p.number = ReceiptService::number(p.receiptId);
    p.supplierId = q.int64(1);
    p.supplierName = q.text(2);
    p.invoiceNumber = q.text(3);
    p.invoiceDate = fromDateText(q.text(4));
    p.dueDate = fromDateText(q.text(5));
    p.currency = q.text(6);
    p.rate = q.int64(7);
    p.total = q.int64(8);
    p.credited = q.int64(9);
    p.paid = q.int64(10);
    p.outstanding = p.total - p.credited - p.paid;
    return p;
}

} // namespace

QList<PaymentMethod> paymentMethods()
{
    return QList<PaymentMethod>() << PaymentMethod::Cash << PaymentMethod::BankTransfer << PaymentMethod::Card
                                  << PaymentMethod::Cheque << PaymentMethod::Other;
}

QString paymentMethodName(PaymentMethod method)
{
    switch (method) {
    case PaymentMethod::Cash:
        return T("payments.cash");
    case PaymentMethod::BankTransfer:
        return T("payments.bank_transfer");
    case PaymentMethod::Card:
        return T("payments.card");
    case PaymentMethod::Cheque:
        return T("payments.cheque");
    case PaymentMethod::Other:
        break;
    }
    return T("payments.other");
}

QString paymentMethodCode(PaymentMethod method)
{
    return QString::fromLatin1(kMethodCodes[int(method)]);
}

PaymentMethod paymentMethodFromCode(const QString &code)
{
    for (int i = 0; i < 5; ++i) {
        if (code == QLatin1String(kMethodCodes[i]))
            return PaymentMethod(i);
    }
    return PaymentMethod::Other;
}

int Payable::daysOverdue(const QDate &today) const
{
    return outstanding > 0 && dueDate < today ? int(dueDate.daysTo(today)) : 0;
}

QString Payment::number() const
{
    return PaymentService::number(id);
}

QString PaymentService::number(qint64 id)
{
    return QStringLiteral("PAY-%1").arg(id, 5, 10, QLatin1Char('0'));
}

PaymentService::PaymentService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies,
                               SupplierService &suppliers, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_settings(settings)
    , m_currencies(currencies)
    , m_suppliers(suppliers)
    , m_clock(clock)
{
}

// --- Payables ---

QList<Payable> PaymentService::payables(qint64 supplierId, const QString &currency, bool openOnly) const
{
    QString sql = QString::fromLatin1(kPayablesSql);
    if (supplierId != 0)
        sql += QStringLiteral("AND r.supplier_id = :supplier ");
    if (!currency.isEmpty())
        sql += QStringLiteral("AND r.currency = :currency ");
    sql += QStringLiteral("ORDER BY r.due_date, r.invoice_date, r.id");
    Query q(m_db, sql);
    if (supplierId != 0)
        q.bind(QStringLiteral(":supplier"), supplierId);
    if (!currency.isEmpty())
        q.bind(QStringLiteral(":currency"), currency);
    q.exec();
    QList<Payable> result;
    while (q.next()) {
        const Payable p = readPayable(q);
        if (!openOnly || p.outstanding > 0)
            result << p;
    }
    return result;
}

Payable PaymentService::payable(qint64 receiptId) const
{
    Query q(m_db, QString::fromLatin1(kPayablesSql) + QStringLiteral("AND r.id = :id"));
    q.bind(QStringLiteral(":id"), receiptId);
    q.exec();
    if (!q.next())
        throw Error(T("payments.isn_t_delivery_that_stands").arg(ReceiptService::number(receiptId)));
    return readPayable(q);
}

QList<Payable> PaymentService::dueBy(const QDate &date) const
{
    QList<Payable> result;
    for (const Payable &p : payables()) {
        if (p.dueDate <= date)
            result << p;
    }
    return result;
}

QList<SupplierBalance> PaymentService::balances(qint64 supplierId) const
{
    const QDate today = localToday(m_clock);
    QMap<QPair<QString, QString>, SupplierBalance> byKey; // (supplier name, currency)
    for (const Payable &p : payables(supplierId)) {
        SupplierBalance &b = byKey[qMakePair(p.supplierName.toLower() + QString::number(p.supplierId), p.currency)];
        b.supplierId = p.supplierId;
        b.supplierName = p.supplierName;
        b.currency = p.currency;
        b.owed += p.outstanding;
        if (p.dueDate < today)
            b.overdue += p.outstanding;
    }
    QString sql = QStringLiteral(
        "SELECT p.supplier_id, s.name, p.currency, sum(p.amount - "
        "(SELECT coalesce(sum(a.amount), 0) FROM payment_allocations a WHERE a.payment_id = p.id)) "
        "FROM payments p JOIN suppliers s ON s.id = p.supplier_id WHERE p.status = 'posted' ");
    if (supplierId != 0)
        sql += QStringLiteral("AND p.supplier_id = :supplier ");
    sql += QStringLiteral("GROUP BY p.supplier_id, s.name, p.currency");
    Query q(m_db, sql);
    if (supplierId != 0)
        q.bind(QStringLiteral(":supplier"), supplierId);
    q.exec();
    while (q.next()) {
        const qint64 credit = q.int64(3);
        if (credit == 0)
            continue;
        SupplierBalance &b = byKey[qMakePair(q.text(1).toLower() + QString::number(q.int64(0)), q.text(2))];
        b.supplierId = q.int64(0);
        b.supplierName = q.text(1);
        b.currency = q.text(2);
        b.credit += credit;
    }
    return byKey.values();
}

qint64 PaymentService::availableCredit(qint64 supplierId, const QString &currency) const
{
    Query q(m_db, QStringLiteral("SELECT coalesce(sum(p.amount - "
                                 "(SELECT coalesce(sum(a.amount), 0) FROM payment_allocations a WHERE a.payment_id = p.id)), 0) "
                                 "FROM payments p WHERE p.status = 'posted' AND p.supplier_id = :supplier "
                                 "AND p.currency = :currency"));
    q.bind(QStringLiteral(":supplier"), supplierId);
    q.bind(QStringLiteral(":currency"), currency);
    q.exec();
    return q.next() ? q.int64(0) : 0;
}

qint64 PaymentService::allocatedTo(qint64 receiptId) const
{
    Query q(m_db, QStringLiteral("SELECT coalesce(sum(a.amount), 0) FROM payment_allocations a "
                                 "JOIN payments p ON p.id = a.payment_id WHERE a.receipt_id = :id AND p.status = 'posted'"));
    q.bind(QStringLiteral(":id"), receiptId);
    q.exec();
    return q.next() ? q.int64(0) : 0;
}

// --- Payments ---

QList<AllocationInput> PaymentService::suggestAllocation(qint64 supplierId, const QString &currency, qint64 amount) const
{
    QList<AllocationInput> result;
    qint64 left = amount;
    for (const Payable &p : payables(supplierId, currency)) {
        if (left <= 0)
            break;
        AllocationInput a;
        a.receiptId = p.receiptId;
        a.amount = qMin(left, p.outstanding);
        left -= a.amount;
        result << a;
    }
    return result;
}

void PaymentService::insertAllocation(qint64 paymentId, qint64 receiptId, const QDate &date, qint64 amount)
{
    const Currency home = m_currencies.home();
    Query info(m_db, QStringLiteral("SELECT p.currency, p.rate, r.rate FROM payments p, receipts r "
                                    "WHERE p.id = :payment AND r.id = :receipt"));
    info.bind(QStringLiteral(":payment"), paymentId);
    info.bind(QStringLiteral(":receipt"), receiptId);
    info.exec();
    if (!info.next())
        throw Error(T("payments.payment_or_delivery_no_longer"));
    const Currency currency = m_currencies.find(info.text(0));
    Query insert(m_db, QStringLiteral("INSERT INTO payment_allocations (payment_id, receipt_id, allocation_date, amount, "
                                      "amount_home, receipt_home, created_at) VALUES (:payment, :receipt, :date, "
                                      ":amount, :amount_home, :receipt_home, :now)"));
    insert.bind(QStringLiteral(":payment"), paymentId);
    insert.bind(QStringLiteral(":receipt"), receiptId);
    insert.bind(QStringLiteral(":date"), toDateText(date));
    insert.bind(QStringLiteral(":amount"), amount);
    insert.bind(QStringLiteral(":amount_home"), toHome(amount, currency, info.int64(1), home));
    insert.bind(QStringLiteral(":receipt_home"), toHome(amount, currency, info.int64(2), home));
    insert.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    insert.exec();
}

qint64 PaymentService::record(const PaymentInput &in, bool saveRate)
{
    const Supplier supplier = m_suppliers.get(in.supplierId);
    const Currency home = m_currencies.home();
    const Currency currency = m_currencies.find(in.currency);
    if (!currency.isValid())
        throw Error(T("payments.choose_currency_of_payment"));
    if (!in.date.isValid())
        throw Error(T("payments.enter_date_of_payment"));
    if (in.date > localToday(m_clock))
        throw Error(T("payments.payment_can_t_be_dated"));
    if (in.amount <= 0)
        throw Error(T("payments.enter_amount_paid"));
    const bool isHome = currency.code == home.code;
    const qint64 rate = isHome ? kRateOne : in.rate;
    if (rate <= 0)
        throw Error(T("payments.enter_exchange_rate_how_many").arg(home.code, currency.code));

    QList<AllocationInput> allocations =
        in.autoAllocate ? suggestAllocation(in.supplierId, currency.code, in.amount) : in.allocations;
    qint64 allocated = 0;
    QSet<qint64> seen;
    for (const AllocationInput &a : allocations) {
        if (a.amount == 0)
            continue;
        if (a.amount < 0)
            throw Error(T("payments.amount_paid_against_delivery_can"));
        if (seen.contains(a.receiptId))
            throw Error(T("payments.is_listed_twice").arg(ReceiptService::number(a.receiptId)));
        seen.insert(a.receiptId);
        const Payable p = payable(a.receiptId);
        if (p.supplierId != supplier.id || p.currency != currency.code)
            throw Error(T("payments.isn_t_from_in").arg(p.number, supplier.name, currency.code));
        if (a.amount > p.outstanding)
            throw Error(T("payments.is_paid_more_than_still")
                            .arg(p.number, formatMoney(p.outstanding, currency, MoneyLabel::Code)));
        allocated = checkedAdd(allocated, a.amount);
    }
    if (allocated > in.amount)
        throw Error(T("payments.amounts_paid_against_deliveries_add"));

    Transaction transaction(m_db);
    if (saveRate && !isHome)
        m_currencies.saveRate(currency.code, in.date, rate);
    Query insert(m_db, QStringLiteral("INSERT INTO payments (supplier_id, payment_date, currency, amount, rate, amount_home, "
                                      "method, reference, note, created_at) VALUES (:supplier, :date, :currency, "
                                      ":amount, :rate, :home, :method, :reference, :note, :now)"));
    insert.bind(QStringLiteral(":supplier"), supplier.id);
    insert.bind(QStringLiteral(":date"), toDateText(in.date));
    insert.bind(QStringLiteral(":currency"), currency.code);
    insert.bind(QStringLiteral(":amount"), in.amount);
    insert.bind(QStringLiteral(":rate"), rate);
    insert.bind(QStringLiteral(":home"), toHome(in.amount, currency, rate, home));
    insert.bind(QStringLiteral(":method"), paymentMethodCode(in.method));
    insert.bind(QStringLiteral(":reference"), in.reference.trimmed());
    insert.bind(QStringLiteral(":note"), in.note.trimmed());
    insert.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    insert.exec();
    const qint64 id = insert.lastInsertId();
    for (const AllocationInput &a : allocations) {
        if (a.amount > 0)
            insertAllocation(id, a.receiptId, in.date, a.amount);
    }
    m_audit.record(audit::PaymentRecorded,
                   QStringLiteral("%1 to %2: %3 by %4, %5 against %6 deliveries.")
                       .arg(number(id), supplier.name, formatMoney(in.amount, currency, MoneyLabel::Code),
                            paymentMethodCode(in.method), formatMoney(allocated, currency, MoneyLabel::Code))
                       .arg(seen.size()),
                   QStringLiteral("payment"), id);
    transaction.commit();
    return id;
}

void PaymentService::voidPayment(qint64 id, const QString &reason)
{
    if (reason.trimmed().isEmpty())
        throw Error(T("payments.give_reason_for_voiding_payment"));
    const Payment p = get(id);
    if (p.voided)
        throw Error(T("payments.has_already_been_voided").arg(p.number()));
    Transaction transaction(m_db);
    Query update(m_db, QStringLiteral("UPDATE payments SET status = 'voided', voided_at = :now, void_reason = :reason "
                                      "WHERE id = :id"));
    update.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    update.bind(QStringLiteral(":reason"), reason.trimmed());
    update.bind(QStringLiteral(":id"), id);
    update.exec();
    m_audit.record(audit::PaymentVoided, QStringLiteral("%1 voided: %2").arg(p.number(), reason.trimmed()),
                   QStringLiteral("payment"), id);
    transaction.commit();
}

QList<Allocation> PaymentService::allocations(qint64 paymentId) const
{
    Query q(m_db, QStringLiteral("SELECT a.receipt_id, r.invoice_number, min(a.allocation_date), sum(a.amount), "
                                 "sum(a.amount_home), sum(a.receipt_home) FROM payment_allocations a "
                                 "JOIN receipts r ON r.id = a.receipt_id WHERE a.payment_id = :id "
                                 "GROUP BY a.receipt_id, r.invoice_number ORDER BY min(a.id)"));
    q.bind(QStringLiteral(":id"), paymentId);
    q.exec();
    QList<Allocation> result;
    while (q.next()) {
        Allocation a;
        a.receiptId = q.int64(0);
        a.receiptNumber = ReceiptService::number(a.receiptId);
        a.invoiceNumber = q.text(1);
        a.date = fromDateText(q.text(2));
        a.amount = q.int64(3);
        a.amountHome = q.int64(4);
        a.receiptHome = q.int64(5);
        if (a.amount != 0)
            result << a;
    }
    return result;
}

namespace {

const char kPaymentSql[] = "SELECT p.id, p.supplier_id, s.name, p.payment_date, p.currency, p.amount, p.rate, "
                           "p.amount_home, p.method, p.reference, p.note, p.status, p.voided_at, p.void_reason, "
                           "(SELECT coalesce(sum(a.amount), 0) FROM payment_allocations a WHERE a.payment_id = p.id) "
                           "FROM payments p JOIN suppliers s ON s.id = p.supplier_id ";

Payment readPayment(const Query &q)
{
    Payment p;
    p.id = q.int64(0);
    p.supplierId = q.int64(1);
    p.supplierName = q.text(2);
    p.date = fromDateText(q.text(3));
    p.currency = q.text(4);
    p.amount = q.int64(5);
    p.rate = q.int64(6);
    p.amountHome = q.int64(7);
    p.method = paymentMethodFromCode(q.text(8));
    p.reference = q.text(9);
    p.note = q.text(10);
    p.voided = q.text(11) == QLatin1String("voided");
    p.voidedAt = fromIsoUtc(q.text(12));
    p.voidReason = q.text(13);
    p.allocated = q.int64(14);
    return p;
}

} // namespace

Payment PaymentService::get(qint64 id) const
{
    Query q(m_db, QString::fromLatin1(kPaymentSql) + QStringLiteral("WHERE p.id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(T("payments.that_payment_no_longer_exists"));
    Payment p = readPayment(q);
    p.allocations = allocations(id);
    return p;
}

QList<Payment> PaymentService::list(const PaymentFilter &filter) const
{
    QString sql = QString::fromLatin1(kPaymentSql) + QStringLiteral("WHERE 1 = 1 ");
    if (filter.supplierId != 0)
        sql += QStringLiteral("AND p.supplier_id = :supplier ");
    if (filter.from.isValid())
        sql += QStringLiteral("AND p.payment_date >= :from ");
    if (filter.to.isValid())
        sql += QStringLiteral("AND p.payment_date <= :to ");
    if (!filter.includeVoided)
        sql += QStringLiteral("AND p.status = 'posted' ");
    sql += QStringLiteral("ORDER BY p.payment_date DESC, p.id DESC");
    Query q(m_db, sql);
    if (filter.supplierId != 0)
        q.bind(QStringLiteral(":supplier"), filter.supplierId);
    if (filter.from.isValid())
        q.bind(QStringLiteral(":from"), toDateText(filter.from));
    if (filter.to.isValid())
        q.bind(QStringLiteral(":to"), toDateText(filter.to));
    q.exec();
    QList<Payment> result;
    while (q.next())
        result << readPayment(q);
    return result;
}

qint64 PaymentService::applyCredit(qint64 receiptId, const QDate &date)
{
    const Payable target = payable(receiptId);
    if (target.outstanding <= 0)
        return 0;
    Query q(m_db, QStringLiteral("SELECT p.id, p.amount - (SELECT coalesce(sum(a.amount), 0) FROM payment_allocations a "
                                 "WHERE a.payment_id = p.id) FROM payments p WHERE p.status = 'posted' "
                                 "AND p.supplier_id = :supplier AND p.currency = :currency "
                                 "ORDER BY p.payment_date, p.id"));
    q.bind(QStringLiteral(":supplier"), target.supplierId);
    q.bind(QStringLiteral(":currency"), target.currency);
    q.exec();
    QList<QPair<qint64, qint64>> credits;
    while (q.next()) {
        if (q.int64(1) > 0)
            credits << qMakePair(q.int64(0), q.int64(1));
    }
    if (credits.isEmpty())
        return 0;
    Transaction transaction(m_db);
    qint64 left = target.outstanding;
    qint64 used = 0;
    for (const auto &credit : credits) {
        if (left <= 0)
            break;
        const qint64 amount = qMin(left, credit.second);
        insertAllocation(credit.first, receiptId, date, amount);
        left -= amount;
        used += amount;
    }
    const Currency currency = m_currencies.find(target.currency);
    m_audit.record(audit::CreditApplied,
                   QStringLiteral("%1 of credit with %2 used against %3.")
                       .arg(formatMoney(used, currency, MoneyLabel::Code), target.supplierName, target.number),
                   QStringLiteral("receipt"), receiptId);
    transaction.commit();
    return used;
}

void PaymentService::releaseOverpayment(qint64 receiptId, const QDate &date)
{
    const Payable p = payable(receiptId);
    qint64 excess = -p.outstanding; // paid more than total less returns
    if (excess <= 0)
        return;
    Query q(m_db, QStringLiteral("SELECT a.payment_id, sum(a.amount) FROM payment_allocations a "
                                 "JOIN payments p ON p.id = a.payment_id WHERE a.receipt_id = :id AND p.status = 'posted' "
                                 "GROUP BY a.payment_id ORDER BY a.payment_id DESC"));
    q.bind(QStringLiteral(":id"), receiptId);
    q.exec();
    QList<QPair<qint64, qint64>> paid;
    while (q.next()) {
        if (q.int64(1) > 0)
            paid << qMakePair(q.int64(0), q.int64(1));
    }
    Transaction transaction(m_db);
    for (const auto &payment : paid) {
        if (excess <= 0)
            break;
        const qint64 amount = qMin(excess, payment.second);
        insertAllocation(payment.first, receiptId, date, -amount);
        excess -= amount;
    }
    m_audit.record(audit::CreditApplied,
                   QStringLiteral("%1 was paid more than it owes after a return; the difference is credit with %2.")
                       .arg(p.number, p.supplierName),
                   QStringLiteral("receipt"), receiptId);
    transaction.commit();
}

// --- Exchange differences ---

qint64 PaymentService::exchangeDifference(const QDate &from, const QDate &to) const
{
    Query q(m_db, QStringLiteral("SELECT coalesce(sum(a.receipt_home - a.amount_home), 0) FROM payment_allocations a "
                                 "JOIN payments p ON p.id = a.payment_id WHERE p.status = 'posted' "
                                 "AND a.allocation_date >= :from AND a.allocation_date <= :to"));
    q.bind(QStringLiteral(":from"), toDateText(from));
    q.bind(QStringLiteral(":to"), toDateText(to));
    q.exec();
    return q.next() ? q.int64(0) : 0;
}

// --- Statements ---

Statement PaymentService::statement(qint64 supplierId, const QDate &from, const QDate &to) const
{
    const Supplier supplier = m_suppliers.get(supplierId);
    Statement s;
    s.supplierId = supplierId;
    s.supplierName = supplier.name;
    s.from = from;
    s.to = to;

    QList<StatementLine> all;
    {
        Query q(m_db, QStringLiteral("SELECT id, invoice_date, invoice_number, currency, total, status FROM receipts "
                                     "WHERE supplier_id = :supplier AND invoice_date <= :to"));
        q.bind(QStringLiteral(":supplier"), supplierId);
        q.bind(QStringLiteral(":to"), toDateText(to));
        q.exec();
        while (q.next()) {
            StatementLine line;
            line.kind = StatementLine::Delivery;
            line.number = ReceiptService::number(q.int64(0));
            line.date = fromDateText(q.text(1));
            line.reference = q.text(2);
            line.currency = q.text(3);
            line.debit = q.int64(4);
            line.excluded = q.text(5) == QLatin1String("reversed");
            all << line;
        }
    }
    {
        Query q(m_db, QStringLiteral("SELECT x.id, x.return_date, r.id, x.credit, r.currency, x.status, i.name "
                                     "FROM supplier_returns x JOIN receipt_lines l ON l.id = x.receipt_line_id "
                                     "JOIN receipts r ON r.id = l.receipt_id JOIN ingredients i ON i.id = l.ingredient_id "
                                     "WHERE r.supplier_id = :supplier AND x.return_date <= :to"));
        q.bind(QStringLiteral(":supplier"), supplierId);
        q.bind(QStringLiteral(":to"), toDateText(to));
        q.exec();
        while (q.next()) {
            StatementLine line;
            line.kind = StatementLine::Return;
            SupplierReturn x;
            x.id = q.int64(0);
            line.number = x.number();
            line.date = fromDateText(q.text(1));
            line.reference = ReceiptService::number(q.int64(2));
            line.credit = q.int64(3);
            line.currency = q.text(4);
            line.excluded = q.text(5) == QLatin1String("reversed");
            line.description = q.text(6);
            all << line;
        }
    }
    {
        Query q(m_db, QStringLiteral("SELECT id, payment_date, reference, currency, amount, status, method FROM payments "
                                     "WHERE supplier_id = :supplier AND payment_date <= :to"));
        q.bind(QStringLiteral(":supplier"), supplierId);
        q.bind(QStringLiteral(":to"), toDateText(to));
        q.exec();
        while (q.next()) {
            StatementLine line;
            line.kind = StatementLine::Payment;
            line.number = number(q.int64(0));
            line.date = fromDateText(q.text(1));
            line.reference = q.text(2);
            line.currency = q.text(3);
            line.credit = q.int64(4);
            line.excluded = q.text(5) == QLatin1String("voided");
            line.description = paymentMethodName(paymentMethodFromCode(q.text(6)));
            all << line;
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const StatementLine &a, const StatementLine &b) {
        if (a.date != b.date)
            return a.date < b.date;
        if (a.kind != b.kind)
            return a.kind < b.kind;
        return a.number < b.number;
    });

    QMap<QString, qint64> running;
    for (StatementLine line : all) {
        if (line.date < from) {
            if (!line.excluded)
                s.opening[line.currency] = checkedAdd(s.opening.value(line.currency), line.debit - line.credit);
            continue;
        }
        if (!running.contains(line.currency))
            running[line.currency] = s.opening.value(line.currency);
        if (!line.excluded)
            running[line.currency] = checkedAdd(running[line.currency], line.debit - line.credit);
        line.balance = running[line.currency];
        s.lines << line;
    }
    s.closing = s.opening;
    for (auto it = running.constBegin(); it != running.constEnd(); ++it)
        s.closing[it.key()] = it.value();
    return s;
}

QString PaymentService::describe(const StatementLine &line) const
{
    QString text;
    switch (line.kind) {
    case StatementLine::Delivery:
        text = line.reference.isEmpty() ? T("payments.delivery") : T("payments.delivery_invoice").arg(line.reference);
        break;
    case StatementLine::Return:
        text = T("payments.return_of_from").arg(line.description, line.reference);
        break;
    case StatementLine::Payment:
        text = line.reference.isEmpty() ? T("payments.payment").arg(line.description.toLower())
                                        : T("payments.payment_2").arg(line.description.toLower(), line.reference);
        break;
    }
    if (line.excluded)
        text += QLatin1Char(' ') + (line.kind == StatementLine::Payment ? T("payments.voided") : T("payments.reversed"));
    return text;
}

QString PaymentService::statementHtml(const Statement &s) const
{
    QString h;
    h += QStringLiteral("<html><body style=\"font-family: sans-serif; font-size: 10pt;\">");
    h += QStringLiteral("<table width=\"100%\"><tr><td valign=\"top\"><b style=\"font-size: 14pt;\">%1</b><br>%2</td>"
                        "<td valign=\"top\" align=\"right\"><b style=\"font-size: 14pt;\">%3</b><br>%4</td></tr></table>")
             .arg(esc(m_settings.restaurantName()), esc(m_settings.restaurantAddress()), esc(T("payments.supplier_statement")),
                  esc(T("payments.to").arg(toDateText(s.from), toDateText(s.to))));
    h += QStringLiteral("<p><b>%1</b> %2</p>").arg(esc(T("payments.supplier")), esc(s.supplierName));
    QStringList currencies = s.opening.keys();
    for (const StatementLine &line : s.lines) {
        if (!currencies.contains(line.currency))
            currencies << line.currency;
    }
    currencies.sort();
    if (currencies.isEmpty())
        h += QStringLiteral("<p>%1</p>").arg(esc(T("payments.nothing_was_owed_or_paid")));
    for (const QString &code : currencies) {
        const Currency currency = m_currencies.find(code);
        h += QStringLiteral("<h3>%1</h3>").arg(esc(code));
        h += QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"4\" border=\"1\">"
                            "<tr><th align=\"left\">%1</th><th align=\"left\">%2</th><th align=\"left\">%3</th>"
                            "<th align=\"right\">%4</th><th align=\"right\">%5</th><th align=\"right\">%6</th></tr>")
                 .arg(esc(T("payments.date")), esc(T("payments.number")), esc(T("payments.details")), esc(T("payments.owed")), esc(T("payments.paid_or_credited")),
                      esc(T("payments.balance")));
        h += QStringLiteral("<tr><td>%1</td><td></td><td>%2</td><td></td><td></td><td align=\"right\">%3</td></tr>")
                 .arg(esc(toDateText(s.from)), esc(T("payments.opening_balance")),
                      esc(formatAmount(s.opening.value(code), currency)));
        for (const StatementLine &line : s.lines) {
            if (line.currency != code)
                continue;
            h += QStringLiteral("<tr><td>%1</td><td>%2</td><td>%3</td><td align=\"right\">%4</td>"
                                "<td align=\"right\">%5</td><td align=\"right\">%6</td></tr>")
                     .arg(esc(toDateText(line.date)), esc(line.number), esc(describe(line)),
                          esc(line.debit != 0 ? formatAmount(line.debit, currency) : QString()),
                          esc(line.credit != 0 ? formatAmount(line.credit, currency) : QString()),
                          esc(formatAmount(line.balance, currency)));
        }
        h += QStringLiteral("<tr><td>%1</td><td></td><td><b>%2</b></td><td></td><td></td>"
                            "<td align=\"right\"><b>%3</b></td></tr></table>")
                 .arg(esc(toDateText(s.to)), esc(T("payments.closing_balance")),
                      esc(formatMoney(s.closing.value(code), currency, MoneyLabel::Code)));
    }
    h += QStringLiteral("<p style=\"font-size: 8pt;\">%1</p>")
             .arg(esc(T("payments.reversed_deliveries_and_returns_and")));
    h += QStringLiteral("</body></html>");
    return h;
}

QString PaymentService::statementCsv(const Statement &s) const
{
    QString out;
    out += csvLine(QStringList() << csvField(T("payments.supplier_2")) << csvField(T("payments.currency")) << csvField(T("payments.date"))
                                 << csvField(T("payments.number")) << csvField(T("payments.details")) << csvField(T("payments.owed"))
                                 << csvField(T("payments.paid_or_credited")) << csvField(T("payments.balance"))
                                 << csvField(T("payments.counted")));
    QStringList currencies = s.opening.keys();
    for (const StatementLine &line : s.lines) {
        if (!currencies.contains(line.currency))
            currencies << line.currency;
    }
    currencies.sort();
    auto plain = [](qint64 minor, const Currency &currency) { return formatScaled(minor, currency.decimals, currency.decimals, false); };
    for (const QString &code : currencies) {
        const Currency currency = m_currencies.find(code);
        out += csvLine(QStringList() << csvField(s.supplierName) << csvField(code) << csvField(toDateText(s.from), false)
                                     << csvField(QString()) << csvField(T("payments.opening_balance")) << csvField(QString())
                                     << csvField(QString())
                                     << csvField(plain(s.opening.value(code), currency), false) << csvField(T("payments.yes")));
        for (const StatementLine &line : s.lines) {
            if (line.currency != code)
                continue;
            out += csvLine(QStringList()
                           << csvField(s.supplierName) << csvField(code) << csvField(toDateText(line.date), false)
                           << csvField(line.number) << csvField(describe(line))
                           << csvField(line.debit != 0 ? plain(line.debit, currency) : QString(), false)
                           << csvField(line.credit != 0 ? plain(line.credit, currency) : QString(), false)
                           << csvField(plain(line.balance, currency), false)
                           << csvField(line.excluded ? T("payments.no") : T("payments.yes")));
        }
        out += csvLine(QStringList() << csvField(s.supplierName) << csvField(code) << csvField(toDateText(s.to), false)
                                     << csvField(QString()) << csvField(T("payments.closing_balance")) << csvField(QString())
                                     << csvField(QString())
                                     << csvField(plain(s.closing.value(code), currency), false) << csvField(T("payments.yes")));
    }
    return out;
}

} // namespace rm
