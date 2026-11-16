#ifndef RM_EXPENSES_H
#define RM_EXPENSES_H

#include "payments.h"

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
class ListService;
class SupplierService;

struct ExpenseInput
{
    QDate date;
    qint64 categoryId = 0; // from the expense categories list
    QString description;
    QString currency;
    qint64 amount = 0;
    qint64 rate = 0; // kRateOne for the home currency
    PaymentMethod method = PaymentMethod::Cash;
    qint64 supplierId = 0; // optional
    QString reference;
    QString note;
};

struct Expense
{
    qint64 id = 0;
    QDate date;
    qint64 categoryId = 0;
    QString categoryName;
    QString description;
    QString currency;
    qint64 amount = 0;
    qint64 rate = 0;
    qint64 amountHome = 0;
    PaymentMethod method = PaymentMethod::Cash;
    qint64 supplierId = 0;
    QString supplierName;
    QString reference;
    QString note;
    bool voided = false;
    QDateTime voidedAt;
    QString voidReason;

    QString number() const;
};

struct ExpenseFilter
{
    QDate from;
    QDate to;
    qint64 categoryId = 0;
    qint64 supplierId = 0;
    bool includeVoided = true;
};

// Other expenses (FR-F4, FR-F6).
class ExpenseService
{
    Q_DECLARE_TR_FUNCTIONS(ExpenseService)

public:
    ExpenseService(Database &db, AuditLog &audit, CurrencyService &currencies, ListService &lists,
                   SupplierService &suppliers, const Clock &clock);

    // With saveRate, the rate is also saved to the rate list (FR-C6).
    qint64 record(const ExpenseInput &input, bool saveRate = false);
    void voidExpense(qint64 id, const QString &reason);
    Expense get(qint64 id) const;
    // Newest first.
    QList<Expense> list(const ExpenseFilter &filter = ExpenseFilter()) const;

    // Expenses that stand in the period, in the home currency.
    qint64 totalHome(const QDate &from, const QDate &to) const;
    // By category name.
    QMap<QString, qint64> totalsByCategory(const QDate &from, const QDate &to) const;

    static QString number(qint64 id);

private:
    Database &m_db;
    AuditLog &m_audit;
    CurrencyService &m_currencies;
    ListService &m_lists;
    SupplierService &m_suppliers;
    const Clock &m_clock;
};

} // namespace rm

#endif
