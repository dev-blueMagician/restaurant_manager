#ifndef RM_AUDIT_H
#define RM_AUDIT_H

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace rm {

class Clock;
class Database;

// The audit log's action names (FR-A6). They are stored as these fixed English codes, and the audit view
// translates them for display.
namespace audit {
const char Activated[] = "activated";
const char FirstRun[] = "first_run";
const char SignedIn[] = "signed_in";
const char SignInFailed[] = "sign_in_failed";
const char Locked[] = "locked";
const char Unlocked[] = "unlocked";
const char PasswordChanged[] = "password_changed";
const char UsernameChanged[] = "username_changed";
const char ResetRequested[] = "reset_requested";
const char PasswordReset[] = "password_reset";
const char SettingsChanged[] = "settings_changed";
const char CurrencyAdded[] = "currency_added";
const char CurrencyChanged[] = "currency_changed";
const char RateSaved[] = "rate_saved";
const char RateDeleted[] = "rate_deleted";
const char ListChanged[] = "list_changed";
const char IngredientAdded[] = "ingredient_added";
const char IngredientChanged[] = "ingredient_changed";
const char IngredientDeleted[] = "ingredient_deleted";
const char OpeningStock[] = "opening_stock";
const char StockOut[] = "stock_out";
const char MovementReversed[] = "movement_reversed";
const char CountCreated[] = "count_created";
const char CountDeleted[] = "count_deleted";
const char CountPosted[] = "count_posted";
const char SupplierAdded[] = "supplier_added";
const char SupplierChanged[] = "supplier_changed";
const char CatalogueChanged[] = "catalogue_changed";
const char OrderCreated[] = "order_created";
const char OrderChanged[] = "order_changed";
const char ReceiptPosted[] = "receipt_posted";
const char ReceiptReversed[] = "receipt_reversed";
const char ReturnPosted[] = "return_posted";
const char ReturnReversed[] = "return_reversed";
const char MenuChanged[] = "menu_changed";
const char RecipeChanged[] = "recipe_changed";
const char SalesSaved[] = "sales_saved";
const char PaymentRecorded[] = "payment_recorded";
const char PaymentVoided[] = "payment_voided";
const char CreditApplied[] = "credit_applied";
const char ExpenseRecorded[] = "expense_recorded";
const char ExpenseVoided[] = "expense_voided";
const char BackupMade[] = "backup_made";
const char RestoreStaged[] = "restore_staged";
const char Restored[] = "restored";
const char DemoDataLoaded[] = "demo_data_loaded";
const char SignedOut[] = "signed_out";
const char UserChanged[] = "user_changed";
const char RoomsChanged[] = "rooms_changed";
const char BillSaved[] = "bill_saved";
const char BillCancelled[] = "bill_cancelled";
const char CustomerChanged[] = "customer_changed";
const char CustomerPaymentRecorded[] = "customer_payment_recorded";
const char CustomerPaymentVoided[] = "customer_payment_voided";
} // namespace audit

// Writes the audit log (FR-A6). It never records passwords, licence keys or codes.
class AuditLog
{
    Q_DECLARE_TR_FUNCTIONS(AuditLog)

public:
    AuditLog(Database &db, const Clock &clock);

    struct Entry
    {
        qint64 id;
        QDateTime at;
        QString action;
        QString entity;
        qint64 entityId;
        QString details;
        QString username; // who did it; empty before version 2 and for what happens before anyone signs in
    };

    // Appends an entry. Call it inside the transaction of the change it describes, so both are saved or
    // neither is.
    void record(const char *action, const QString &details = QString(), const QString &entity = QString(),
                qint64 entityId = 0);

    // FR-U5: who is signed in, written with every entry from now on. Empty when no one is.
    void setUser(const QString &username) { m_user = username; }

    // The newest entries first.
    QList<Entry> recent(int limit) const;

    // For the audit view: entries on local dates from `from` to `to`, of one action (or all, if empty), whose
    // details contain `text` (ignoring case). Newest first, at most `limit`.
    struct Filter
    {
        QDate from;
        QDate to;
        QString action;
        QString text;
        int limit = 2000;
    };
    QList<Entry> search(const Filter &filter) const;

    // Every action code, in the order of the list above.
    static QStringList actions();
    // "Signed in", for an action code. An unknown code is shown as it is.
    static QString actionName(const QString &code);

private:
    Database &m_db;
    const Clock &m_clock;
    QString m_user;
};

} // namespace rm

#endif
