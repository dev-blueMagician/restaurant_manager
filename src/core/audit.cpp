#include "audit.h"

#include "clock.h"
#include "db/database.h"

namespace rm {

AuditLog::AuditLog(Database &db, const Clock &clock)
    : m_db(db)
    , m_clock(clock)
{
}

void AuditLog::record(const char *action, const QString &details, const QString &entity, qint64 entityId)
{
    Query query(m_db, QStringLiteral("INSERT INTO audit_log (at, action, entity, entity_id, details) "
                                     "VALUES (:at, :action, :entity, :entity_id, :details)"));
    query.bind(QStringLiteral(":at"), toIsoUtc(m_clock.nowUtc()));
    query.bind(QStringLiteral(":action"), QString::fromLatin1(action));
    query.bind(QStringLiteral(":entity"), entity.isEmpty() ? nullText() : QVariant(entity));
    query.bind(QStringLiteral(":entity_id"), entity.isEmpty() ? nullInteger() : QVariant(entityId));
    query.bind(QStringLiteral(":details"), details);
    query.exec();
}

QList<AuditLog::Entry> AuditLog::recent(int limit) const
{
    Query query(m_db, QStringLiteral("SELECT id, at, action, entity, entity_id, details FROM audit_log "
                                     "ORDER BY id DESC LIMIT :limit"));
    query.bind(QStringLiteral(":limit"), limit);
    query.exec();
    QList<Entry> entries;
    while (query.next()) {
        Entry entry;
        entry.id = query.int64(0);
        entry.at = fromIsoUtc(query.text(1));
        entry.action = query.text(2);
        entry.entity = query.text(3);
        entry.entityId = query.int64(4);
        entry.details = query.text(5);
        entries << entry;
    }
    return entries;
}

} // namespace rm
