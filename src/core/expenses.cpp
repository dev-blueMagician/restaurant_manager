#include "expenses.h"

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "error.h"
#include "lists.h"
#include "money.h"
#include "suppliers.h"

namespace rm {

namespace {

const char kExpenseSql[] = "SELECT e.id, e.expense_date, e.category_id, c.name, e.description, e.currency, e.amount, "
                           "e.rate, e.amount_home, e.method, e.supplier_id, s.name, e.reference, e.note, e.status, "
                           "e.voided_at, e.void_reason FROM expenses e JOIN lists c ON c.id = e.category_id "
                           "LEFT JOIN suppliers s ON s.id = e.supplier_id ";

Expense readExpense(const Query &q)
{
    Expense e;
    e.id = q.int64(0);
    e.date = fromDateText(q.text(1));
    e.categoryId = q.int64(2);
    e.categoryName = q.text(3);
    e.description = q.text(4);
    e.currency = q.text(5);
    e.amount = q.int64(6);
    e.rate = q.int64(7);
    e.amountHome = q.int64(8);
    e.method = paymentMethodFromCode(q.text(9));
    e.supplierId = q.isNull(10) ? 0 : q.int64(10);
    e.supplierName = q.text(11);
    e.reference = q.text(12);
    e.note = q.text(13);
    e.voided = q.text(14) == QLatin1String("voided");
    e.voidedAt = fromIsoUtc(q.text(15));
    e.voidReason = q.text(16);
    return e;
}

} // namespace

QString Expense::number() const
{
    return ExpenseService::number(id);
}

QString ExpenseService::number(qint64 id)
{
    return QStringLiteral("EX-%1").arg(id, 5, 10, QLatin1Char('0'));
}

ExpenseService::ExpenseService(Database &db, AuditLog &audit, CurrencyService &currencies, ListService &lists,
                               SupplierService &suppliers, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_currencies(currencies)
    , m_lists(lists)
    , m_suppliers(suppliers)
    , m_clock(clock)
{
}

qint64 ExpenseService::record(const ExpenseInput &in, bool saveRate)
{
    if (!in.date.isValid())
        throw Error(tr("Enter the date of the expense."));
    if (in.date > localToday(m_clock))
        throw Error(tr("An expense can't be dated in the future."));
    if (in.categoryId == 0)
        throw Error(tr("Choose the category of the expense."));
    m_lists.checkUsable(in.categoryId, ListKind::ExpenseCategory);
    const QString description = in.description.trimmed();
    if (description.isEmpty())
        throw Error(tr("Describe the expense, such as \"Electricity for October\"."));
    if (description.size() > 200)
        throw Error(tr("The description can have at most 200 characters."));
    const Currency home = m_currencies.home();
    const Currency currency = m_currencies.find(in.currency);
    if (!currency.isValid())
        throw Error(tr("Choose the currency of the expense."));
    if (in.amount <= 0)
        throw Error(tr("Enter the amount."));
    const bool isHome = currency.code == home.code;
    const qint64 rate = isHome ? kRateOne : in.rate;
    if (rate <= 0)
        throw Error(tr("Enter the exchange rate: how many %1 one %2 is worth.").arg(home.code, currency.code));
    QString supplierName;
    if (in.supplierId != 0)
        supplierName = m_suppliers.get(in.supplierId).name;

    Transaction transaction(m_db);
    if (saveRate && !isHome)
        m_currencies.saveRate(currency.code, in.date, rate);
    Query insert(m_db, QStringLiteral("INSERT INTO expenses (expense_date, category_id, description, currency, amount, rate, "
                                      "amount_home, method, supplier_id, reference, note, created_at) VALUES (:date, "
                                      ":category, :description, :currency, :amount, :rate, :home, :method, :supplier, "
                                      ":reference, :note, :now)"));
    insert.bind(QStringLiteral(":date"), toDateText(in.date));
    insert.bind(QStringLiteral(":category"), in.categoryId);
    insert.bind(QStringLiteral(":description"), description);
    insert.bind(QStringLiteral(":currency"), currency.code);
    insert.bind(QStringLiteral(":amount"), in.amount);
    insert.bind(QStringLiteral(":rate"), rate);
    insert.bind(QStringLiteral(":home"), toHome(in.amount, currency, rate, home));
    insert.bind(QStringLiteral(":method"), paymentMethodCode(in.method));
    insert.bind(QStringLiteral(":supplier"), in.supplierId != 0 ? QVariant(in.supplierId) : nullInteger());
    insert.bind(QStringLiteral(":reference"), in.reference.trimmed());
    insert.bind(QStringLiteral(":note"), in.note.trimmed());
    insert.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    insert.exec();
    const qint64 id = insert.lastInsertId();
    m_audit.record(audit::ExpenseRecorded,
                   QStringLiteral("%1 on %2: %3, %4%5.")
                       .arg(number(id), toDateText(in.date), description,
                            formatMoney(in.amount, currency, MoneyLabel::Code),
                            supplierName.isEmpty() ? QString() : QStringLiteral(", ") + supplierName),
                   QStringLiteral("expense"), id);
    transaction.commit();
    return id;
}

void ExpenseService::voidExpense(qint64 id, const QString &reason)
{
    if (reason.trimmed().isEmpty())
        throw Error(tr("Give the reason for voiding the expense."));
    const Expense e = get(id);
    if (e.voided)
        throw Error(tr("%1 has already been voided.").arg(e.number()));
    Transaction transaction(m_db);
    Query update(m_db, QStringLiteral("UPDATE expenses SET status = 'voided', voided_at = :now, void_reason = :reason "
                                      "WHERE id = :id"));
    update.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    update.bind(QStringLiteral(":reason"), reason.trimmed());
    update.bind(QStringLiteral(":id"), id);
    update.exec();
    m_audit.record(audit::ExpenseVoided, QStringLiteral("%1 voided: %2").arg(e.number(), reason.trimmed()),
                   QStringLiteral("expense"), id);
    transaction.commit();
}

Expense ExpenseService::get(qint64 id) const
{
    Query q(m_db, QString::fromLatin1(kExpenseSql) + QStringLiteral("WHERE e.id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(tr("That expense no longer exists."));
    return readExpense(q);
}

QList<Expense> ExpenseService::list(const ExpenseFilter &filter) const
{
    QString sql = QString::fromLatin1(kExpenseSql) + QStringLiteral("WHERE 1 = 1 ");
    if (filter.from.isValid())
        sql += QStringLiteral("AND e.expense_date >= :from ");
    if (filter.to.isValid())
        sql += QStringLiteral("AND e.expense_date <= :to ");
    if (filter.categoryId != 0)
        sql += QStringLiteral("AND e.category_id = :category ");
    if (filter.supplierId != 0)
        sql += QStringLiteral("AND e.supplier_id = :supplier ");
    if (!filter.includeVoided)
        sql += QStringLiteral("AND e.status = 'posted' ");
    sql += QStringLiteral("ORDER BY e.expense_date DESC, e.id DESC");
    Query q(m_db, sql);
    if (filter.from.isValid())
        q.bind(QStringLiteral(":from"), toDateText(filter.from));
    if (filter.to.isValid())
        q.bind(QStringLiteral(":to"), toDateText(filter.to));
    if (filter.categoryId != 0)
        q.bind(QStringLiteral(":category"), filter.categoryId);
    if (filter.supplierId != 0)
        q.bind(QStringLiteral(":supplier"), filter.supplierId);
    q.exec();
    QList<Expense> result;
    while (q.next())
        result << readExpense(q);
    return result;
}

qint64 ExpenseService::totalHome(const QDate &from, const QDate &to) const
{
    Query q(m_db, QStringLiteral("SELECT coalesce(sum(amount_home), 0) FROM expenses WHERE status = 'posted' "
                                 "AND expense_date >= :from AND expense_date <= :to"));
    q.bind(QStringLiteral(":from"), toDateText(from));
    q.bind(QStringLiteral(":to"), toDateText(to));
    q.exec();
    return q.next() ? q.int64(0) : 0;
}

QMap<QString, qint64> ExpenseService::totalsByCategory(const QDate &from, const QDate &to) const
{
    Query q(m_db, QStringLiteral("SELECT c.name, sum(e.amount_home) FROM expenses e JOIN lists c ON c.id = e.category_id "
                                 "WHERE e.status = 'posted' AND e.expense_date >= :from AND e.expense_date <= :to "
                                 "GROUP BY c.name"));
    q.bind(QStringLiteral(":from"), toDateText(from));
    q.bind(QStringLiteral(":to"), toDateText(to));
    q.exec();
    QMap<QString, qint64> result;
    while (q.next())
        result.insert(q.text(0), q.int64(1));
    return result;
}

} // namespace rm
