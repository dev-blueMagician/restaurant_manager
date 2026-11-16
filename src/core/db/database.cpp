#include "db/database.h"

#include "error.h"

#include <QAtomicInt>
#include <QCoreApplication>
#include <QSqlError>
#include <QtDebug>

namespace rm {

namespace {

QAtomicInt g_connectionCounter;

QString databaseMessage(const QString &detail)
{
    return QCoreApplication::translate("Database", "The database reported an error: %1").arg(detail);
}

} // namespace

Database::Database(const QString &path)
    : m_path(path)
    , m_transactionDepth(0)
{
    m_connectionName = QStringLiteral("rm-%1").arg(g_connectionCounter.fetchAndAddRelaxed(1));
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    if (!m_db.isValid()) {
        close();
        throw DatabaseError(QCoreApplication::translate("Database", "The SQLite database driver is missing."));
    }
    m_db.setDatabaseName(path);
    m_db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
    if (!m_db.open()) {
        const QString detail = m_db.lastError().text();
        close();
        throw DatabaseError(databaseMessage(detail));
    }

    try {
        // Reading the schema first makes SQLite reject a file that isn't a database straight away.
        scalar(*this, QStringLiteral("SELECT count(*) FROM sqlite_master"));
        execSql(*this, QStringLiteral("PRAGMA foreign_keys = ON"));
        if (scalar(*this, QStringLiteral("PRAGMA foreign_keys")).toInt() != 1)
            throw DatabaseError(QCoreApplication::translate("Database", "SQLite foreign keys can't be switched on."));
        execSql(*this, QStringLiteral("PRAGMA synchronous = FULL"));
    } catch (...) {
        close();
        throw;
    }
}

Database::~Database()
{
    close();
}

void Database::close()
{
    if (m_db.isOpen())
        m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connectionName);
}

Query::Query(const Database &db, const QString &sql)
    : m_query(db.connection())
    , m_sql(sql)
{
    m_query.setForwardOnly(true);
    if (!m_query.prepare(sql))
        fail(QStringLiteral("prepare"));
}

Query &Query::bind(const QString &placeholder, const QVariant &value)
{
    // Qt binds a null QString, such as QString(), as SQL NULL. Text is never meant to be NULL by accident, so it
    // is stored as empty text instead; nullText() and nullInteger() are the way to store NULL.
    if (value.type() == QVariant::String && value.toString().isNull())
        m_query.bindValue(placeholder, QString::fromLatin1(""));
    else
        m_query.bindValue(placeholder, value);
    return *this;
}

Query &Query::exec()
{
    if (!m_query.exec())
        fail(QStringLiteral("exec"));
    return *this;
}

bool Query::next()
{
    if (m_query.next())
        return true;
    if (m_query.lastError().isValid() && m_query.lastError().type() != QSqlError::NoError)
        fail(QStringLiteral("next"));
    return false;
}

QVariant Query::value(int column) const
{
    return m_query.value(column);
}

qint64 Query::int64(int column) const
{
    return m_query.value(column).toLongLong();
}

QString Query::text(int column) const
{
    return m_query.value(column).toString();
}

bool Query::isNull(int column) const
{
    return m_query.isNull(column);
}

qint64 Query::lastInsertId() const
{
    return m_query.lastInsertId().toLongLong();
}

int Query::rowsAffected() const
{
    return m_query.numRowsAffected();
}

void Query::fail(const QString &step) const
{
    const QSqlError error = m_query.lastError();
    qWarning().noquote() << "SQL" << step << "failed:" << error.text() << "in:" << m_sql.simplified();
    QString detail = error.databaseText();
    if (detail.isEmpty())
        detail = error.text();
    throw DatabaseError(databaseMessage(detail));
}

void execSql(const Database &db, const QString &sql)
{
    Query(db, sql).exec();
}

QVariant scalar(const Database &db, const QString &sql)
{
    Query query(db, sql);
    query.exec();
    if (!query.next())
        return QVariant();
    return query.value(0);
}

Transaction::Transaction(Database &db)
    : m_db(db)
    , m_level(db.m_transactionDepth)
    , m_finished(false)
{
    if (m_level == 0)
        execSql(m_db, QStringLiteral("BEGIN IMMEDIATE"));
    else
        execSql(m_db, QStringLiteral("SAVEPOINT sp%1").arg(m_level));
    ++m_db.m_transactionDepth;
}

Transaction::~Transaction()
{
    if (m_finished)
        return;
    try {
        if (m_level == 0) {
            execSql(m_db, QStringLiteral("ROLLBACK"));
        } else {
            execSql(m_db, QStringLiteral("ROLLBACK TO sp%1").arg(m_level));
            execSql(m_db, QStringLiteral("RELEASE sp%1").arg(m_level));
        }
    } catch (const std::exception &e) {
        qWarning() << "Rollback failed:" << e.what();
    }
    --m_db.m_transactionDepth;
}

void Transaction::commit()
{
    if (m_finished)
        return;
    if (m_level == 0)
        execSql(m_db, QStringLiteral("COMMIT"));
    else
        execSql(m_db, QStringLiteral("RELEASE sp%1").arg(m_level));
    m_finished = true;
    --m_db.m_transactionDepth;
}

QVariant nullText()
{
    return QVariant(); // an invalid QVariant binds as NULL
}

QVariant nullInteger()
{
    return QVariant();
}

} // namespace rm
