#include "services.h"
#include "texts.h"

#include "db/migrations.h"
#include "error.h"

#include <QCoreApplication>
#include <QDir>

namespace rm {

Services::Services(const QString &dataDir, const Clock &clock)
    : m_dataDir(QDir::cleanPath(dataDir))
    , m_clock(clock)
    , m_db(prepareDatabasePath(dataDir))
    , m_audit(m_db, clock)
    , m_settings(m_db, m_audit)
    , m_currencies(m_db, m_audit, clock)
    , m_account(m_db, m_audit, m_settings, clock)
    , m_lists(m_db, m_audit, clock)
    , m_ingredients(m_db, m_audit, m_lists, clock)
    , m_stock(m_db, m_audit, m_currencies, m_ingredients, m_lists, clock)
    , m_counts(m_db, m_audit, m_ingredients, m_lists, m_stock, clock)
    , m_suppliers(m_db, m_audit, m_currencies, m_ingredients, clock)
    , m_orders(m_db, m_audit, m_settings, m_currencies, m_suppliers, m_stock, clock)
    , m_payments(m_db, m_audit, m_settings, m_currencies, m_suppliers, clock)
    , m_receipts(m_db, m_audit, m_settings, m_currencies, m_ingredients, m_suppliers, m_orders, m_payments, m_stock,
                 clock)
    , m_menu(m_db, m_audit, m_settings, m_currencies, m_ingredients, m_suppliers, clock)
    , m_sales(m_db, m_audit, m_currencies, m_menu, m_ingredients, m_stock, clock)
    , m_rooms(m_db, m_audit, clock)
    , m_bills(m_db, m_audit, m_currencies, m_menu, m_sales, m_stock, m_rooms, m_account, clock)
    , m_customers(m_db, m_audit, m_currencies, m_account, m_bills, clock)
    , m_expenses(m_db, m_audit, m_currencies, m_lists, m_suppliers, clock)
    , m_reports(m_db, m_audit, m_settings, m_currencies, m_ingredients, m_stock, m_counts, m_suppliers, m_orders,
                m_receipts, m_payments, m_expenses, m_sales, m_menu, m_lists, m_bills, m_customers, m_rooms, clock)
    , m_backup(m_db, m_audit, m_dataDir, clock)
{
    // Data from an older version is copied first, so the upgrade can always be undone by restoring the copy.
    const int current = schemaVersion(m_db);
    if (current > 0 && current < latestSchemaVersion())
        m_upgradeBackup = m_backup.makeUpgradeBackup(current);
    migrate(m_db);
}

QString Services::prepareDatabasePath(const QString &dataDir)
{
    if (!QDir().mkpath(dataDir))
        throw Error(T("services.data_folder_can_t_be")
                        .arg(QDir::toNativeSeparators(dataDir)));
    return QDir(dataDir).filePath(QStringLiteral("restaurant.db"));
}

QString Services::databasePath() const
{
    return m_db.path();
}

QString Services::licenceKeyPath() const
{
    return QDir(m_dataDir).filePath(QStringLiteral("licence.key"));
}

QString Services::uiStatePath() const
{
    return QDir(m_dataDir).filePath(QStringLiteral("ui.ini"));
}

} // namespace rm
