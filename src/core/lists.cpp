#include "lists.h"

#include "audit.h"
#include "clock.h"
#include "db/database.h"
#include "error.h"

#include <algorithm>

namespace rm {

namespace {

const char *const kKindCodes[] = { "ingredient_category", "location", "waste_reason", "expense_category" };

ListKind kindFromCode(const QString &code)
{
    for (int i = 0; i < 4; ++i) {
        if (code == QLatin1String(kKindCodes[i]))
            return ListKind(i);
    }
    return ListKind::IngredientCategory;
}

ListItem readItem(const Query &query)
{
    ListItem item;
    item.id = query.int64(0);
    item.kind = kindFromCode(query.text(1));
    item.name = query.text(2);
    item.active = query.int64(3) != 0;
    return item;
}

} // namespace

ListService::ListService(Database &db, AuditLog &audit, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_clock(clock)
{
}

const char *ListService::kindCode(ListKind kind)
{
    return kKindCodes[int(kind)];
}

QString ListService::kindName(ListKind kind)
{
    switch (kind) {
    case ListKind::IngredientCategory:
        return tr("Ingredient categories");
    case ListKind::Location:
        return tr("Storage locations");
    case ListKind::WasteReason:
        return tr("Waste reasons");
    case ListKind::ExpenseCategory:
        return tr("Expense categories");
    }
    return QString();
}

QList<ListItem> ListService::items(ListKind kind, bool includeInactive) const
{
    Query query(m_db, QStringLiteral("SELECT id, kind, name, active FROM lists WHERE kind = :kind"));
    query.bind(QStringLiteral(":kind"), QString::fromLatin1(kindCode(kind)));
    query.exec();
    QList<ListItem> result;
    while (query.next()) {
        const ListItem item = readItem(query);
        if (item.active || includeInactive)
            result << item;
    }
    std::sort(result.begin(), result.end(), [](const ListItem &a, const ListItem &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return result;
}

ListItem ListService::item(qint64 id) const
{
    Query query(m_db, QStringLiteral("SELECT id, kind, name, active FROM lists WHERE id = :id"));
    query.bind(QStringLiteral(":id"), id);
    query.exec();
    if (!query.next())
        throw Error(tr("That list item no longer exists."));
    return readItem(query);
}

QString ListService::checkName(ListKind kind, const QString &name, qint64 exceptId) const
{
    const QString clean = name.simplified();
    if (clean.isEmpty())
        throw Error(tr("Enter a name."));
    if (clean.size() > 60)
        throw Error(tr("A name can have at most 60 characters."));
    for (const ListItem &other : items(kind, true)) {
        if (other.id != exceptId && other.name.compare(clean, Qt::CaseInsensitive) == 0)
            throw Error(tr("\"%1\" is already in the list.").arg(other.name));
    }
    return clean;
}

qint64 ListService::add(ListKind kind, const QString &name)
{
    const QString clean = checkName(kind, name, 0);
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("INSERT INTO lists (kind, name, created_at) VALUES (:kind, :name, :now)"));
    query.bind(QStringLiteral(":kind"), QString::fromLatin1(kindCode(kind)));
    query.bind(QStringLiteral(":name"), clean);
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.exec();
    const qint64 id = query.lastInsertId();
    m_audit.record(audit::ListChanged, QStringLiteral("Added \"%1\" to %2.").arg(clean, QLatin1String(kindCode(kind))),
                   QStringLiteral("list"), id);
    transaction.commit();
    return id;
}

void ListService::rename(qint64 id, const QString &name)
{
    const ListItem current = item(id);
    const QString clean = checkName(current.kind, name, id);
    if (clean == current.name)
        return;
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE lists SET name = :name WHERE id = :id"));
    query.bind(QStringLiteral(":name"), clean);
    query.bind(QStringLiteral(":id"), id);
    query.exec();
    m_audit.record(audit::ListChanged, QStringLiteral("Renamed \"%1\" to \"%2\".").arg(current.name, clean),
                   QStringLiteral("list"), id);
    transaction.commit();
}

void ListService::setActive(qint64 id, bool active)
{
    const ListItem current = item(id);
    if (current.active == active)
        return;
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE lists SET active = :active WHERE id = :id"));
    query.bind(QStringLiteral(":active"), active ? 1 : 0);
    query.bind(QStringLiteral(":id"), id);
    query.exec();
    m_audit.record(audit::ListChanged,
                   QStringLiteral("%1 \"%2\".").arg(active ? QStringLiteral("Activated") : QStringLiteral("Deactivated"),
                                                    current.name),
                   QStringLiteral("list"), id);
    transaction.commit();
}

bool ListService::isUsed(qint64 id) const
{
    Query query(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM ingredients WHERE category_id = :a OR location_id = :b)"
                                     " OR EXISTS (SELECT 1 FROM stock_movements WHERE reason_id = :c)"
                                     " OR EXISTS (SELECT 1 FROM stock_counts WHERE scope_id = :d)"
                                     " OR EXISTS (SELECT 1 FROM expenses WHERE category_id = :e)"));
    query.bind(QStringLiteral(":a"), id);
    query.bind(QStringLiteral(":b"), id);
    query.bind(QStringLiteral(":c"), id);
    query.bind(QStringLiteral(":d"), id);
    query.bind(QStringLiteral(":e"), id);
    query.exec();
    return query.next() && query.int64(0) != 0;
}

void ListService::remove(qint64 id)
{
    const ListItem current = item(id);
    if (isUsed(id))
        throw Error(tr("\"%1\" has been used, so it can only be deactivated.").arg(current.name));
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("DELETE FROM lists WHERE id = :id"));
    query.bind(QStringLiteral(":id"), id);
    query.exec();
    m_audit.record(audit::ListChanged, QStringLiteral("Deleted \"%1\".").arg(current.name), QStringLiteral("list"), id);
    transaction.commit();
}

void ListService::checkUsable(qint64 id, ListKind kind) const
{
    if (id == 0)
        return;
    const ListItem found = item(id);
    if (found.kind != kind)
        throw Error(tr("\"%1\" isn't one of the %2.").arg(found.name, kindName(kind).toLower()));
    if (!found.active)
        throw Error(tr("\"%1\" has been deactivated.").arg(found.name));
}

} // namespace rm
