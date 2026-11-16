#include "db/migrations.h"

#include "db/database.h"
#include "error.h"

#include <QCoreApplication>
#include <QList>
#include <QStringList>

namespace rm {

namespace {

// Each migration is a list of single SQL statements. Once a version has been released, its migration is never
// changed: later changes are new migrations appended to the list.
//
// Conventions (NFR-3, NFR-4, section 13):
// - Money, quantities and rates are INTEGER columns checked with typeof(), so a real number can't slip in.
// - Business dates are 'YYYY-MM-DD' text, creation times are UTC text from toIsoUtc().
// - Tables that are records of what happened are protected by triggers that refuse UPDATE and DELETE.

const char *const kMigration1[] = {
    // Settings (section 10): one row per setting. The app supplies defaults for missing rows.
    R"SQL(
    CREATE TABLE settings (
        key   TEXT PRIMARY KEY NOT NULL,
        value TEXT NOT NULL
    ) WITHOUT ROWID
    )SQL",

    // Currencies (FR-C1, FR-C2). Exactly one is the home currency, and it can't be deactivated.
    R"SQL(
    CREATE TABLE currencies (
        code       TEXT PRIMARY KEY NOT NULL CHECK (length(code) = 3 AND code GLOB '[A-Z][A-Z][A-Z]'),
        name       TEXT NOT NULL CHECK (length(trim(name)) > 0),
        symbol     TEXT NOT NULL CHECK (length(trim(symbol)) > 0),
        decimals   INTEGER NOT NULL CHECK (typeof(decimals) = 'integer' AND decimals BETWEEN 0 AND 3),
        is_home    INTEGER NOT NULL DEFAULT 0 CHECK (is_home IN (0, 1)),
        active     INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at TEXT NOT NULL
    )
    )SQL",
    R"SQL(
    CREATE UNIQUE INDEX currencies_one_home ON currencies (is_home) WHERE is_home = 1
    )SQL",
    R"SQL(
    CREATE TRIGGER currencies_home_stays_active
    BEFORE UPDATE OF active ON currencies
    WHEN NEW.is_home = 1 AND NEW.active = 0
    BEGIN
        SELECT RAISE(ABORT, 'The home currency can''t be deactivated.');
    END
    )SQL",

    // The manager account (section 3): one row, never deleted. The sign-in throttle (FR-A2) and the pending
    // password reset request (FR-A5) live here so they survive restarts.
    R"SQL(
    CREATE TABLE manager (
        id                  INTEGER PRIMARY KEY CHECK (id = 1),
        username            TEXT NOT NULL CHECK (length(username) BETWEEN 1 AND 64),
        password_hash       TEXT NOT NULL CHECK (password_hash LIKE '$argon2id$%'),
        failed_count        INTEGER NOT NULL DEFAULT 0 CHECK (typeof(failed_count) = 'integer' AND failed_count >= 0),
        last_failed_at      TEXT,
        reset_nonce         TEXT,
        reset_requested_at  TEXT,
        created_at          TEXT NOT NULL,
        password_changed_at TEXT NOT NULL
    )
    )SQL",
    R"SQL(
    CREATE TRIGGER manager_not_deleted
    BEFORE DELETE ON manager
    BEGIN
        SELECT RAISE(ABORT, 'The manager account can''t be deleted.');
    END
    )SQL",

    // The audit log (FR-A6). Append-only: rows can't be changed or deleted.
    R"SQL(
    CREATE TABLE audit_log (
        id        INTEGER PRIMARY KEY,
        at        TEXT NOT NULL,
        action    TEXT NOT NULL CHECK (length(action) > 0),
        entity    TEXT,
        entity_id INTEGER,
        details   TEXT NOT NULL DEFAULT ''
    )
    )SQL",
    R"SQL(
    CREATE INDEX audit_log_by_time ON audit_log (at)
    )SQL",
    R"SQL(
    CREATE INDEX audit_log_by_action ON audit_log (action, at)
    )SQL",
    R"SQL(
    CREATE TRIGGER audit_log_not_updated
    BEFORE UPDATE ON audit_log
    BEGIN
        SELECT RAISE(ABORT, 'The audit log can''t be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER audit_log_not_deleted
    BEFORE DELETE ON audit_log
    BEGIN
        SELECT RAISE(ABORT, 'The audit log can''t be changed.');
    END
    )SQL",
};

#define RM_DATE_CHECK(column) "CHECK (" column " GLOB '[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]')"
#define RM_NOW "strftime('%Y-%m-%dT%H:%M:%SZ', 'now')"

