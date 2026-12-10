#include "db/migrations.h"

#include "db/database.h"
#include "error.h"
#include "texts.h"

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

const char *const kMigration3[] = {
    // Suppliers (FR-P1).
    R"SQL(
    CREATE TABLE suppliers (
        id            INTEGER PRIMARY KEY,
        name          TEXT NOT NULL CHECK (length(trim(name)) BETWEEN 1 AND 100),
        contact       TEXT NOT NULL DEFAULT '',
        phone         TEXT NOT NULL DEFAULT '',
        email         TEXT NOT NULL DEFAULT '',
        address       TEXT NOT NULL DEFAULT '',
        tax_number    TEXT NOT NULL DEFAULT '',
        currency      TEXT NOT NULL REFERENCES currencies (code),
        payment_terms INTEGER NOT NULL DEFAULT 30
                      CHECK (typeof(payment_terms) = 'integer' AND payment_terms BETWEEN 0 AND 365),
        rating        INTEGER CHECK (rating IS NULL OR (typeof(rating) = 'integer' AND rating BETWEEN 1 AND 5)),
        notes         TEXT NOT NULL DEFAULT '',
        active        INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at    TEXT NOT NULL
    )
    )SQL",
    R"SQL(
    CREATE UNIQUE INDEX suppliers_unique_name ON suppliers (name COLLATE NOCASE)
    )SQL",
    // The ingredient's preferred supplier (FR-I1).
    R"SQL(
    ALTER TABLE ingredients ADD COLUMN supplier_id INTEGER REFERENCES suppliers (id)
    )SQL",

    // The supplier catalogue (FR-P2). pack_size is in thousandths of the ingredient's base unit. The last price is
    // per pack, in last_currency, with its home-currency value at the time.
    R"SQL(
    CREATE TABLE supplier_items (
        id              INTEGER PRIMARY KEY,
        supplier_id     INTEGER NOT NULL REFERENCES suppliers (id),
        ingredient_id   INTEGER NOT NULL REFERENCES ingredients (id),
        code            TEXT NOT NULL DEFAULT '',
        name            TEXT NOT NULL DEFAULT '',
        pack            TEXT NOT NULL DEFAULT '',
        pack_size       INTEGER NOT NULL CHECK (typeof(pack_size) = 'integer' AND pack_size > 0),
        last_price      INTEGER CHECK (last_price IS NULL OR (typeof(last_price) = 'integer' AND last_price >= 0)),
        last_currency   TEXT REFERENCES currencies (code),
        last_price_home INTEGER CHECK (last_price_home IS NULL OR typeof(last_price_home) = 'integer'),
        last_price_date TEXT,
        active          INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at      TEXT NOT NULL,
        CHECK ((last_price IS NULL) = (last_currency IS NULL)),
        CHECK ((last_price IS NULL) = (last_price_home IS NULL))
    )
    )SQL",
    R"SQL(
    CREATE INDEX supplier_items_by_supplier ON supplier_items (supplier_id)
    )SQL",
    R"SQL(
    CREATE INDEX supplier_items_by_ingredient ON supplier_items (ingredient_id)
    )SQL",

    // Purchase orders (FR-P3). Packs are in thousandths, so half a case can be ordered.
    R"SQL(
    CREATE TABLE purchase_orders (
        id            INTEGER PRIMARY KEY,
        supplier_id   INTEGER NOT NULL REFERENCES suppliers (id),
        order_date    TEXT NOT NULL )SQL" RM_DATE_CHECK("order_date") R"SQL(,
        expected_date TEXT CHECK (expected_date IS NULL OR expected_date GLOB '[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]'),
        currency      TEXT NOT NULL REFERENCES currencies (code),
        status        TEXT NOT NULL DEFAULT 'draft'
                      CHECK (status IN ('draft', 'sent', 'partly_received', 'received', 'cancelled')),
        note          TEXT NOT NULL DEFAULT '',
        created_at    TEXT NOT NULL
    )
    )SQL",
    R"SQL(
    CREATE TABLE purchase_order_lines (
        id       INTEGER PRIMARY KEY,
        order_id INTEGER NOT NULL REFERENCES purchase_orders (id) ON DELETE CASCADE,
        item_id  INTEGER NOT NULL REFERENCES supplier_items (id),
        packs    INTEGER NOT NULL CHECK (typeof(packs) = 'integer' AND packs > 0),
        price    INTEGER NOT NULL CHECK (typeof(price) = 'integer' AND price >= 0),
        received INTEGER NOT NULL DEFAULT 0 CHECK (typeof(received) = 'integer' AND received >= 0),
        UNIQUE (order_id, item_id)
    )
    )SQL",

    // Deliveries (FR-P4). Amounts are in the receipt's currency; total is what is owed (FR-F1).
    R"SQL(
    CREATE TABLE receipts (
        id              INTEGER PRIMARY KEY,
        supplier_id     INTEGER NOT NULL REFERENCES suppliers (id),
        order_id        INTEGER REFERENCES purchase_orders (id),
        receipt_date    TEXT NOT NULL )SQL" RM_DATE_CHECK("receipt_date") R"SQL(,
        invoice_number  TEXT NOT NULL DEFAULT '',
        invoice_date    TEXT NOT NULL )SQL" RM_DATE_CHECK("invoice_date") R"SQL(,
        due_date        TEXT NOT NULL )SQL" RM_DATE_CHECK("due_date") R"SQL(,
        currency        TEXT NOT NULL REFERENCES currencies (code),
        rate            INTEGER NOT NULL CHECK (typeof(rate) = 'integer' AND rate > 0),
        subtotal        INTEGER NOT NULL CHECK (typeof(subtotal) = 'integer' AND subtotal >= 0),
        discount        INTEGER NOT NULL DEFAULT 0 CHECK (typeof(discount) = 'integer' AND discount >= 0),
        charges         INTEGER NOT NULL DEFAULT 0 CHECK (typeof(charges) = 'integer' AND charges >= 0),
        total           INTEGER NOT NULL CHECK (typeof(total) = 'integer' AND total >= 0),
        total_home      INTEGER NOT NULL CHECK (typeof(total_home) = 'integer'),
        note            TEXT NOT NULL DEFAULT '',
        status          TEXT NOT NULL DEFAULT 'posted' CHECK (status IN ('posted', 'reversed')),
        created_at      TEXT NOT NULL,
        reversed_at     TEXT,
        reversal_reason TEXT,
        CHECK (total = subtotal - discount + charges),
        CHECK ((status = 'reversed') = (reversed_at IS NOT NULL))
    )
    )SQL",
    R"SQL(
    CREATE INDEX receipts_by_supplier ON receipts (supplier_id, receipt_date)
    )SQL",
    R"SQL(
    CREATE INDEX receipts_by_date ON receipts (receipt_date)
    )SQL",
    R"SQL(
    CREATE TABLE receipt_lines (
        id             INTEGER PRIMARY KEY,
        receipt_id     INTEGER NOT NULL REFERENCES receipts (id),
        item_id        INTEGER NOT NULL REFERENCES supplier_items (id),
        order_line_id  INTEGER REFERENCES purchase_order_lines (id),
        ingredient_id  INTEGER NOT NULL REFERENCES ingredients (id),
        packs          INTEGER NOT NULL CHECK (typeof(packs) = 'integer' AND packs > 0),
        pack_size      INTEGER NOT NULL CHECK (typeof(pack_size) = 'integer' AND pack_size > 0),
        quantity       INTEGER NOT NULL CHECK (typeof(quantity) = 'integer' AND quantity > 0),
        price          INTEGER NOT NULL CHECK (typeof(price) = 'integer' AND price >= 0),
        amount         INTEGER NOT NULL CHECK (typeof(amount) = 'integer'),
        discount_share INTEGER NOT NULL CHECK (typeof(discount_share) = 'integer'),
        charge_share   INTEGER NOT NULL CHECK (typeof(charge_share) = 'integer'),
        net_amount     INTEGER NOT NULL CHECK (typeof(net_amount) = 'integer'),
        cost_home      INTEGER NOT NULL CHECK (typeof(cost_home) = 'integer'),
        price_change   INTEGER CHECK (price_change IS NULL OR typeof(price_change) = 'integer'),
        CHECK (net_amount = amount - discount_share + charge_share)
    )
    )SQL",
    R"SQL(
    CREATE INDEX receipt_lines_by_receipt ON receipt_lines (receipt_id)
    )SQL",
    R"SQL(
    CREATE INDEX receipt_lines_by_item ON receipt_lines (item_id)
    )SQL",
    R"SQL(
    CREATE INDEX receipt_lines_by_ingredient ON receipt_lines (ingredient_id)
    )SQL",

    // Returns to supplier (FR-P6). The credit is in the receipt's currency and reduces what is owed.
    R"SQL(
    CREATE TABLE supplier_returns (
        id              INTEGER PRIMARY KEY,
        receipt_line_id INTEGER NOT NULL REFERENCES receipt_lines (id),
        return_date     TEXT NOT NULL )SQL" RM_DATE_CHECK("return_date") R"SQL(,
        quantity        INTEGER NOT NULL CHECK (typeof(quantity) = 'integer' AND quantity > 0),
        credit          INTEGER NOT NULL CHECK (typeof(credit) = 'integer' AND credit >= 0),
        credit_home     INTEGER NOT NULL CHECK (typeof(credit_home) = 'integer'),
        reason          TEXT NOT NULL DEFAULT '',
        status          TEXT NOT NULL DEFAULT 'posted' CHECK (status IN ('posted', 'reversed')),
        created_at      TEXT NOT NULL,
        reversed_at     TEXT,
        CHECK ((status = 'reversed') = (reversed_at IS NOT NULL))
    )
    )SQL",
    R"SQL(
    CREATE INDEX supplier_returns_by_line ON supplier_returns (receipt_line_id)
    )SQL",

    // What caused a delivery or return movement in the stock ledger.
    R"SQL(
    ALTER TABLE stock_movements ADD COLUMN receipt_line_id INTEGER REFERENCES receipt_lines (id)
    )SQL",
    R"SQL(
    ALTER TABLE stock_movements ADD COLUMN return_id INTEGER REFERENCES supplier_returns (id)
    )SQL",

    // --- Triggers ---

    R"SQL(
    CREATE TRIGGER stock_movements_source BEFORE INSERT ON stock_movements
    WHEN (NEW.kind = 'receipt') <> (NEW.receipt_line_id IS NOT NULL)
      OR (NEW.kind = 'return') <> (NEW.return_id IS NOT NULL)
    BEGIN
        SELECT RAISE(ABORT, 'A delivery or return movement must name its delivery line or return.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER purchase_orders_final BEFORE UPDATE ON purchase_orders
    WHEN OLD.status = 'cancelled'
    BEGIN
        SELECT RAISE(ABORT, 'A cancelled purchase order can''t be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER purchase_orders_details_fixed BEFORE UPDATE OF supplier_id, currency ON purchase_orders
    WHEN OLD.status <> 'draft' AND (NEW.supplier_id <> OLD.supplier_id OR NEW.currency <> OLD.currency)
    BEGIN
        SELECT RAISE(ABORT, 'Only a draft purchase order can be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER purchase_orders_kept BEFORE DELETE ON purchase_orders
    WHEN OLD.status <> 'draft'
    BEGIN
        SELECT RAISE(ABORT, 'Only a draft purchase order can be deleted.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER purchase_order_lines_insert_draft BEFORE INSERT ON purchase_order_lines
    WHEN (SELECT status FROM purchase_orders WHERE id = NEW.order_id) <> 'draft'
    BEGIN
        SELECT RAISE(ABORT, 'Only a draft purchase order can be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER purchase_order_lines_fixed BEFORE UPDATE OF item_id, packs, price ON purchase_order_lines
    WHEN (SELECT status FROM purchase_orders WHERE id = OLD.order_id) <> 'draft'
    BEGIN
        SELECT RAISE(ABORT, 'Only a draft purchase order can be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER purchase_order_lines_delete_draft BEFORE DELETE ON purchase_order_lines
    WHEN (SELECT status FROM purchase_orders WHERE id = OLD.order_id) NOT IN ('draft')
    BEGIN
        SELECT RAISE(ABORT, 'Only a draft purchase order can be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER receipts_fixed BEFORE UPDATE ON receipts
    WHEN OLD.status = 'reversed' OR NEW.status <> 'reversed'
      OR NEW.supplier_id <> OLD.supplier_id OR coalesce(NEW.order_id, 0) <> coalesce(OLD.order_id, 0)
      OR NEW.receipt_date <> OLD.receipt_date OR NEW.invoice_number <> OLD.invoice_number
      OR NEW.invoice_date <> OLD.invoice_date OR NEW.due_date <> OLD.due_date OR NEW.currency <> OLD.currency
      OR NEW.rate <> OLD.rate OR NEW.subtotal <> OLD.subtotal OR NEW.discount <> OLD.discount
      OR NEW.charges <> OLD.charges OR NEW.total <> OLD.total OR NEW.total_home <> OLD.total_home
    BEGIN
        SELECT RAISE(ABORT, 'A posted delivery can''t be changed. Reverse it and enter it again.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER receipts_kept BEFORE DELETE ON receipts
    BEGIN
        SELECT RAISE(ABORT, 'A posted delivery can''t be deleted. Reverse it instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER receipt_lines_fixed BEFORE UPDATE ON receipt_lines
    BEGIN
        SELECT RAISE(ABORT, 'A posted delivery can''t be changed. Reverse it and enter it again.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER receipt_lines_kept BEFORE DELETE ON receipt_lines
    BEGIN
        SELECT RAISE(ABORT, 'A posted delivery can''t be deleted. Reverse it instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER supplier_returns_fixed BEFORE UPDATE ON supplier_returns
    WHEN OLD.status = 'reversed' OR NEW.status <> 'reversed' OR NEW.receipt_line_id <> OLD.receipt_line_id
      OR NEW.return_date <> OLD.return_date OR NEW.quantity <> OLD.quantity OR NEW.credit <> OLD.credit
      OR NEW.credit_home <> OLD.credit_home
    BEGIN
        SELECT RAISE(ABORT, 'A posted return can''t be changed. Reverse it and enter it again.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER supplier_returns_kept BEFORE DELETE ON supplier_returns
    BEGIN
        SELECT RAISE(ABORT, 'A posted return can''t be deleted. Reverse it instead.');
    END
    )SQL",

    // FR-C1 and FR-C2, now that money is recorded in other currencies too.
    "DROP TRIGGER currencies_code_fixed",
    "DROP TRIGGER currencies_home_decimals_fixed",
    R"SQL(
    CREATE TRIGGER currencies_code_fixed BEFORE UPDATE OF code ON currencies
    WHEN NEW.code <> OLD.code
     AND (OLD.is_home = 0 OR EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM exchange_rates)
          OR EXISTS (SELECT 1 FROM suppliers) OR EXISTS (SELECT 1 FROM receipts))
    BEGIN
        SELECT RAISE(ABORT, 'This currency code can''t be changed any more.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER currencies_decimals_fixed BEFORE UPDATE OF decimals ON currencies
    WHEN NEW.decimals <> OLD.decimals
     AND ((OLD.is_home = 1 AND (EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM receipts)))
          OR EXISTS (SELECT 1 FROM receipts WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM purchase_orders WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM supplier_items WHERE last_currency = OLD.code))
    BEGIN
        SELECT RAISE(ABORT, 'The decimal places of a currency can''t be changed once money has been recorded in it.');
    END
    )SQL",
};

const char *const kMigration4[] = {
    // The menu (FR-R1). Prices are in home minor units.
    R"SQL(
    CREATE TABLE menu_categories (
        id         INTEGER PRIMARY KEY,
        name       TEXT NOT NULL CHECK (length(trim(name)) BETWEEN 1 AND 60),
        sort_order INTEGER NOT NULL DEFAULT 0 CHECK (typeof(sort_order) = 'integer'),
        active     INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at TEXT NOT NULL
    )
    )SQL",
    R"SQL(
    CREATE UNIQUE INDEX menu_categories_unique_name ON menu_categories (name COLLATE NOCASE)
    )SQL",
    R"SQL(
    CREATE TABLE dishes (
        id          INTEGER PRIMARY KEY,
        name        TEXT NOT NULL CHECK (length(trim(name)) BETWEEN 1 AND 100),
        category_id INTEGER REFERENCES menu_categories (id),
        price       INTEGER NOT NULL CHECK (typeof(price) = 'integer' AND price >= 0),
        notes       TEXT NOT NULL DEFAULT '',
        active      INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at  TEXT NOT NULL
    )
    )SQL",
    R"SQL(
    CREATE UNIQUE INDEX dishes_unique_name ON dishes (name COLLATE NOCASE)
    )SQL",
    // Prep recipes (FR-R3): a batch makes yield_quantity thousandths of the base unit.
    R"SQL(
    CREATE TABLE prep_recipes (
        id             INTEGER PRIMARY KEY,
        name           TEXT NOT NULL CHECK (length(trim(name)) BETWEEN 1 AND 100),
        base_unit      INTEGER NOT NULL CHECK (base_unit IN (0, 1, 2)),
        display_unit   TEXT NOT NULL,
        yield_quantity INTEGER NOT NULL CHECK (typeof(yield_quantity) = 'integer' AND yield_quantity > 0),
        notes          TEXT NOT NULL DEFAULT '',
        active         INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at     TEXT NOT NULL,
        CHECK ((base_unit = 0 AND display_unit IN ('g', 'kg'))
            OR (base_unit = 1 AND display_unit IN ('ml', 'L'))
            OR (base_unit = 2 AND display_unit = 'pcs'))
    )
    )SQL",
    R"SQL(
    CREATE UNIQUE INDEX prep_recipes_unique_name ON prep_recipes (name COLLATE NOCASE)
    )SQL",
    // Recipe lines (FR-R2, FR-R3): owned by a dish or a prep recipe, using an ingredient or a prep recipe.
    // quantity is in thousandths of the component's base unit; yield in basis points (10000 = 100%).
    R"SQL(
    CREATE TABLE recipe_lines (
        id            INTEGER PRIMARY KEY,
        dish_id       INTEGER REFERENCES dishes (id) ON DELETE CASCADE,
        prep_id       INTEGER REFERENCES prep_recipes (id) ON DELETE CASCADE,
        ingredient_id INTEGER REFERENCES ingredients (id),
        uses_prep_id  INTEGER REFERENCES prep_recipes (id),
        quantity      INTEGER NOT NULL CHECK (typeof(quantity) = 'integer' AND quantity > 0),
        yield         INTEGER NOT NULL DEFAULT 10000 CHECK (typeof(yield) = 'integer' AND yield BETWEEN 1 AND 10000),
        sort_order    INTEGER NOT NULL DEFAULT 0,
        CHECK ((dish_id IS NULL) <> (prep_id IS NULL)),
        CHECK ((ingredient_id IS NULL) <> (uses_prep_id IS NULL)),
        CHECK (prep_id IS NULL OR uses_prep_id IS NULL OR prep_id <> uses_prep_id)
    )
    )SQL",
    R"SQL(
    CREATE INDEX recipe_lines_by_dish ON recipe_lines (dish_id)
    )SQL",
    R"SQL(
    CREATE INDEX recipe_lines_by_prep ON recipe_lines (prep_id)
    )SQL",
    R"SQL(
    CREATE INDEX recipe_lines_by_ingredient ON recipe_lines (ingredient_id)
    )SQL",

    // Daily sales (FR-S1). Lines keep the dish's name, price charged and cost at the time (section 13, Snapshots).
    R"SQL(
    CREATE TABLE sales_days (
        business_date TEXT PRIMARY KEY NOT NULL )SQL" RM_DATE_CHECK("business_date") R"SQL(,
        other_revenue INTEGER NOT NULL DEFAULT 0 CHECK (typeof(other_revenue) = 'integer' AND other_revenue >= 0),
        other_note    TEXT NOT NULL DEFAULT '',
        created_at    TEXT NOT NULL,
        updated_at    TEXT NOT NULL
    ) WITHOUT ROWID
    )SQL",
    R"SQL(
    CREATE TABLE sales_lines (
        id            INTEGER PRIMARY KEY,
        business_date TEXT NOT NULL REFERENCES sales_days (business_date),
        dish_id       INTEGER NOT NULL REFERENCES dishes (id),
        dish_name     TEXT NOT NULL,
        category_name TEXT NOT NULL DEFAULT '',
        quantity      INTEGER NOT NULL CHECK (typeof(quantity) = 'integer' AND quantity >= 0),
        unit_price    INTEGER NOT NULL CHECK (typeof(unit_price) = 'integer' AND unit_price >= 0),
        revenue       INTEGER NOT NULL CHECK (typeof(revenue) = 'integer' AND revenue >= 0),
        cost          INTEGER NOT NULL DEFAULT 0 CHECK (typeof(cost) = 'integer'),
        has_recipe    INTEGER NOT NULL DEFAULT 1 CHECK (has_recipe IN (0, 1)),
        cost_complete INTEGER NOT NULL DEFAULT 1 CHECK (cost_complete IN (0, 1)),
        CHECK (revenue = quantity * unit_price),
        UNIQUE (business_date, dish_id)
    )
    )SQL",
    R"SQL(
    CREATE INDEX sales_lines_by_dish ON sales_lines (dish_id, business_date)
    )SQL",
    R"SQL(
    ALTER TABLE stock_movements ADD COLUMN sales_line_id INTEGER REFERENCES sales_lines (id)
    )SQL",

    // --- Triggers ---

    "DROP TRIGGER stock_movements_source",
    R"SQL(
    CREATE TRIGGER stock_movements_source BEFORE INSERT ON stock_movements
    WHEN (NEW.kind = 'receipt') <> (NEW.receipt_line_id IS NOT NULL)
      OR (NEW.kind = 'return') <> (NEW.return_id IS NOT NULL)
      OR (NEW.kind = 'sale') <> (NEW.sales_line_id IS NOT NULL)
    BEGIN
        SELECT RAISE(ABORT, 'A delivery, return or sales movement must name what caused it.');
    END
    )SQL",
    // FR-S3: a sales day can't be changed once a stock count closes its date.
    R"SQL(
    CREATE TRIGGER sales_lines_open_insert BEFORE INSERT ON sales_lines
    WHEN EXISTS (SELECT 1 FROM stock_counts WHERE status = 'posted' AND count_date >= NEW.business_date)
    BEGIN
        SELECT RAISE(ABORT, 'Stock is closed up to this date by a posted stock count.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER sales_lines_open_update BEFORE UPDATE ON sales_lines
    WHEN EXISTS (SELECT 1 FROM stock_counts WHERE status = 'posted' AND count_date >= OLD.business_date)
    BEGIN
        SELECT RAISE(ABORT, 'Stock is closed up to this date by a posted stock count.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER sales_lines_kept BEFORE DELETE ON sales_lines
    BEGIN
        SELECT RAISE(ABORT, 'Sales lines are kept. Set the quantity to zero instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER sales_days_open_update BEFORE UPDATE ON sales_days
    WHEN EXISTS (SELECT 1 FROM stock_counts WHERE status = 'posted' AND count_date >= OLD.business_date)
    BEGIN
        SELECT RAISE(ABORT, 'Stock is closed up to this date by a posted stock count.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER sales_days_kept BEFORE DELETE ON sales_days
    BEGIN
        SELECT RAISE(ABORT, 'A sales day is kept once saved.');
    END
    )SQL",
    "DROP TRIGGER currencies_code_fixed",
    "DROP TRIGGER currencies_decimals_fixed",
    R"SQL(
    CREATE TRIGGER currencies_code_fixed BEFORE UPDATE OF code ON currencies
    WHEN NEW.code <> OLD.code
     AND (OLD.is_home = 0 OR EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM exchange_rates)
          OR EXISTS (SELECT 1 FROM suppliers) OR EXISTS (SELECT 1 FROM receipts) OR EXISTS (SELECT 1 FROM dishes)
          OR EXISTS (SELECT 1 FROM sales_days))
    BEGIN
        SELECT RAISE(ABORT, 'This currency code can''t be changed any more.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER currencies_decimals_fixed BEFORE UPDATE OF decimals ON currencies
    WHEN NEW.decimals <> OLD.decimals
     AND ((OLD.is_home = 1 AND (EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM receipts)
                                OR EXISTS (SELECT 1 FROM dishes) OR EXISTS (SELECT 1 FROM sales_days)))
          OR EXISTS (SELECT 1 FROM receipts WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM purchase_orders WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM supplier_items WHERE last_currency = OLD.code))
    BEGIN
        SELECT RAISE(ABORT, 'The decimal places of a currency can''t be changed once money has been recorded in it.');
    END
    )SQL",
    "INSERT INTO menu_categories (name, sort_order, created_at) VALUES "
    "('Starters', 1, " RM_NOW "), ('Mains', 2, " RM_NOW "), ('Desserts', 3, " RM_NOW "), ('Drinks', 4, " RM_NOW ")",
};

