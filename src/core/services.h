#ifndef RM_SERVICES_H
#define RM_SERVICES_H

#include "account.h"
#include "audit.h"
#include "backup.h"
#include "bills.h"
#include "currencies.h"
#include "customers.h"
#include "db/database.h"
#include "expenses.h"
#include "ingredients.h"
#include "lists.h"
#include "menu.h"
#include "orders.h"
#include "payments.h"
#include "receipts.h"
#include "reports.h"
#include "rooms.h"
#include "sales.h"
#include "settings.h"
#include "stock.h"
#include "stockcount.h"
#include "suppliers.h"

#include <QString>

namespace rm {

class Clock;

// Everything the app works with, opened on one data folder (section 13, Files on disk). Constructing it opens
// restaurant.db and applies any new migrations. Throws Error.
class Services
{
public:
    Services(const QString &dataDir, const Clock &clock);

    QString dataDir() const { return m_dataDir; }
    QString databasePath() const;
    QString licenceKeyPath() const;
    QString uiStatePath() const;

    const Clock &clock() const { return m_clock; }
    Database &database() { return m_db; }
    AuditLog &audit() { return m_audit; }
    Settings &settings() { return m_settings; }
    CurrencyService &currencies() { return m_currencies; }
    AccountService &account() { return m_account; }
    ListService &lists() { return m_lists; }
    IngredientService &ingredients() { return m_ingredients; }
    StockService &stock() { return m_stock; }
    StockCountService &counts() { return m_counts; }
    SupplierService &suppliers() { return m_suppliers; }
    OrderService &orders() { return m_orders; }
    PaymentService &payments() { return m_payments; }
    ReceiptService &receipts() { return m_receipts; }
    MenuService &menu() { return m_menu; }
    SalesService &sales() { return m_sales; }
    RoomService &rooms() { return m_rooms; }
    BillService &bills() { return m_bills; }
    CustomerService &customers() { return m_customers; }
    ExpenseService &expenses() { return m_expenses; }
    ReportService &reports() { return m_reports; }
    BackupService &backup() { return m_backup; }
    // The copy made before this version upgraded the data, or an empty string if nothing was upgraded.
    QString upgradeBackup() const { return m_upgradeBackup; }

private:
    static QString prepareDatabasePath(const QString &dataDir);

    QString m_dataDir;
    const Clock &m_clock;
    Database m_db;
    AuditLog m_audit;
    Settings m_settings;
    CurrencyService m_currencies;
    AccountService m_account;
    ListService m_lists;
    IngredientService m_ingredients;
    StockService m_stock;
    StockCountService m_counts;
    SupplierService m_suppliers;
    OrderService m_orders;
    PaymentService m_payments;
    ReceiptService m_receipts;
    MenuService m_menu;
    SalesService m_sales;
    RoomService m_rooms;
    BillService m_bills;
    CustomerService m_customers;
    ExpenseService m_expenses;
    ReportService m_reports;
    BackupService m_backup;
    QString m_upgradeBackup;

    Q_DISABLE_COPY(Services)
};

} // namespace rm

#endif
