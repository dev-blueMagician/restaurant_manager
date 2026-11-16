#ifndef RM_LISTS_H
#define RM_LISTS_H

#include <QCoreApplication>
#include <QList>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class Database;

// The lists the manager can edit (section 10).
enum class ListKind { IngredientCategory, Location, WasteReason, ExpenseCategory };

struct ListItem
{
    qint64 id;
    ListKind kind;
    QString name;
    bool active;

    ListItem()
        : id(0)
        , kind(ListKind::IngredientCategory)
        , active(true)
    {
    }
};

class ListService
{
    Q_DECLARE_TR_FUNCTIONS(ListService)

public:
    ListService(Database &db, AuditLog &audit, const Clock &clock);

    // Sorted by name. Inactive items are left out unless asked for.
    QList<ListItem> items(ListKind kind, bool includeInactive = false) const;
    // Throws Error if there is no such item.
    ListItem item(qint64 id) const;

    qint64 add(ListKind kind, const QString &name);
    void rename(qint64 id, const QString &name);
    void setActive(qint64 id, bool active);

    // An item that has been used is deactivated, never deleted (section 10).
    bool isUsed(qint64 id) const;
    void remove(qint64 id);

    // Throws Error unless id is an active item of this kind. 0 means "none" and passes.
    void checkUsable(qint64 id, ListKind kind) const;

    static QString kindName(ListKind kind);
    static const char *kindCode(ListKind kind);

private:
    QString checkName(ListKind kind, const QString &name, qint64 exceptId) const;

    Database &m_db;
    AuditLog &m_audit;
    const Clock &m_clock;
};

} // namespace rm

#endif