const char *const kMigration2[] = {
    // The editable lists (section 10). Names are unique within a list, ignoring case.
    R"SQL(
    CREATE TABLE lists (
        id         INTEGER PRIMARY KEY,
        kind       TEXT NOT NULL CHECK (kind IN ('ingredient_category', 'location', 'waste_reason', 'expense_category')),
        name       TEXT NOT NULL CHECK (length(trim(name)) BETWEEN 1 AND 60),
        active     INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at TEXT NOT NULL
    )
    )SQL",
    R"SQL(
    CREATE UNIQUE INDEX lists_unique_name ON lists (kind, name COLLATE NOCASE)
    )SQL",
    "INSERT INTO lists (kind, name, created_at) VALUES "
    "('ingredient_category', 'Meat', " RM_NOW "), "
    "('ingredient_category', 'Seafood', " RM_NOW "), "
    "('ingredient_category', 'Vegetables', " RM_NOW "), "
    "('ingredient_category', 'Fruit', " RM_NOW "), "
    "('ingredient_category', 'Dairy and eggs', " RM_NOW "), "
    "('ingredient_category', 'Dry goods', " RM_NOW "), "
    "('ingredient_category', 'Sauces and condiments', " RM_NOW "), "
    "('ingredient_category', 'Drinks', " RM_NOW "), "
    "('ingredient_category', 'Packaging', " RM_NOW "), "
    "('ingredient_category', 'Other', " RM_NOW "), "
    "('location', 'Fridge', " RM_NOW "), "
    "('location', 'Freezer', " RM_NOW "), "
    "('location', 'Dry store', " RM_NOW "), "
    "('location', 'Bar', " RM_NOW "), "
    "('waste_reason', 'Spoiled', " RM_NOW "), "
    "('waste_reason', 'Expired', " RM_NOW "), "
    "('waste_reason', 'Damaged', " RM_NOW "), "
    "('waste_reason', 'Preparation error', " RM_NOW "), "
    "('waste_reason', 'Other', " RM_NOW "), "
    "('expense_category', 'Rent', " RM_NOW "), "
    "('expense_category', 'Utilities', " RM_NOW "), "
    "('expense_category', 'Wages', " RM_NOW "), "
    "('expense_category', 'Maintenance', " RM_NOW "), "
    "('expense_category', 'Marketing', " RM_NOW "), "
    "('expense_category', 'Other', " RM_NOW ")",

    // Ingredients (FR-I1). Quantities are thousandths of the base unit: 0 = gram, 1 = millilitre, 2 = piece.
    // The preferred supplier is added with the suppliers in step 3.
    R"SQL(
    CREATE TABLE ingredients (
        id               INTEGER PRIMARY KEY,
        name             TEXT NOT NULL CHECK (length(trim(name)) BETWEEN 1 AND 100),
        category_id      INTEGER REFERENCES lists (id),
        location_id      INTEGER REFERENCES lists (id),
        base_unit        INTEGER NOT NULL CHECK (base_unit IN (0, 1, 2)),
        display_unit     TEXT NOT NULL,
        reorder_level    INTEGER NOT NULL DEFAULT 0
                         CHECK (typeof(reorder_level) = 'integer' AND reorder_level >= 0),
        reorder_quantity INTEGER NOT NULL DEFAULT 0
                         CHECK (typeof(reorder_quantity) = 'integer' AND reorder_quantity >= 0),
        notes            TEXT NOT NULL DEFAULT '',
        active           INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at       TEXT NOT NULL,
        CHECK ((base_unit = 0 AND display_unit IN ('g', 'kg'))
            OR (base_unit = 1 AND display_unit IN ('ml', 'L'))
            OR (base_unit = 2 AND display_unit = 'pcs'))
    )
    )SQL",
    R"SQL(
    CREATE UNIQUE INDEX ingredients_unique_name ON ingredients (name COLLATE NOCASE)
    )SQL",

    // On hand and stock value per ingredient (FR-I2), kept equal to the ledger by triggers. cost_qty and
    // cost_value are the weighted average cost: the last state in which stock was above zero.
    R"SQL(
    CREATE TABLE stock_levels (
        ingredient_id INTEGER PRIMARY KEY REFERENCES ingredients (id) ON DELETE CASCADE,
        on_hand       INTEGER NOT NULL DEFAULT 0 CHECK (typeof(on_hand) = 'integer'),
        value         INTEGER NOT NULL DEFAULT 0 CHECK (typeof(value) = 'integer'),
        cost_qty      INTEGER NOT NULL DEFAULT 0 CHECK (typeof(cost_qty) = 'integer' AND cost_qty >= 0),
        cost_value    INTEGER NOT NULL DEFAULT 0 CHECK (typeof(cost_value) = 'integer')
    )
    )SQL",

    // Stock counts (FR-I5). A posted count closes stock up to its date.
    R"SQL(
    CREATE TABLE stock_counts (
        id         INTEGER PRIMARY KEY,
        count_date TEXT NOT NULL )SQL" RM_DATE_CHECK("count_date") R"SQL(,
        scope      TEXT NOT NULL CHECK (scope IN ('all', 'category', 'location')),
        scope_id   INTEGER REFERENCES lists (id),
        status     TEXT NOT NULL DEFAULT 'draft' CHECK (status IN ('draft', 'posted')),
        note       TEXT NOT NULL DEFAULT '',
        created_at TEXT NOT NULL,
        posted_at  TEXT,
        CHECK ((scope = 'all') = (scope_id IS NULL)),
        CHECK ((status = 'posted') = (posted_at IS NOT NULL))
    )
    )SQL",
    R"SQL(
    CREATE INDEX stock_counts_by_status ON stock_counts (status, count_date)
    )SQL",
    R"SQL(
    CREATE TABLE stock_count_lines (
        count_id         INTEGER NOT NULL REFERENCES stock_counts (id) ON DELETE CASCADE,
        ingredient_id    INTEGER NOT NULL REFERENCES ingredients (id),
        counted          INTEGER CHECK (counted IS NULL OR (typeof(counted) = 'integer' AND counted >= 0)),
        expected         INTEGER CHECK (expected IS NULL OR typeof(expected) = 'integer'),
        difference_value INTEGER CHECK (difference_value IS NULL OR typeof(difference_value) = 'integer'),
        PRIMARY KEY (count_id, ingredient_id)
    ) WITHOUT ROWID
    )SQL",

    // The stock ledger (FR-I2): insert-only. Every row says what caused it. Later steps add columns for receipt
    // and sales lines. A reversal has the same kind as the movement it undoes and the opposite quantity and value.
    R"SQL(
    CREATE TABLE stock_movements (
        id            INTEGER PRIMARY KEY,
        ingredient_id INTEGER NOT NULL REFERENCES ingredients (id),
        business_date TEXT NOT NULL )SQL" RM_DATE_CHECK("business_date") R"SQL(,
        kind          TEXT NOT NULL CHECK (kind IN ('opening', 'receipt', 'return', 'sale', 'waste', 'staff_meal',
                                                    'kitchen_use', 'count')),
        quantity      INTEGER NOT NULL CHECK (typeof(quantity) = 'integer' AND quantity <> 0),
        value         INTEGER NOT NULL CHECK (typeof(value) = 'integer'),
        reason_id     INTEGER REFERENCES lists (id),
        note          TEXT NOT NULL DEFAULT '',
        count_id      INTEGER REFERENCES stock_counts (id),
        reverses_id   INTEGER UNIQUE REFERENCES stock_movements (id),
        created_at    TEXT NOT NULL,
        CHECK (kind = 'count' OR reverses_id IS NOT NULL
               OR (kind IN ('opening', 'receipt') AND quantity > 0)
               OR (kind IN ('return', 'sale', 'waste', 'staff_meal', 'kitchen_use') AND quantity < 0)),
        CHECK ((kind = 'count') = (count_id IS NOT NULL)),
        CHECK (kind = 'waste' OR reason_id IS NULL)
    )
    )SQL",
    R"SQL(
    CREATE INDEX stock_movements_by_ingredient ON stock_movements (ingredient_id, business_date)
    )SQL",
    R"SQL(
    CREATE INDEX stock_movements_by_date ON stock_movements (business_date)
    )SQL",

    // Exchange rates (FR-C3): "1 USD = 32.45 TWD on 2026-11-15", one per currency per day, history kept.
    R"SQL(
    CREATE TABLE exchange_rates (
        id         INTEGER PRIMARY KEY,
        currency   TEXT NOT NULL REFERENCES currencies (code),
        rate_date  TEXT NOT NULL )SQL" RM_DATE_CHECK("rate_date") R"SQL(,
        rate       INTEGER NOT NULL CHECK (typeof(rate) = 'integer' AND rate > 0),
        created_at TEXT NOT NULL,
        UNIQUE (currency, rate_date)
    )
    )SQL",

    // --- Triggers ---

    R"SQL(
    CREATE TRIGGER ingredients_stock_level AFTER INSERT ON ingredients
    BEGIN
        INSERT INTO stock_levels (ingredient_id) VALUES (NEW.id);
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER ingredients_base_unit_fixed BEFORE UPDATE OF base_unit ON ingredients
    WHEN NEW.base_unit <> OLD.base_unit AND EXISTS (SELECT 1 FROM stock_movements WHERE ingredient_id = OLD.id)
    BEGIN
        SELECT RAISE(ABORT, 'The base unit of an ingredient with stock history can''t be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER ingredients_kept_when_used BEFORE DELETE ON ingredients
    WHEN EXISTS (SELECT 1 FROM stock_movements WHERE ingredient_id = OLD.id)
      OR EXISTS (SELECT 1 FROM stock_count_lines WHERE ingredient_id = OLD.id)
    BEGIN
        SELECT RAISE(ABORT, 'An ingredient that has been used can only be deactivated.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_levels_start_empty BEFORE INSERT ON stock_levels
    WHEN NEW.on_hand <> 0 OR NEW.value <> 0
    BEGIN
        SELECT RAISE(ABORT, 'Stock levels must always equal the stock ledger.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_levels_match_ledger BEFORE UPDATE ON stock_levels
    WHEN NEW.ingredient_id <> OLD.ingredient_id
      OR NEW.on_hand <> (SELECT coalesce(sum(quantity), 0) FROM stock_movements WHERE ingredient_id = NEW.ingredient_id)
      OR NEW.value <> (SELECT coalesce(sum(value), 0) FROM stock_movements WHERE ingredient_id = NEW.ingredient_id)
    BEGIN
        SELECT RAISE(ABORT, 'Stock levels must always equal the stock ledger.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_levels_kept_when_used BEFORE DELETE ON stock_levels
    WHEN EXISTS (SELECT 1 FROM stock_movements WHERE ingredient_id = OLD.ingredient_id)
    BEGIN
        SELECT RAISE(ABORT, 'Stock levels must always equal the stock ledger.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_movements_not_updated BEFORE UPDATE ON stock_movements
    BEGIN
        SELECT RAISE(ABORT, 'The stock ledger can''t be changed. Reverse the movement instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_movements_not_deleted BEFORE DELETE ON stock_movements
    BEGIN
        SELECT RAISE(ABORT, 'The stock ledger can''t be changed. Reverse the movement instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_movements_date_open BEFORE INSERT ON stock_movements
    WHEN EXISTS (SELECT 1 FROM stock_counts
                 WHERE status = 'posted'
                   AND (count_date > NEW.business_date
                        OR (count_date = NEW.business_date AND NEW.kind <> 'count')))
    BEGIN
        SELECT RAISE(ABORT, 'Stock is closed up to this date by a posted stock count.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_movements_exact_reversal BEFORE INSERT ON stock_movements
    WHEN NEW.reverses_id IS NOT NULL AND NOT EXISTS (
        SELECT 1 FROM stock_movements o
        WHERE o.id = NEW.reverses_id AND o.reverses_id IS NULL AND o.ingredient_id = NEW.ingredient_id
          AND o.kind = NEW.kind AND o.business_date = NEW.business_date
          AND o.quantity = -NEW.quantity AND o.value = -NEW.value)
    BEGIN
        SELECT RAISE(ABORT, 'A reversal must exactly undo one movement.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_movements_update_level AFTER INSERT ON stock_movements
    BEGIN
        UPDATE stock_levels SET
            on_hand = on_hand + NEW.quantity,
            value = value + NEW.value,
            cost_qty = CASE WHEN on_hand + NEW.quantity > 0 THEN on_hand + NEW.quantity ELSE cost_qty END,
            cost_value = CASE WHEN on_hand + NEW.quantity > 0 THEN value + NEW.value ELSE cost_value END
        WHERE ingredient_id = NEW.ingredient_id;
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_counts_posted_fixed BEFORE UPDATE ON stock_counts
    WHEN OLD.status = 'posted'
    BEGIN
        SELECT RAISE(ABORT, 'A posted stock count can''t be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_counts_posted_kept BEFORE DELETE ON stock_counts
    WHEN OLD.status = 'posted'
    BEGIN
        SELECT RAISE(ABORT, 'A posted stock count can''t be deleted.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_counts_posted_in_order BEFORE UPDATE OF status ON stock_counts
    WHEN NEW.status = 'posted'
     AND EXISTS (SELECT 1 FROM stock_counts WHERE status = 'posted' AND count_date > NEW.count_date)
    BEGIN
        SELECT RAISE(ABORT, 'A stock count for a later date has already been posted.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_count_lines_insert_draft BEFORE INSERT ON stock_count_lines
    WHEN (SELECT status FROM stock_counts WHERE id = NEW.count_id) = 'posted'
    BEGIN
        SELECT RAISE(ABORT, 'A posted stock count can''t be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_count_lines_update_draft BEFORE UPDATE ON stock_count_lines
    WHEN (SELECT status FROM stock_counts WHERE id = OLD.count_id) = 'posted'
    BEGIN
        SELECT RAISE(ABORT, 'A posted stock count can''t be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER stock_count_lines_delete_draft BEFORE DELETE ON stock_count_lines
    WHEN (SELECT status FROM stock_counts WHERE id = OLD.count_id) = 'posted'
    BEGIN
        SELECT RAISE(ABORT, 'A posted stock count can''t be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER exchange_rates_not_for_home BEFORE INSERT ON exchange_rates
    WHEN (SELECT is_home FROM currencies WHERE code = NEW.currency) = 1
    BEGIN
        SELECT RAISE(ABORT, 'The home currency has no exchange rate.');
    END
    )SQL",
    // FR-C1: the home currency is chosen once, and its code and decimals are fixed once money has been
    // recorded. Later steps replace these triggers to include receipts, payments, expenses and sales.
    R"SQL(
    CREATE TRIGGER currencies_home_chosen_once BEFORE UPDATE OF is_home ON currencies
    WHEN NEW.is_home <> OLD.is_home
    BEGIN
        SELECT RAISE(ABORT, 'The home currency is chosen once, at first run.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER currencies_code_fixed BEFORE UPDATE OF code ON currencies
    WHEN NEW.code <> OLD.code
     AND (OLD.is_home = 0 OR EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM exchange_rates))
    BEGIN
        SELECT RAISE(ABORT, 'This currency code can''t be changed any more.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER currencies_home_decimals_fixed BEFORE UPDATE OF decimals ON currencies
    WHEN NEW.decimals <> OLD.decimals AND OLD.is_home = 1 AND EXISTS (SELECT 1 FROM stock_movements)
    BEGIN
        SELECT RAISE(ABORT, 'The home currency can''t be changed once money has been recorded.');
    END
    )SQL",
};

#undef RM_DATE_CHECK
#undef RM_NOW

template <size_t N>
QStringList statements(const char *const (&list)[N])
{
    QStringList result;
    for (size_t i = 0; i < N; ++i)
        result << QString::fromUtf8(list[i]).trimmed();
    return result;
}

QList<QStringList> allMigrations()
{
    QList<QStringList> migrations;
    migrations << statements(kMigration1);
    migrations << statements(kMigration2);
    return migrations;
}

} // namespace

int latestSchemaVersion()
{
    return allMigrations().size();
}

int schemaVersion(const Database &db)
{
    return scalar(db, QStringLiteral("PRAGMA user_version")).toInt();
}

void migrate(Database &db, int targetVersion)
{
    const int current = schemaVersion(db);
    const QList<QStringList> migrations = allMigrations();
    const int target = targetVersion < 0 ? migrations.size() : qMin(targetVersion, migrations.size());

    if (current == 0) {
        // A new file must be empty. Anything else belongs to some other program.
        if (scalar(db, QStringLiteral("SELECT count(*) FROM sqlite_master")).toInt() != 0)
            throw Error(QCoreApplication::translate("Database", "This file is not a Restaurant Manager database."));
    } else {
        if (scalar(db, QStringLiteral("PRAGMA application_id")).toInt() != kApplicationId)
            throw Error(QCoreApplication::translate("Database", "This file is not a Restaurant Manager database."));
        if (current > migrations.size())
            throw Error(QCoreApplication::translate(
                "Database", "This data was saved by a newer version of Restaurant Manager. Install that version "
                            "to open it."));
    }

    for (int version = current + 1; version <= target; ++version) {
        Transaction transaction(db);
        for (const QString &sql : migrations.at(version - 1))
            execSql(db, sql);
        if (version == 1)
            execSql(db, QStringLiteral("PRAGMA application_id = %1").arg(kApplicationId));
        execSql(db, QStringLiteral("PRAGMA user_version = %1").arg(version));
        transaction.commit();
    }
}

} // namespace rm
