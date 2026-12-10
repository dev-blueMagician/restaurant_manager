#ifndef RM_CUSTOMERS_H
#define RM_CUSTOMERS_H

#include "payments.h"

#include <QDate>
#include <QList>
#include <QString>

namespace rm {

class AccountService;
class AuditLog;
class BillService;
class Clock;
class CurrencyService;
class Database;

// FR-K1
struct Customer
{
    qint64 id = 0;
    QString name;
    QString phone;
    QString contact; // other contact details, such as an address or an email
    QString note;
    bool active = true;

    // "Mr Chen, 0912 345 678", or the name alone.
    QString label() const;
};

// FR-K2: what a customer owes. owedA and owedB are the same debt in each currency, as on a bill; credit is money
// they paid that no bill has used yet, in the currency it was paid in.
struct CustomerBalance
{
    Customer customer;
    qint64 owedA = 0;
    qint64 owedB = 0;
    qint64 owedC = 0;
    qint64 creditA = 0;
    qint64 creditB = 0;
    qint64 creditC = 0;
    int unpaidBills = 0;
    QDate oldestUnpaid; // invalid when nothing is owed

    bool owes() const { return unpaidBills > 0; }
};

// What a customer payment paid on one bill.
struct CustomerAllocation
{
    qint64 billId = 0;
    QDate billDate;
    int billNumber = 0;
    qint64 amountA = 0;
    qint64 amountB = 0;
    qint64 amountC = 0;
};

struct CustomerPayment
{
    qint64 id = 0;
    qint64 customerId = 0;
    QString customerName;
    QDate date;
    qint64 amountA = 0;
    qint64 amountB = 0;
    qint64 amountC = 0;
    PaymentMethod method = PaymentMethod::Cash;
    QString note;
    bool voided = false;
    QString voidReason;
    QString createdBy;
    QList<CustomerAllocation> allocations;

    qint64 usedA() const;
    qint64 usedB() const;
    qint64 usedC() const;
};

struct CustomerPaymentInput
{
    qint64 customerId = 0;
    QDate date;
    qint64 amountA = 0;
    qint64 amountB = 0;
    qint64 amountC = 0;
    PaymentMethod method = PaymentMethod::Cash;
    QString note;
    QList<qint64> billIds; // the bills to pay, in this order; empty for the oldest first
};

// One line of a customer statement (FR-K4), with what the customer owes and the credit they have after it.
struct CustomerStatementLine
{
    enum Kind { Bill, Payment };
    Kind kind = Bill;
    qint64 id = 0;
    QDate date;
    QString description;
    qint64 chargedA = 0;
    qint64 chargedB = 0;
    qint64 chargedC = 0;
    qint64 paidA = 0; // with the bill, or the payment
    qint64 paidB = 0;
    qint64 paidC = 0;
    bool counts = true; // false for a cancelled bill or a voided payment
    qint64 owedA = 0;
    qint64 owedB = 0;
    qint64 owedC = 0;
    qint64 creditA = 0;
    qint64 creditB = 0;
    qint64 creditC = 0;
};

struct CustomerStatement
{
    Customer customer;
    QDate from;
    QDate to;
    CustomerStatementLine opening; // what was owed, and the credit, before `from`
    QList<CustomerStatementLine> lines;
};

// Customer accounts (section 15.5).
class CustomerService
{
public:
    CustomerService(Database &db, AuditLog &audit, CurrencyService &currencies, AccountService &account,
                    BillService &bills, const Clock &clock);

    // By name. Inactive ones are left out unless asked for.
    QList<Customer> customers(bool includeInactive = false) const;
    Customer customer(qint64 id) const; // throws Error if there is none
    qint64 add(const Customer &customer);
    void update(const Customer &customer);
    // Admins, and clerks allowed to void payments.
    void setActive(qint64 id, bool active);

    // FR-K2. Customers with nothing owed and no credit are listed too.
    QList<CustomerBalance> balances(bool includeInactive = false) const;
    CustomerBalance balance(qint64 customerId) const;

    // FR-K3: what a payment would pay, bill by bill, and what it would leave as credit.
    QList<CustomerAllocation> plan(const CustomerPaymentInput &input, qint64 *leftA, qint64 *leftB,
                                   qint64 *leftC = nullptr) const;
    qint64 takePayment(const CustomerPaymentInput &input);
    // Admins, and clerks allowed to. What it paid is owed again, unless the customer's other credit pays it.
    void voidPayment(qint64 id, const QString &reason);
    // Newest first.
    QList<CustomerPayment> payments(qint64 customerId) const;
    CustomerPayment payment(qint64 id) const;
    // Money received from customers' payments between two dates, voided ones left out (RP-6).
    QList<CustomerPayment> paymentsBetween(const QDate &from, const QDate &to) const;

    // FR-K4
    CustomerStatement statement(qint64 customerId, const QDate &from, const QDate &to) const;

private:
    Customer checked(const Customer &customer) const;
    QList<CustomerPayment> readPayments(const QString &where, qint64 id, const QDate &from, const QDate &to) const;
    QList<CustomerAllocation> planFor(const QList<qint64> &billIds, qint64 customerId, qint64 amountA, qint64 amountB,
                                      qint64 amountC, qint64 *leftA, qint64 *leftB, qint64 *leftC) const;

    Database &m_db;
    AuditLog &m_audit;
    CurrencyService &m_currencies;
    AccountService &m_account;
    BillService &m_bills;
    const Clock &m_clock;
};

} // namespace rm

#endif