const char *const kMigration5[] = {
    // Payments to suppliers (FR-F2). Voided, never deleted (FR-F6).
    R"SQL(
    CREATE TABLE payments (
        id           INTEGER PRIMARY KEY,
        supplier_id  INTEGER NOT NULL REFERENCES suppliers (id),
        payment_date TEXT NOT NULL )SQL" RM_DATE_CHECK("payment_date") R"SQL(,
        currency     TEXT NOT NULL REFERENCES currencies (code),
        amount       INTEGER NOT NULL CHECK (typeof(amount) = 'integer' AND amount > 0),
        rate         INTEGER NOT NULL CHECK (typeof(rate) = 'integer' AND rate > 0),
        amount_home  INTEGER NOT NULL CHECK (typeof(amount_home) = 'integer'),
        method       TEXT NOT NULL CHECK (method IN ('cash', 'bank_transfer', 'card', 'cheque', 'other')),
        reference    TEXT NOT NULL DEFAULT '',
        note         TEXT NOT NULL DEFAULT '',
        status       TEXT NOT NULL DEFAULT 'posted' CHECK (status IN ('posted', 'voided')),
        created_at   TEXT NOT NULL,
        voided_at    TEXT,
        void_reason  TEXT,
        CHECK ((status = 'voided') = (voided_at IS NOT NULL)),
        CHECK (status = 'posted' OR length(trim(coalesce(void_reason, ''))) > 0)
    )
    )SQL",
    R"SQL(
    CREATE INDEX payments_by_supplier ON payments (supplier_id, payment_date)
    )SQL",
    R"SQL(
    CREATE INDEX payments_by_date ON payments (payment_date)
    )SQL",

    // What each payment paid. Insert-only: moving money off a delivery, when a return credits more than is
    // still owed on it, is a negative row. A payment's rows add up to no more than its amount, and a delivery's
    // to no more than it still owes; the service checks both. Each row keeps its value at the payment's rate and
    // at the delivery's rate, and the difference is the exchange gain or loss (FR-F3).
    R"SQL(
    CREATE TABLE payment_allocations (
        id              INTEGER PRIMARY KEY,
        payment_id      INTEGER NOT NULL REFERENCES payments (id),
        receipt_id      INTEGER NOT NULL REFERENCES receipts (id),
        allocation_date TEXT NOT NULL )SQL" RM_DATE_CHECK("allocation_date") R"SQL(,
        amount          INTEGER NOT NULL CHECK (typeof(amount) = 'integer' AND amount <> 0),
        amount_home     INTEGER NOT NULL CHECK (typeof(amount_home) = 'integer'),
        receipt_home    INTEGER NOT NULL CHECK (typeof(receipt_home) = 'integer'),
        created_at      TEXT NOT NULL
    )
    )SQL",
    R"SQL(
    CREATE INDEX payment_allocations_by_payment ON payment_allocations (payment_id)
    )SQL",
    R"SQL(
    CREATE INDEX payment_allocations_by_receipt ON payment_allocations (receipt_id)
    )SQL",

    // Other expenses (FR-F4). The category is from the expense categories list.
    R"SQL(
    CREATE TABLE expenses (
        id           INTEGER PRIMARY KEY,
        expense_date TEXT NOT NULL )SQL" RM_DATE_CHECK("expense_date") R"SQL(,
        category_id  INTEGER NOT NULL REFERENCES lists (id),
        description  TEXT NOT NULL CHECK (length(trim(description)) > 0),
        currency     TEXT NOT NULL REFERENCES currencies (code),
        amount       INTEGER NOT NULL CHECK (typeof(amount) = 'integer' AND amount > 0),
        rate         INTEGER NOT NULL CHECK (typeof(rate) = 'integer' AND rate > 0),
        amount_home  INTEGER NOT NULL CHECK (typeof(amount_home) = 'integer'),
        method       TEXT NOT NULL CHECK (method IN ('cash', 'bank_transfer', 'card', 'cheque', 'other')),
        supplier_id  INTEGER REFERENCES suppliers (id),
        reference    TEXT NOT NULL DEFAULT '',
        note         TEXT NOT NULL DEFAULT '',
        status       TEXT NOT NULL DEFAULT 'posted' CHECK (status IN ('posted', 'voided')),
        created_at   TEXT NOT NULL,
        voided_at    TEXT,
        void_reason  TEXT,
        CHECK ((status = 'voided') = (voided_at IS NOT NULL)),
        CHECK (status = 'posted' OR length(trim(coalesce(void_reason, ''))) > 0)
    )
    )SQL",
    R"SQL(
    CREATE INDEX expenses_by_date ON expenses (expense_date)
    )SQL",

    // --- Triggers ---

    R"SQL(
    CREATE TRIGGER payments_fixed BEFORE UPDATE ON payments
    WHEN OLD.status = 'voided' OR NEW.status <> 'voided'
      OR NEW.supplier_id <> OLD.supplier_id OR NEW.payment_date <> OLD.payment_date OR NEW.currency <> OLD.currency
      OR NEW.amount <> OLD.amount OR NEW.rate <> OLD.rate OR NEW.amount_home <> OLD.amount_home
      OR NEW.method <> OLD.method OR NEW.reference <> OLD.reference OR NEW.note <> OLD.note
    BEGIN
        SELECT RAISE(ABORT, 'A payment can''t be changed. Void it and enter it again.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER payments_kept BEFORE DELETE ON payments
    BEGIN
        SELECT RAISE(ABORT, 'A payment can''t be deleted. Void it instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER payment_allocations_match BEFORE INSERT ON payment_allocations
    WHEN NOT EXISTS (SELECT 1 FROM payments p JOIN receipts r ON r.id = NEW.receipt_id
                     WHERE p.id = NEW.payment_id AND p.status = 'posted' AND r.status = 'posted'
                       AND r.supplier_id = p.supplier_id AND r.currency = p.currency)
    BEGIN
        SELECT RAISE(ABORT, 'A payment can only pay a standing delivery from the same supplier, in the same currency.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER payment_allocations_fixed BEFORE UPDATE ON payment_allocations
    BEGIN
        SELECT RAISE(ABORT, 'What a payment paid can''t be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER payment_allocations_kept BEFORE DELETE ON payment_allocations
    BEGIN
        SELECT RAISE(ABORT, 'What a payment paid can''t be changed.');
    END
    )SQL",
    // FR-P7: a delivery with a payment allocated can't be reversed.
    R"SQL(
    CREATE TRIGGER receipts_unpaid_reversal BEFORE UPDATE OF status ON receipts
    WHEN NEW.status = 'reversed'
     AND (SELECT coalesce(sum(a.amount), 0) FROM payment_allocations a JOIN payments p ON p.id = a.payment_id
          WHERE a.receipt_id = OLD.id AND p.status = 'posted') <> 0
    BEGIN
        SELECT RAISE(ABORT, 'A delivery with a payment allocated can''t be reversed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER expenses_fixed BEFORE UPDATE ON expenses
    WHEN OLD.status = 'voided' OR NEW.status <> 'voided'
      OR NEW.expense_date <> OLD.expense_date OR NEW.category_id <> OLD.category_id
      OR NEW.description <> OLD.description OR NEW.currency <> OLD.currency OR NEW.amount <> OLD.amount
      OR NEW.rate <> OLD.rate OR NEW.amount_home <> OLD.amount_home OR NEW.method <> OLD.method
      OR coalesce(NEW.supplier_id, 0) <> coalesce(OLD.supplier_id, 0) OR NEW.reference <> OLD.reference
      OR NEW.note <> OLD.note
    BEGIN
        SELECT RAISE(ABORT, 'An expense can''t be changed. Void it and enter it again.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER expenses_kept BEFORE DELETE ON expenses
    BEGIN
        SELECT RAISE(ABORT, 'An expense can''t be deleted. Void it instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER expenses_category BEFORE INSERT ON expenses
    WHEN NOT EXISTS (SELECT 1 FROM lists WHERE id = NEW.category_id AND kind = 'expense_category')
    BEGIN
        SELECT RAISE(ABORT, 'Choose an expense category.');
    END
    )SQL",
    "DROP TRIGGER currencies_code_fixed",
    "DROP TRIGGER currencies_decimals_fixed",
    R"SQL(
    CREATE TRIGGER currencies_code_fixed BEFORE UPDATE OF code ON currencies
    WHEN NEW.code <> OLD.code
     AND (OLD.is_home = 0 OR EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM exchange_rates)
          OR EXISTS (SELECT 1 FROM suppliers) OR EXISTS (SELECT 1 FROM receipts) OR EXISTS (SELECT 1 FROM dishes)
          OR EXISTS (SELECT 1 FROM sales_days) OR EXISTS (SELECT 1 FROM payments)
          OR EXISTS (SELECT 1 FROM expenses))
    BEGIN
        SELECT RAISE(ABORT, 'This currency code can''t be changed any more.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER currencies_decimals_fixed BEFORE UPDATE OF decimals ON currencies
    WHEN NEW.decimals <> OLD.decimals
     AND ((OLD.is_home = 1 AND (EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM receipts)
                                OR EXISTS (SELECT 1 FROM dishes) OR EXISTS (SELECT 1 FROM sales_days)
                                OR EXISTS (SELECT 1 FROM payments) OR EXISTS (SELECT 1 FROM expenses)))
          OR EXISTS (SELECT 1 FROM receipts WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM purchase_orders WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM supplier_items WHERE last_currency = OLD.code)
          OR EXISTS (SELECT 1 FROM payments WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM expenses WHERE currency = OLD.code))
    BEGIN
        SELECT RAISE(ABORT, 'The decimal places of a currency can''t be changed once money has been recorded in it.');
    END
    )SQL",
};

const char *const kMigration6[] = {
    // Supplier tiers (RS-2): a supplier is in the highest tier whose share of spend it reaches.
    R"SQL(
    CREATE TABLE supplier_tiers (
        id                 INTEGER PRIMARY KEY,
        name               TEXT NOT NULL CHECK (length(trim(name)) BETWEEN 1 AND 40),
        min_share          INTEGER NOT NULL UNIQUE
                           CHECK (typeof(min_share) = 'integer' AND min_share BETWEEN 1 AND 10000),
        created_at         TEXT NOT NULL
    )
    )SQL",
    "INSERT INTO supplier_tiers (name, min_share, created_at) VALUES "
    "('Gold', 3000, " RM_NOW "), ('Silver', 1500, " RM_NOW "), ('Bronze', 500, " RM_NOW ")",
};

const char *const kMigration7[] = {
    // Users and roles (section 15.2). The version 1 manager becomes the first admin. Users are deactivated, never
    // deleted, and there is always an active admin. The sign-in throttle and the reset request are per user.
    R"SQL(
    CREATE TABLE users (
        id                  INTEGER PRIMARY KEY,
        username            TEXT NOT NULL CHECK (length(username) BETWEEN 1 AND 64),
        role                TEXT NOT NULL CHECK (role IN ('admin', 'clerk')),
        password_hash       TEXT NOT NULL CHECK (password_hash LIKE '$argon2id$%'),
        active              INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        failed_count        INTEGER NOT NULL DEFAULT 0 CHECK (typeof(failed_count) = 'integer' AND failed_count >= 0),
        last_failed_at      TEXT,
        reset_nonce         TEXT,
        reset_requested_at  TEXT,
        created_at          TEXT NOT NULL,
        password_changed_at TEXT NOT NULL
    )
    )SQL",
    "CREATE UNIQUE INDEX users_unique_name ON users (username COLLATE NOCASE)",
    "INSERT INTO users (id, username, role, password_hash, active, failed_count, last_failed_at, reset_nonce, "
    "reset_requested_at, created_at, password_changed_at) SELECT id, username, 'admin', password_hash, 1, failed_count, "
    "last_failed_at, reset_nonce, reset_requested_at, created_at, password_changed_at FROM manager",
    "DROP TRIGGER manager_not_deleted",
    "DROP TABLE manager",
    R"SQL(
    CREATE TRIGGER users_kept BEFORE DELETE ON users
    BEGIN
        SELECT RAISE(ABORT, 'A user account can''t be deleted. Deactivate it instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER users_keep_an_admin AFTER UPDATE OF role, active ON users
    WHEN NOT EXISTS (SELECT 1 FROM users WHERE role = 'admin' AND active = 1)
    BEGIN
        SELECT RAISE(ABORT, 'There must always be an active admin.');
    END
    )SQL",
    // FR-U5: who did each thing.
    "ALTER TABLE audit_log ADD COLUMN username TEXT",
};

