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

void migrate(Database &db)
{
    const int current = schemaVersion(db);
    const QList<QStringList> migrations = allMigrations();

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

    for (int version = current + 1; version <= migrations.size(); ++version) {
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
