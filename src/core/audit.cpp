#include "audit.h"

#include "clock.h"
#include "db/database.h"

namespace rm {

AuditLog::AuditLog(Database &db, const Clock &clock)
    : m_db(db)
    , m_clock(clock)
{
}

void AuditLog::record(const char *action, const QString &details, const QString &entity, qint64 entityId)
{
    Query query(m_db, QStringLiteral("INSERT INTO audit_log (at, action, entity, entity_id, details) "
                                     "VALUES (:at, :action, :entity, :entity_id, :details)"));
    query.bind(QStringLiteral(":at"), toIsoUtc(m_clock.nowUtc()));
    query.bind(QStringLiteral(":action"), QString::fromLatin1(action));
    query.bind(QStringLiteral(":entity"), entity.isEmpty() ? nullText() : QVariant(entity));
    query.bind(QStringLiteral(":entity_id"), entity.isEmpty() ? nullInteger() : QVariant(entityId));
    query.bind(QStringLiteral(":details"), details);
    query.exec();
}

QList<AuditLog::Entry> AuditLog::recent(int limit) const
{
    Query query(m_db, QStringLiteral("SELECT id, at, action, entity, entity_id, details FROM audit_log "
                                     "ORDER BY id DESC LIMIT :limit"));
    query.bind(QStringLiteral(":limit"), limit);
    query.exec();
    QList<Entry> entries;
    while (query.next()) {
        Entry entry;
        entry.id = query.int64(0);
        entry.at = fromIsoUtc(query.text(1));
        entry.action = query.text(2);
        entry.entity = query.text(3);
        entry.entityId = query.int64(4);
        entry.details = query.text(5);
        entries << entry;
    }
    return entries;
}

QList<AuditLog::Entry> AuditLog::search(const Filter &filter) const
{
    QString sql = QStringLiteral("SELECT id, at, action, entity, entity_id, details FROM audit_log WHERE 1 = 1 ");
    // Dates are local; times are stored as UTC.
    if (filter.from.isValid())
        sql += QStringLiteral("AND at >= :from ");
    if (filter.to.isValid())
        sql += QStringLiteral("AND at < :to ");
    if (!filter.action.isEmpty())
        sql += QStringLiteral("AND action = :action ");
    if (!filter.text.trimmed().isEmpty())
        sql += QStringLiteral("AND instr(lower(details), lower(:text)) > 0 ");
    sql += QStringLiteral("ORDER BY id DESC LIMIT :limit");
    Query query(m_db, sql);
    if (filter.from.isValid())
        query.bind(QStringLiteral(":from"), toIsoUtc(QDateTime(filter.from, QTime(0, 0), Qt::LocalTime).toUTC()));
    if (filter.to.isValid())
        query.bind(QStringLiteral(":to"),
                   toIsoUtc(QDateTime(filter.to.addDays(1), QTime(0, 0), Qt::LocalTime).toUTC()));
    if (!filter.action.isEmpty())
        query.bind(QStringLiteral(":action"), filter.action);
    if (!filter.text.trimmed().isEmpty())
        query.bind(QStringLiteral(":text"), filter.text.trimmed());
    query.bind(QStringLiteral(":limit"), filter.limit);
    query.exec();
    QList<Entry> entries;
    while (query.next()) {
        Entry entry;
        entry.id = query.int64(0);
        entry.at = fromIsoUtc(query.text(1));
        entry.action = query.text(2);
        entry.entity = query.text(3);
        entry.entityId = query.int64(4);
        entry.details = query.text(5);
        entries << entry;
    }
    return entries;
}

namespace {

struct ActionName
{
    const char *code;
    const char *name;
};

const ActionName kActionNames[] = {
    { audit::Activated, QT_TRANSLATE_NOOP("AuditLog", "Activated") },
    { audit::FirstRun, QT_TRANSLATE_NOOP("AuditLog", "First run") },
    { audit::SignedIn, QT_TRANSLATE_NOOP("AuditLog", "Signed in") },
    { audit::SignInFailed, QT_TRANSLATE_NOOP("AuditLog", "Sign-in failed") },
    { audit::Locked, QT_TRANSLATE_NOOP("AuditLog", "Locked") },
    { audit::Unlocked, QT_TRANSLATE_NOOP("AuditLog", "Unlocked") },
    { audit::PasswordChanged, QT_TRANSLATE_NOOP("AuditLog", "Password changed") },
    { audit::UsernameChanged, QT_TRANSLATE_NOOP("AuditLog", "Username changed") },
    { audit::ResetRequested, QT_TRANSLATE_NOOP("AuditLog", "Password reset requested") },
    { audit::PasswordReset, QT_TRANSLATE_NOOP("AuditLog", "Password reset") },
    { audit::SettingsChanged, QT_TRANSLATE_NOOP("AuditLog", "Settings changed") },
    { audit::CurrencyAdded, QT_TRANSLATE_NOOP("AuditLog", "Currency added") },
    { audit::CurrencyChanged, QT_TRANSLATE_NOOP("AuditLog", "Currency changed") },
    { audit::RateSaved, QT_TRANSLATE_NOOP("AuditLog", "Exchange rate saved") },
    { audit::RateDeleted, QT_TRANSLATE_NOOP("AuditLog", "Exchange rate deleted") },
    { audit::ListChanged, QT_TRANSLATE_NOOP("AuditLog", "List changed") },
    { audit::IngredientAdded, QT_TRANSLATE_NOOP("AuditLog", "Ingredient added") },
    { audit::IngredientChanged, QT_TRANSLATE_NOOP("AuditLog", "Ingredient changed") },
    { audit::IngredientDeleted, QT_TRANSLATE_NOOP("AuditLog", "Ingredient deleted") },
    { audit::OpeningStock, QT_TRANSLATE_NOOP("AuditLog", "Opening stock") },
    { audit::StockOut, QT_TRANSLATE_NOOP("AuditLog", "Stock taken out") },
    { audit::MovementReversed, QT_TRANSLATE_NOOP("AuditLog", "Stock entry reversed") },
    { audit::CountCreated, QT_TRANSLATE_NOOP("AuditLog", "Stock count started") },
    { audit::CountDeleted, QT_TRANSLATE_NOOP("AuditLog", "Stock count deleted") },
    { audit::CountPosted, QT_TRANSLATE_NOOP("AuditLog", "Stock count posted") },
    { audit::SupplierAdded, QT_TRANSLATE_NOOP("AuditLog", "Supplier added") },
    { audit::SupplierChanged, QT_TRANSLATE_NOOP("AuditLog", "Supplier changed") },
    { audit::CatalogueChanged, QT_TRANSLATE_NOOP("AuditLog", "Catalogue changed") },
    { audit::OrderCreated, QT_TRANSLATE_NOOP("AuditLog", "Purchase order created") },
    { audit::OrderChanged, QT_TRANSLATE_NOOP("AuditLog", "Purchase order changed") },
    { audit::ReceiptPosted, QT_TRANSLATE_NOOP("AuditLog", "Delivery posted") },
    { audit::ReceiptReversed, QT_TRANSLATE_NOOP("AuditLog", "Delivery reversed") },
    { audit::ReturnPosted, QT_TRANSLATE_NOOP("AuditLog", "Return posted") },
    { audit::ReturnReversed, QT_TRANSLATE_NOOP("AuditLog", "Return reversed") },
    { audit::MenuChanged, QT_TRANSLATE_NOOP("AuditLog", "Menu changed") },
    { audit::RecipeChanged, QT_TRANSLATE_NOOP("AuditLog", "Recipe or price changed") },
    { audit::SalesSaved, QT_TRANSLATE_NOOP("AuditLog", "Sales saved") },
    { audit::PaymentRecorded, QT_TRANSLATE_NOOP("AuditLog", "Payment recorded") },
    { audit::PaymentVoided, QT_TRANSLATE_NOOP("AuditLog", "Payment voided") },
    { audit::CreditApplied, QT_TRANSLATE_NOOP("AuditLog", "Supplier credit used") },
    { audit::ExpenseRecorded, QT_TRANSLATE_NOOP("AuditLog", "Expense recorded") },
    { audit::ExpenseVoided, QT_TRANSLATE_NOOP("AuditLog", "Expense voided") },
    { audit::BackupMade, QT_TRANSLATE_NOOP("AuditLog", "Backup made") },
    { audit::RestoreStaged, QT_TRANSLATE_NOOP("AuditLog", "Restore requested") },
    { audit::Restored, QT_TRANSLATE_NOOP("AuditLog", "Restored from a backup") },
    { audit::DemoDataLoaded, QT_TRANSLATE_NOOP("AuditLog", "Demo data loaded") },
};

} // namespace

QStringList AuditLog::actions()
{
    QStringList codes;
    for (const ActionName &a : kActionNames)
        codes << QString::fromLatin1(a.code);
    return codes;
}

QString AuditLog::actionName(const QString &code)
{
    for (const ActionName &a : kActionNames) {
        if (code == QLatin1String(a.code))
            return tr(a.name);
    }
    return code;
}

} // namespace rm