const char *const kMigration8[] = {
    // FR-M2: dish prices in the second currency too, in its minor units. The second currency itself is the
    // 'second_currency' setting.
    "ALTER TABLE dishes ADD COLUMN price_b INTEGER NOT NULL DEFAULT 0 CHECK (typeof(price_b) = 'integer' AND price_b >= 0)",
    "DROP TRIGGER currencies_decimals_fixed",
    R"SQL(
    CREATE TRIGGER currencies_decimals_fixed BEFORE UPDATE OF decimals ON currencies
    WHEN NEW.decimals <> OLD.decimals
     AND ((OLD.is_home = 1 AND (EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM receipts)
                                OR EXISTS (SELECT 1 FROM dishes) OR EXISTS (SELECT 1 FROM sales_days)
                                OR EXISTS (SELECT 1 FROM payments) OR EXISTS (SELECT 1 FROM expenses)))
          OR EXISTS (SELECT 1 FROM receipts WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM purchase_orders WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM supplier_items WHERE last_currency = OLD.code)
          OR EXISTS (SELECT 1 FROM payments WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM expenses WHERE currency = OLD.code)
          OR (OLD.code = (SELECT value FROM settings WHERE key = 'second_currency')
              AND EXISTS (SELECT 1 FROM dishes WHERE price_b > 0)))
    BEGIN
        SELECT RAISE(ABORT, 'The decimal places of a currency can''t be changed once money has been recorded in it.');
    END
    )SQL",
};

