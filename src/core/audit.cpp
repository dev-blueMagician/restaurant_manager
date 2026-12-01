#include "audit.h"
#include "texts.h"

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
    Query query(m_db, QStringLiteral("INSERT INTO audit_log (at, action, entity, entity_id, details, username) "
                                     "VALUES (:at, :action, :entity, :entity_id, :details, :username)"));
    query.bind(QStringLiteral(":at"), toIsoUtc(m_clock.nowUtc()));
    query.bind(QStringLiteral(":action"), QString::fromLatin1(action));
    query.bind(QStringLiteral(":entity"), entity.isEmpty() ? nullText() : QVariant(entity));
    query.bind(QStringLiteral(":entity_id"), entity.isEmpty() ? nullInteger() : QVariant(entityId));
    query.bind(QStringLiteral(":details"), details);
    query.bind(QStringLiteral(":username"), m_user.isEmpty() ? nullText() : QVariant(m_user));
    query.exec();
}

QList<AuditLog::Entry> AuditLog::recent(int limit) const
{
    Query query(m_db, QStringLiteral("SELECT id, at, action, entity, entity_id, details, coalesce(username, '') FROM audit_log "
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
        entry.username = query.text(6);
        entries << entry;
    }
    return entries;
}

QList<AuditLog::Entry> AuditLog::search(const Filter &filter) const
{
    QString sql = QStringLiteral("SELECT id, at, action, entity, entity_id, details, coalesce(username, '') FROM audit_log WHERE 1 = 1 ");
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
        entry.username = query.text(6);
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
    { audit::Activated, "audit.activated" },
    { audit::FirstRun, "audit.first_run" },
    { audit::SignedIn, "audit.signed_in" },
    { audit::SignInFailed, "audit.sign_in_failed" },
    { audit::Locked, "audit.locked" },
    { audit::Unlocked, "audit.unlocked" },
    { audit::PasswordChanged, "audit.password_changed" },
    { audit::UsernameChanged, "audit.username_changed" },
    { audit::ResetRequested, "audit.password_reset_requested" },
    { audit::PasswordReset, "audit.password_reset" },
    { audit::SettingsChanged, "audit.settings_changed" },
    { audit::CurrencyAdded, "audit.currency_added" },
    { audit::CurrencyChanged, "audit.currency_changed" },
    { audit::RateSaved, "audit.exchange_rate_saved" },
    { audit::RateDeleted, "audit.exchange_rate_deleted" },
    { audit::ListChanged, "audit.list_changed" },
    { audit::IngredientAdded, "audit.ingredient_added" },
    { audit::IngredientChanged, "audit.ingredient_changed" },
    { audit::IngredientDeleted, "audit.ingredient_deleted" },
    { audit::OpeningStock, "audit.opening_stock" },
    { audit::StockOut, "audit.stock_taken_out" },
    { audit::MovementReversed, "audit.stock_entry_reversed" },
    { audit::CountCreated, "audit.stock_count_started" },
    { audit::CountDeleted, "audit.stock_count_deleted" },
    { audit::CountPosted, "audit.stock_count_posted" },
    { audit::SupplierAdded, "audit.supplier_added" },
    { audit::SupplierChanged, "audit.supplier_changed" },
    { audit::CatalogueChanged, "audit.catalogue_changed" },
    { audit::OrderCreated, "audit.purchase_order_created" },
    { audit::OrderChanged, "audit.purchase_order_changed" },
    { audit::ReceiptPosted, "audit.delivery_posted" },
    { audit::ReceiptReversed, "audit.delivery_reversed" },
    { audit::ReturnPosted, "audit.return_posted" },
    { audit::ReturnReversed, "audit.return_reversed" },
    { audit::MenuChanged, "audit.menu_changed" },
    { audit::RecipeChanged, "audit.recipe_or_price_changed" },
    { audit::SalesSaved, "audit.sales_saved" },
    { audit::PaymentRecorded, "audit.payment_recorded" },
    { audit::PaymentVoided, "audit.payment_voided" },
    { audit::CreditApplied, "audit.supplier_credit_used" },
    { audit::ExpenseRecorded, "audit.expense_recorded" },
    { audit::ExpenseVoided, "audit.expense_voided" },
    { audit::BackupMade, "audit.backup_made" },
    { audit::RestoreStaged, "audit.restore_requested" },
    { audit::Restored, "audit.restored_from_backup" },
    { audit::DemoDataLoaded, "audit.demo_data_loaded" },
    { audit::SignedOut, "audit.signed_out" },
    { audit::UserChanged, "audit.user_changed" },
    { audit::RoomsChanged, "audit.rooms_changed" },
    { audit::BillSaved, "audit.bill_saved" },
    { audit::BillCancelled, "audit.bill_cancelled" },
    { audit::CustomerChanged, "audit.customer_changed" },
    { audit::CustomerPaymentRecorded, "audit.customer_payment_recorded" },
    { audit::CustomerPaymentVoided, "audit.customer_payment_voided" },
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
            return T(a.name);
    }
    return code;
}

} // namespace rm
