#ifndef RM_DATABASE_H
#define RM_DATABASE_H

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

namespace rm {

// One SQLite connection (section 13, Database access). Foreign keys are switched on for every connection.
class Database
{
public:
    // Opens the file, creating it if needed. Use ":memory:" for a temporary database. Throws DatabaseError.
    // The schema is not touched: call migrate() next.
    explicit Database(const QString &path);
    ~Database();

    QSqlDatabase connection() const { return m_db; }
    QString path() const { return m_path; }
    bool inTransaction() const { return m_transactionDepth > 0; }

private:
    friend class Transaction;
    void close();

    QString m_path;
    QString m_connectionName;
    QSqlDatabase m_db;
    int m_transactionDepth;

    Q_DISABLE_COPY(Database)
};

// One prepared SQL statement. Every failure becomes a DatabaseError.
class Query
{
public:
    Query(const Database &db, const QString &sql);

    // A null QString is bound as empty text. Use nullText() or nullInteger() for NULL.
    Query &bind(const QString &placeholder, const QVariant &value);
    Query &exec();
    bool next();

    QVariant value(int column) const;
    qint64 int64(int column) const;
    QString text(int column) const;
    bool isNull(int column) const;

    qint64 lastInsertId() const;
    int rowsAffected() const;

private:
    [[noreturn]] void fail(const QString &step) const;

    QSqlQuery m_query;
    QString m_sql;
};

// Runs one statement that returns no rows.
void execSql(const Database &db, const QString &sql);

// Runs a query that returns one row with one value, and returns that value (or an invalid QVariant if there
// are no rows).
QVariant scalar(const Database &db, const QString &sql);

// A transaction that rolls back unless commit() is called. Transactions can be nested; inner ones use
// savepoints, so an inner failure can be undone without undoing the outer work (NFR-4: every multi-step
// change is one transaction).
class Transaction
{
public:
    explicit Transaction(Database &db);
    ~Transaction();

    void commit();

private:
    Database &m_db;
    int m_level;
    bool m_finished;

    Q_DISABLE_COPY(Transaction)
};

// SQL NULL, for binding. A null QString binds as empty text, not NULL (see Query::bind()).
QVariant nullText();
QVariant nullInteger();

} // namespace rm

#endif