// Runs with foreign keys off, because it rebuilds sales_lines (see migrate()).
const char *const kMigration9[] = {
    // Rooms and tables (FR-R6). Names are unique ignoring case: rooms overall, tables within their room.
    R"SQL(
    CREATE TABLE rooms (
        id         INTEGER PRIMARY KEY,
        name       TEXT NOT NULL CHECK (length(name) BETWEEN 1 AND 64),
        sort_order INTEGER NOT NULL DEFAULT 0,
        active     INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at TEXT NOT NULL
    )
    )SQL",
    "CREATE UNIQUE INDEX rooms_unique_name ON rooms (name COLLATE NOCASE)",
    R"SQL(
    CREATE TABLE dining_tables (
        id         INTEGER PRIMARY KEY,
        room_id    INTEGER NOT NULL REFERENCES rooms (id),
        name       TEXT NOT NULL CHECK (length(name) BETWEEN 1 AND 32),
        seats      INTEGER NOT NULL DEFAULT 0 CHECK (typeof(seats) = 'integer' AND seats BETWEEN 0 AND 999),
        sort_order INTEGER NOT NULL DEFAULT 0,
        active     INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at TEXT NOT NULL
    )
    )SQL",
    "CREATE UNIQUE INDEX dining_tables_unique_name ON dining_tables (room_id, name COLLATE NOCASE)",

    // Customers (FR-K1). Two customers may share a name, but not a name and a phone number.
    R"SQL(
    CREATE TABLE customers (
        id         INTEGER PRIMARY KEY,
        name       TEXT NOT NULL CHECK (length(name) BETWEEN 1 AND 100),
        phone      TEXT NOT NULL DEFAULT '' CHECK (length(phone) <= 50),
        contact    TEXT NOT NULL DEFAULT '' CHECK (length(contact) <= 500),
        note       TEXT NOT NULL DEFAULT '' CHECK (length(note) <= 1000),
        active     INTEGER NOT NULL DEFAULT 1 CHECK (active IN (0, 1)),
        created_at TEXT NOT NULL,
        updated_at TEXT NOT NULL
    )
    )SQL",
    "CREATE UNIQUE INDEX customers_unique ON customers (name COLLATE NOCASE, phone)",
    R"SQL(
    CREATE TRIGGER customers_kept BEFORE DELETE ON customers
    BEGIN
        SELECT RAISE(ABORT, 'A customer can''t be deleted. Deactivate them instead.');
    END
    )SQL",

    // Bills (FR-B1). Money in A is in home minor units, money in B in the second currency's. paid_a and paid_b are
    // what was paid with the bill; customer payments pay the rest (customer_allocations).
    R"SQL(
    CREATE TABLE bills (
        id            INTEGER PRIMARY KEY,
        business_date TEXT NOT NULL )SQL" RM_DATE_CHECK("business_date") R"SQL(,
        number        INTEGER NOT NULL CHECK (typeof(number) = 'integer' AND number >= 1),
        room_id       INTEGER REFERENCES rooms (id),
        table_id      INTEGER REFERENCES dining_tables (id),
        customer_id   INTEGER REFERENCES customers (id),
        total_a       INTEGER NOT NULL CHECK (typeof(total_a) = 'integer' AND total_a >= 0),
        total_b       INTEGER NOT NULL CHECK (typeof(total_b) = 'integer' AND total_b >= 0),
        paid_a        INTEGER NOT NULL DEFAULT 0 CHECK (typeof(paid_a) = 'integer' AND paid_a >= 0),
        paid_b        INTEGER NOT NULL DEFAULT 0 CHECK (typeof(paid_b) = 'integer' AND paid_b >= 0),
        note          TEXT NOT NULL DEFAULT '' CHECK (length(note) <= 500),
        cancelled     INTEGER NOT NULL DEFAULT 0 CHECK (cancelled IN (0, 1)),
        cancel_reason TEXT NOT NULL DEFAULT '',
        created_by    TEXT NOT NULL DEFAULT '',
        created_at    TEXT NOT NULL,
        updated_at    TEXT NOT NULL,
        UNIQUE (business_date, number),
        CHECK (cancelled = 0 OR length(cancel_reason) > 0)
    )
    )SQL",
    "CREATE INDEX bills_by_customer ON bills (customer_id, business_date)",
    R"SQL(
    CREATE TABLE bill_lines (
        id          INTEGER PRIMARY KEY,
        bill_id     INTEGER NOT NULL REFERENCES bills (id),
        position    INTEGER NOT NULL,
        dish_id     INTEGER REFERENCES dishes (id),
        description TEXT NOT NULL CHECK (length(description) BETWEEN 1 AND 200),
        quantity    INTEGER NOT NULL CHECK (typeof(quantity) = 'integer' AND quantity >= 1),
        price_a     INTEGER NOT NULL CHECK (typeof(price_a) = 'integer' AND price_a >= 0),
        price_b     INTEGER NOT NULL CHECK (typeof(price_b) = 'integer' AND price_b >= 0),
        amount_a    INTEGER NOT NULL,
        amount_b    INTEGER NOT NULL,
        CHECK (amount_a = quantity * price_a AND amount_b = quantity * price_b)
    )
    )SQL",
    "CREATE INDEX bill_lines_by_bill ON bill_lines (bill_id)",
    "CREATE INDEX bill_lines_by_dish ON bill_lines (dish_id)",
    R"SQL(
    CREATE TRIGGER bills_kept BEFORE DELETE ON bills
    BEGIN
        SELECT RAISE(ABORT, 'A bill is kept once saved. Cancel it instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER bills_stay_cancelled BEFORE UPDATE ON bills
    WHEN OLD.cancelled = 1
    BEGIN
        SELECT RAISE(ABORT, 'A cancelled bill can''t be changed.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER bills_date_fixed BEFORE UPDATE OF business_date, number ON bills
    WHEN NEW.business_date <> OLD.business_date OR NEW.number <> OLD.number
    BEGIN
        SELECT RAISE(ABORT, 'A bill keeps its date and number.');
    END
    )SQL",
    // FR-B2: a bill can't change once a stock count closes its date.
    R"SQL(
    CREATE TRIGGER bills_open_insert BEFORE INSERT ON bills
    WHEN EXISTS (SELECT 1 FROM stock_counts WHERE status = 'posted' AND count_date >= NEW.business_date)
    BEGIN
        SELECT RAISE(ABORT, 'Stock is closed up to this date by a posted stock count.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER bills_open_update BEFORE UPDATE ON bills
    WHEN EXISTS (SELECT 1 FROM stock_counts WHERE status = 'posted' AND count_date >= OLD.business_date)
    BEGIN
        SELECT RAISE(ABORT, 'Stock is closed up to this date by a posted stock count.');
    END
    )SQL",

    // Customer payments (FR-K3). They are voided with a reason, never deleted or changed. What each one paid on
    // each bill is in customer_allocations; the rest is the customer's credit.
    R"SQL(
    CREATE TABLE customer_payments (
        id           INTEGER PRIMARY KEY,
        customer_id  INTEGER NOT NULL REFERENCES customers (id),
        payment_date TEXT NOT NULL )SQL" RM_DATE_CHECK("payment_date") R"SQL(,
        amount_a     INTEGER NOT NULL CHECK (typeof(amount_a) = 'integer' AND amount_a >= 0),
        amount_b     INTEGER NOT NULL CHECK (typeof(amount_b) = 'integer' AND amount_b >= 0),
        method       TEXT NOT NULL,
        note         TEXT NOT NULL DEFAULT '' CHECK (length(note) <= 500),
        voided       INTEGER NOT NULL DEFAULT 0 CHECK (voided IN (0, 1)),
        void_reason  TEXT NOT NULL DEFAULT '',
        voided_at    TEXT,
        created_by   TEXT NOT NULL DEFAULT '',
        created_at   TEXT NOT NULL,
        CHECK (amount_a > 0 OR amount_b > 0),
        CHECK (voided = 0 OR length(void_reason) > 0)
    )
    )SQL",
    "CREATE INDEX customer_payments_by_customer ON customer_payments (customer_id, payment_date)",
    R"SQL(
    CREATE TRIGGER customer_payments_kept BEFORE DELETE ON customer_payments
    BEGIN
        SELECT RAISE(ABORT, 'A payment can''t be deleted. Void it instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER customer_payments_fixed BEFORE UPDATE ON customer_payments
    WHEN OLD.voided = 1 OR NEW.customer_id <> OLD.customer_id OR NEW.payment_date <> OLD.payment_date
      OR NEW.amount_a <> OLD.amount_a OR NEW.amount_b <> OLD.amount_b
    BEGIN
        SELECT RAISE(ABORT, 'A payment can''t be changed. Void it and enter it again.');
    END
    )SQL",
    R"SQL(
    CREATE TABLE customer_allocations (
        id         INTEGER PRIMARY KEY,
        payment_id INTEGER NOT NULL REFERENCES customer_payments (id),
        bill_id    INTEGER NOT NULL REFERENCES bills (id),
        amount_a   INTEGER NOT NULL CHECK (typeof(amount_a) = 'integer' AND amount_a >= 0),
        amount_b   INTEGER NOT NULL CHECK (typeof(amount_b) = 'integer' AND amount_b >= 0),
        created_at TEXT NOT NULL,
        CHECK (amount_a > 0 OR amount_b > 0)
    )
    )SQL",
    "CREATE INDEX customer_allocations_by_bill ON customer_allocations (bill_id)",
    "CREATE INDEX customer_allocations_by_payment ON customer_allocations (payment_id)",

    // FR-B2, FR-B5: a sales day comes from the version 1 sheet or from its bills. Days from bills keep revenue in
    // both currencies, and a dish's revenue is the sum of its bill lines, which may be at different prices.
    "ALTER TABLE sales_days ADD COLUMN source TEXT NOT NULL DEFAULT 'sheet' CHECK (source IN ('sheet', 'bills'))",
    "ALTER TABLE sales_days ADD COLUMN other_revenue_b INTEGER NOT NULL DEFAULT 0 "
    "CHECK (typeof(other_revenue_b) = 'integer' AND other_revenue_b >= 0)",
    R"SQL(
    CREATE TABLE sales_lines_v9 (
        id            INTEGER PRIMARY KEY,
        business_date TEXT NOT NULL REFERENCES sales_days (business_date),
        dish_id       INTEGER NOT NULL REFERENCES dishes (id),
        dish_name     TEXT NOT NULL,
        category_name TEXT NOT NULL DEFAULT '',
        quantity      INTEGER NOT NULL CHECK (typeof(quantity) = 'integer' AND quantity >= 0),
        unit_price    INTEGER NOT NULL CHECK (typeof(unit_price) = 'integer' AND unit_price >= 0),
        revenue       INTEGER NOT NULL CHECK (typeof(revenue) = 'integer' AND revenue >= 0),
        revenue_b     INTEGER NOT NULL DEFAULT 0 CHECK (typeof(revenue_b) = 'integer' AND revenue_b >= 0),
        cost          INTEGER NOT NULL DEFAULT 0 CHECK (typeof(cost) = 'integer'),
        has_recipe    INTEGER NOT NULL DEFAULT 1 CHECK (has_recipe IN (0, 1)),
        cost_complete INTEGER NOT NULL DEFAULT 1 CHECK (cost_complete IN (0, 1)),
        UNIQUE (business_date, dish_id)
    )
    )SQL",
    "INSERT INTO sales_lines_v9 (id, business_date, dish_id, dish_name, category_name, quantity, unit_price, revenue, "
    "revenue_b, cost, has_recipe, cost_complete) SELECT id, business_date, dish_id, dish_name, category_name, quantity, "
    "unit_price, revenue, 0, cost, has_recipe, cost_complete FROM sales_lines",
    "DROP TABLE sales_lines",
    "ALTER TABLE sales_lines_v9 RENAME TO sales_lines",
    "CREATE INDEX sales_lines_by_dish ON sales_lines (dish_id, business_date)",
    // Days from the sheet keep the version 1 rule: revenue is quantity times price.
    R"SQL(
    CREATE TRIGGER sales_lines_sheet_insert BEFORE INSERT ON sales_lines
    WHEN NEW.revenue <> NEW.quantity * NEW.unit_price
     AND (SELECT source FROM sales_days WHERE business_date = NEW.business_date) = 'sheet'
    BEGIN
        SELECT RAISE(ABORT, 'Revenue must be the quantity times the price.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER sales_lines_sheet_update BEFORE UPDATE ON sales_lines
    WHEN NEW.revenue <> NEW.quantity * NEW.unit_price
     AND (SELECT source FROM sales_days WHERE business_date = NEW.business_date) = 'sheet'
    BEGIN
        SELECT RAISE(ABORT, 'Revenue must be the quantity times the price.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER sales_lines_open_insert BEFORE INSERT ON sales_lines
    WHEN EXISTS (SELECT 1 FROM stock_counts WHERE status = 'posted' AND count_date >= NEW.business_date)
    BEGIN
        SELECT RAISE(ABORT, 'Stock is closed up to this date by a posted stock count.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER sales_lines_open_update BEFORE UPDATE ON sales_lines
    WHEN EXISTS (SELECT 1 FROM stock_counts WHERE status = 'posted' AND count_date >= OLD.business_date)
    BEGIN
        SELECT RAISE(ABORT, 'Stock is closed up to this date by a posted stock count.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER sales_lines_kept BEFORE DELETE ON sales_lines
    BEGIN
        SELECT RAISE(ABORT, 'Sales lines are kept. Set the quantity to zero instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER sales_days_source_fixed BEFORE UPDATE OF source ON sales_days
    WHEN NEW.source <> OLD.source
    BEGIN
        SELECT RAISE(ABORT, 'A sales day keeps where its figures come from.');
    END
    )SQL",

    // Money recorded in a currency fixes its decimal places: bills and customer payments too.
    "DROP TRIGGER currencies_decimals_fixed",
    R"SQL(
    CREATE TRIGGER currencies_decimals_fixed BEFORE UPDATE OF decimals ON currencies
    WHEN NEW.decimals <> OLD.decimals
     AND ((OLD.is_home = 1 AND (EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM receipts)
                                OR EXISTS (SELECT 1 FROM dishes) OR EXISTS (SELECT 1 FROM sales_days)
                                OR EXISTS (SELECT 1 FROM payments) OR EXISTS (SELECT 1 FROM expenses)
                                OR EXISTS (SELECT 1 FROM bills) OR EXISTS (SELECT 1 FROM customer_payments)))
          OR EXISTS (SELECT 1 FROM receipts WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM purchase_orders WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM supplier_items WHERE last_currency = OLD.code)
          OR EXISTS (SELECT 1 FROM payments WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM expenses WHERE currency = OLD.code)
          OR (OLD.code = (SELECT value FROM settings WHERE key = 'second_currency')
              AND (EXISTS (SELECT 1 FROM dishes WHERE price_b > 0) OR EXISTS (SELECT 1 FROM bills WHERE total_b > 0)
                   OR EXISTS (SELECT 1 FROM customer_payments WHERE amount_b > 0))))
    BEGIN
        SELECT RAISE(ABORT, 'The decimal places of a currency can''t be changed once money has been recorded in it.');
    END
    )SQL",
};

// Runs with foreign keys off, because it rebuilds the customer payment tables (see migrate()).
const char *const kMigration10[] = {
    // A third currency (外货2), asked for on 2026-12-10: dish prices, bills, customer payments and sales in three
    // currencies. The third currency is the 'third_currency' setting. The trigger that names the payments table goes
    // first, so rebuilding that table doesn't trip over it; it is made again at the end.
    "DROP TRIGGER currencies_decimals_fixed",
    "ALTER TABLE dishes ADD COLUMN price_c INTEGER NOT NULL DEFAULT 0 CHECK (typeof(price_c) = 'integer' AND price_c >= 0)",
    "ALTER TABLE bills ADD COLUMN total_c INTEGER NOT NULL DEFAULT 0 CHECK (typeof(total_c) = 'integer' AND total_c >= 0)",
    "ALTER TABLE bills ADD COLUMN paid_c INTEGER NOT NULL DEFAULT 0 CHECK (typeof(paid_c) = 'integer' AND paid_c >= 0)",
    "ALTER TABLE bill_lines ADD COLUMN price_c INTEGER NOT NULL DEFAULT 0 "
    "CHECK (typeof(price_c) = 'integer' AND price_c >= 0)",
    "ALTER TABLE bill_lines ADD COLUMN amount_c INTEGER NOT NULL DEFAULT 0 CHECK (amount_c = quantity * price_c)",
    "ALTER TABLE sales_lines ADD COLUMN revenue_c INTEGER NOT NULL DEFAULT 0 "
    "CHECK (typeof(revenue_c) = 'integer' AND revenue_c >= 0)",
    "ALTER TABLE sales_days ADD COLUMN other_revenue_c INTEGER NOT NULL DEFAULT 0 "
    "CHECK (typeof(other_revenue_c) = 'integer' AND other_revenue_c >= 0)",

    // A payment may be in the third currency alone, which the old tables' checks refuse.
    R"SQL(
    CREATE TABLE customer_payments_v10 (
        id           INTEGER PRIMARY KEY,
        customer_id  INTEGER NOT NULL REFERENCES customers (id),
        payment_date TEXT NOT NULL )SQL" RM_DATE_CHECK("payment_date") R"SQL(,
        amount_a     INTEGER NOT NULL CHECK (typeof(amount_a) = 'integer' AND amount_a >= 0),
        amount_b     INTEGER NOT NULL CHECK (typeof(amount_b) = 'integer' AND amount_b >= 0),
        amount_c     INTEGER NOT NULL DEFAULT 0 CHECK (typeof(amount_c) = 'integer' AND amount_c >= 0),
        method       TEXT NOT NULL,
        note         TEXT NOT NULL DEFAULT '' CHECK (length(note) <= 500),
        voided       INTEGER NOT NULL DEFAULT 0 CHECK (voided IN (0, 1)),
        void_reason  TEXT NOT NULL DEFAULT '',
        voided_at    TEXT,
        created_by   TEXT NOT NULL DEFAULT '',
        created_at   TEXT NOT NULL,
        CHECK (amount_a > 0 OR amount_b > 0 OR amount_c > 0),
        CHECK (voided = 0 OR length(void_reason) > 0)
    )
    )SQL",
    "INSERT INTO customer_payments_v10 (id, customer_id, payment_date, amount_a, amount_b, amount_c, method, note, "
    "voided, void_reason, voided_at, created_by, created_at) SELECT id, customer_id, payment_date, amount_a, amount_b, "
    "0, method, note, voided, void_reason, voided_at, created_by, created_at FROM customer_payments",
    "DROP TABLE customer_payments",
    "ALTER TABLE customer_payments_v10 RENAME TO customer_payments",
    "CREATE INDEX customer_payments_by_customer ON customer_payments (customer_id, payment_date)",
    R"SQL(
    CREATE TRIGGER customer_payments_kept BEFORE DELETE ON customer_payments
    BEGIN
        SELECT RAISE(ABORT, 'A payment can''t be deleted. Void it instead.');
    END
    )SQL",
    R"SQL(
    CREATE TRIGGER customer_payments_fixed BEFORE UPDATE ON customer_payments
    WHEN OLD.voided = 1 OR NEW.customer_id <> OLD.customer_id OR NEW.payment_date <> OLD.payment_date
      OR NEW.amount_a <> OLD.amount_a OR NEW.amount_b <> OLD.amount_b OR NEW.amount_c <> OLD.amount_c
    BEGIN
        SELECT RAISE(ABORT, 'A payment can''t be changed. Void it and enter it again.');
    END
    )SQL",
    R"SQL(
    CREATE TABLE customer_allocations_v10 (
        id         INTEGER PRIMARY KEY,
        payment_id INTEGER NOT NULL REFERENCES customer_payments (id),
        bill_id    INTEGER NOT NULL REFERENCES bills (id),
        amount_a   INTEGER NOT NULL CHECK (typeof(amount_a) = 'integer' AND amount_a >= 0),
        amount_b   INTEGER NOT NULL CHECK (typeof(amount_b) = 'integer' AND amount_b >= 0),
        amount_c   INTEGER NOT NULL DEFAULT 0 CHECK (typeof(amount_c) = 'integer' AND amount_c >= 0),
        created_at TEXT NOT NULL,
        CHECK (amount_a > 0 OR amount_b > 0 OR amount_c > 0)
    )
    )SQL",
    "INSERT INTO customer_allocations_v10 (id, payment_id, bill_id, amount_a, amount_b, amount_c, created_at) "
    "SELECT id, payment_id, bill_id, amount_a, amount_b, 0, created_at FROM customer_allocations",
    "DROP TABLE customer_allocations",
    "ALTER TABLE customer_allocations_v10 RENAME TO customer_allocations",
    "CREATE INDEX customer_allocations_by_bill ON customer_allocations (bill_id)",
    "CREATE INDEX customer_allocations_by_payment ON customer_allocations (payment_id)",

    // Money recorded in a currency fixes its decimal places: now the third currency too.
    R"SQL(
    CREATE TRIGGER currencies_decimals_fixed BEFORE UPDATE OF decimals ON currencies
    WHEN NEW.decimals <> OLD.decimals
     AND ((OLD.is_home = 1 AND (EXISTS (SELECT 1 FROM stock_movements) OR EXISTS (SELECT 1 FROM receipts)
                                OR EXISTS (SELECT 1 FROM dishes) OR EXISTS (SELECT 1 FROM sales_days)
                                OR EXISTS (SELECT 1 FROM payments) OR EXISTS (SELECT 1 FROM expenses)
                                OR EXISTS (SELECT 1 FROM bills) OR EXISTS (SELECT 1 FROM customer_payments)))
          OR EXISTS (SELECT 1 FROM receipts WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM purchase_orders WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM supplier_items WHERE last_currency = OLD.code)
          OR EXISTS (SELECT 1 FROM payments WHERE currency = OLD.code)
          OR EXISTS (SELECT 1 FROM expenses WHERE currency = OLD.code)
          OR (OLD.code = (SELECT value FROM settings WHERE key = 'second_currency')
              AND (EXISTS (SELECT 1 FROM dishes WHERE price_b > 0) OR EXISTS (SELECT 1 FROM bills WHERE total_b > 0)
                   OR EXISTS (SELECT 1 FROM customer_payments WHERE amount_b > 0)))
          OR (OLD.code = (SELECT value FROM settings WHERE key = 'third_currency')
              AND (EXISTS (SELECT 1 FROM dishes WHERE price_c > 0) OR EXISTS (SELECT 1 FROM bills WHERE total_c > 0)
                   OR EXISTS (SELECT 1 FROM customer_payments WHERE amount_c > 0))))
    BEGIN
        SELECT RAISE(ABORT, 'The decimal places of a currency can''t be changed once money has been recorded in it.');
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
    migrations << statements(kMigration3);
    migrations << statements(kMigration4);
    migrations << statements(kMigration5);
    migrations << statements(kMigration6);
    migrations << statements(kMigration7);
    migrations << statements(kMigration8);
    migrations << statements(kMigration9);
    migrations << statements(kMigration10);
    return migrations;
}

