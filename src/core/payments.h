#ifndef RM_PAYMENTS_H
#define RM_PAYMENTS_H

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class CurrencyService;
class Database;
class Settings;
class SupplierService;

enum class PaymentMethod { Cash, BankTransfer, Card, Cheque, Other };

// All methods, in the order they are offered.
QList<PaymentMethod> paymentMethods();
// "Bank transfer"
QString paymentMethodName(PaymentMethod method);
// The code stored in the database: "bank_transfer".
QString paymentMethodCode(PaymentMethod method);
PaymentMethod paymentMethodFromCode(const QString &code);

// A delivery as something owed (FR-F1).
struct Payable
{
    qint64 receiptId = 0;
    QString number;
    qint64 supplierId = 0;
    QString supplierName;
    QString invoiceNumber;
    QDate invoiceDate;
    QDate dueDate;
    QString currency;
    qint64 rate = 0;
    qint64 total = 0;
    qint64 credited = 0; // by returns that stand
    qint64 paid = 0;     // by payments that stand
    qint64 outstanding = 0;

    // Days past the due date, or 0 if it isn't overdue.
    int daysOverdue(const QDate &today) const;
};

// What one supplier is owed in one currency.
struct SupplierBalance
{
    qint64 supplierId = 0;
    QString supplierName;
    QString currency;
    qint64 owed = 0;    // still owed on deliveries
    qint64 overdue = 0; // the part of it past its due date
    qint64 credit = 0;  // paid and not yet used against a delivery
    qint64 balance() const { return owed - credit; }
};

struct AllocationInput
{
    qint64 receiptId = 0;
    qint64 amount = 0;
};

struct PaymentInput
{
    qint64 supplierId = 0;
    QDate date;
    QString currency;
    qint64 amount = 0;
    qint64 rate = 0; // kRateOne for the home currency
    PaymentMethod method = PaymentMethod::BankTransfer;
    QString reference;
    QString note;
    // With autoAllocate, the payment goes to the supplier's open deliveries in its currency, oldest first;
    // otherwise to the allocations given. What is left over is a credit with the supplier.
    bool autoAllocate = true;
    QList<AllocationInput> allocations;
};

struct Allocation
{
    qint64 receiptId = 0;
    QString receiptNumber;
    QString invoiceNumber;
    QDate date;
    qint64 amount = 0;
    qint64 amountHome = 0;  // at the payment's rate
    qint64 receiptHome = 0; // at the delivery's rate
};

struct Payment
{
    qint64 id = 0;
    qint64 supplierId = 0;
    QString supplierName;
    QDate date;
    QString currency;
    qint64 amount = 0;
    qint64 rate = 0;
    qint64 amountHome = 0;
    PaymentMethod method = PaymentMethod::BankTransfer;
    QString reference;
    QString note;
    bool voided = false;
    QDateTime voidedAt;
    QString voidReason;
    qint64 allocated = 0;
    QList<Allocation> allocations; // net, one per delivery

    qint64 unallocated() const { return amount - allocated; }
    QString number() const;
};

struct PaymentFilter
{
    qint64 supplierId = 0;
    QDate from;
    QDate to;
    bool includeVoided = true;
};

// One line of a supplier statement (FR-F5).
struct StatementLine
{
    enum Kind { Delivery, Return, Payment };
    Kind kind = Delivery;
    QDate date;
    QString number;
    QString reference;  // invoice number, payment reference
    QString description;
    QString currency;
    qint64 debit = 0;   // adds to what is owed
    qint64 credit = 0;  // takes from it
    qint64 balance = 0; // running, in this line's currency
    bool excluded = false; // reversed or voided: shown, but left out of the balance
};

struct Statement
{
    qint64 supplierId = 0;
    QString supplierName;
    QDate from;
    QDate to;
    QMap<QString, qint64> opening; // by currency
    QMap<QString, qint64> closing;
    QList<StatementLine> lines;    // by date
};

// Payables, payments to suppliers and supplier statements (section 8).
class PaymentService
{
    Q_DECLARE_TR_FUNCTIONS(PaymentService)

public:
    PaymentService(Database &db, AuditLog &audit, Settings &settings, CurrencyService &currencies,
                   SupplierService &suppliers, const Clock &clock);

    // --- Payables (FR-F1) ---

    // Deliveries that stand, oldest due first. With openOnly, only those with something still owed.
    QList<Payable> payables(qint64 supplierId = 0, const QString &currency = QString(), bool openOnly = true) const;
    Payable payable(qint64 receiptId) const;
    // Open deliveries due on or before the date, including those overdue.
    QList<Payable> dueBy(const QDate &date) const;
    // By supplier, then currency. Only suppliers and currencies with something owed or a credit.
    QList<SupplierBalance> balances(qint64 supplierId = 0) const;
    qint64 availableCredit(qint64 supplierId, const QString &currency) const;
    // Net, by payments that stand.
    qint64 allocatedTo(qint64 receiptId) const;

    // --- Payments (FR-F2, FR-F6) ---

    // How a payment would be spread over the open deliveries, oldest due first.
    QList<AllocationInput> suggestAllocation(qint64 supplierId, const QString &currency, qint64 amount) const;
    // Records a payment and what it pays. With saveRate, the rate is also saved to the rate list (FR-C6).
    qint64 record(const PaymentInput &input, bool saveRate = false);
    void voidPayment(qint64 id, const QString &reason);
    Payment get(qint64 id) const;
    // Newest first.
    QList<Payment> list(const PaymentFilter &filter = PaymentFilter()) const;

    // Uses the supplier's credit, oldest payment first, against a delivery that still has something owed.
    // Returns the amount used. A posted delivery does this itself.
    qint64 applyCredit(qint64 receiptId, const QDate &date);
    // After a return: if the delivery's payments now pay more than it still owes, the difference goes back to
    // the newest payments as credit.
    void releaseOverpayment(qint64 receiptId, const QDate &date);

    // --- Exchange differences (FR-F3) ---

    // Gains less losses in the home currency on what payments paid in the period: the deliveries' home value
    // less the payments' home value.
    qint64 exchangeDifference(const QDate &from, const QDate &to) const;

    // --- Statements (FR-F5) ---

    Statement statement(qint64 supplierId, const QDate &from, const QDate &to) const;
    QString statementHtml(const Statement &statement) const;
    QString statementCsv(const Statement &statement) const;
    // "Delivery, invoice A-123", "Payment, cheque 1001 (voided)"
    QString describe(const StatementLine &line) const;

    static QString number(qint64 id);

private:
    QList<Allocation> allocations(qint64 paymentId) const;
    void insertAllocation(qint64 paymentId, qint64 receiptId, const QDate &date, qint64 amount);

    Database &m_db;
    AuditLog &m_audit;
    Settings &m_settings;
    CurrencyService &m_currencies;
    SupplierService &m_suppliers;
    const Clock &m_clock;
};

} // namespace rm

#endif