// Migrations that rebuild a table another table refers to. SQLite's way to rebuild a table needs foreign keys
// off, which can only be changed outside a transaction; foreign_key_check confirms nothing was broken.
bool needsForeignKeysOff(int version)
{
    return version == 9 || version == 10;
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
            throw Error(T("database.not_restaurant_manager_file"));
    } else {
        if (scalar(db, QStringLiteral("PRAGMA application_id")).toInt() != kApplicationId)
            throw Error(T("database.not_restaurant_manager_file"));
        if (current > migrations.size())
            throw Error(T("database.saved_by_newer_version"));
    }

    for (int version = current + 1; version <= target; ++version) {
        const bool foreignKeysOff = needsForeignKeysOff(version);
        if (foreignKeysOff)
            execSql(db, QStringLiteral("PRAGMA foreign_keys = OFF"));
        try {
            Transaction transaction(db);
            for (const QString &sql : migrations.at(version - 1))
                execSql(db, sql);
            if (version == 1)
                execSql(db, QStringLiteral("PRAGMA application_id = %1").arg(kApplicationId));
            if (foreignKeysOff) {
                Query check(db, QStringLiteral("PRAGMA foreign_key_check"));
                check.exec();
                if (check.next())
                    throw DatabaseError(T("database.upgrade_broke_links").arg(version));
            }
            execSql(db, QStringLiteral("PRAGMA user_version = %1").arg(version));
            transaction.commit();
        } catch (...) {
            if (foreignKeysOff)
                execSql(db, QStringLiteral("PRAGMA foreign_keys = ON"));
            throw;
        }
        if (foreignKeysOff)
            execSql(db, QStringLiteral("PRAGMA foreign_keys = ON"));
    }
}

} // namespace rm
