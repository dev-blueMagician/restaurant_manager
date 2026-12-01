#include "rooms.h"
#include "texts.h"

#include "audit.h"
#include "clock.h"
#include "db/database.h"
#include "error.h"

namespace rm {

RoomService::RoomService(Database &db, AuditLog &audit, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_clock(clock)
{
}

// --- Rooms ---

QList<Room> RoomService::rooms(bool includeInactive) const
{
    Query q(m_db, QStringLiteral("SELECT id, name, active FROM rooms WHERE active = 1 OR :all = 1 "
                                 "ORDER BY sort_order, id"));
    q.bind(QStringLiteral(":all"), includeInactive ? 1 : 0);
    q.exec();
    QList<Room> list;
    while (q.next()) {
        Room r;
        r.id = q.int64(0);
        r.name = q.text(1);
        r.active = q.int64(2) != 0;
        list << r;
    }
    return list;
}

Room RoomService::room(qint64 id) const
{
    for (const Room &r : rooms(true)) {
        if (r.id == id)
            return r;
    }
    throw Error(T("rooms.no_such_room"));
}

QString RoomService::checkRoomName(const QString &name, qint64 exceptId) const
{
    const QString clean = name.simplified();
    if (clean.isEmpty())
        throw Error(T("rooms.enter_room_name"));
    if (clean.size() > 64)
        throw Error(T("rooms.room_name_too_long"));
    for (const Room &other : rooms(true)) {
        if (other.id != exceptId && other.name.compare(clean, Qt::CaseInsensitive) == 0)
            throw Error(T("rooms.room_exists").arg(other.name));
    }
    return clean;
}

qint64 RoomService::addRoom(const QString &name)
{
    const QString clean = checkRoomName(name, 0);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO rooms (name, sort_order, created_at) VALUES (:name, "
                                 "(SELECT COALESCE(MAX(sort_order), 0) + 1 FROM rooms), :now)"));
    q.bind(QStringLiteral(":name"), clean);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.exec();
    const qint64 id = q.lastInsertId();
    m_audit.record(audit::RoomsChanged, QStringLiteral("Room %1 added.").arg(clean), QStringLiteral("room"), id);
    transaction.commit();
    return id;
}

void RoomService::renameRoom(qint64 id, const QString &name)
{
    room(id);
    const QString clean = checkRoomName(name, id);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE rooms SET name = :name WHERE id = :id"));
    q.bind(QStringLiteral(":name"), clean);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::RoomsChanged, QStringLiteral("Room renamed to %1.").arg(clean), QStringLiteral("room"), id);
    transaction.commit();
}

void RoomService::move(const QString &table, const QString &scope, qint64 scopeId, qint64 id, int delta)
{
    QString sql = QStringLiteral("SELECT id FROM %1").arg(table);
    if (!scope.isEmpty())
        sql += QStringLiteral(" WHERE %1 = :scope").arg(scope);
    sql += QStringLiteral(" ORDER BY sort_order, id");
    Query q(m_db, sql);
    if (!scope.isEmpty())
        q.bind(QStringLiteral(":scope"), scopeId);
    q.exec();
    QList<qint64> ids;
    while (q.next())
        ids << q.int64(0);
    const int index = ids.indexOf(id);
    const int target = index + (delta < 0 ? -1 : 1);
    if (index < 0 || target < 0 || target >= ids.size())
        return;
    ids.swap(index, target);
    Transaction transaction(m_db);
    for (int i = 0; i < ids.size(); ++i) {
        Query update(m_db, QStringLiteral("UPDATE %1 SET sort_order = :order WHERE id = :id").arg(table));
        update.bind(QStringLiteral(":order"), i + 1);
        update.bind(QStringLiteral(":id"), ids.at(i));
        update.exec();
    }
    transaction.commit();
}

void RoomService::moveRoom(qint64 id, int delta)
{
    move(QStringLiteral("rooms"), QString(), 0, id, delta);
}

void RoomService::setRoomActive(qint64 id, bool active)
{
    const Room r = room(id);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE rooms SET active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":active"), active ? 1 : 0);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::RoomsChanged,
                   QStringLiteral("Room %1 %2.").arg(r.name, active ? QStringLiteral("activated") : QStringLiteral("deactivated")),
                   QStringLiteral("room"), id);
    transaction.commit();
}

bool RoomService::isRoomUsed(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM bills WHERE room_id = :id)"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    return q.next() && q.int64(0) != 0;
}

void RoomService::removeRoom(qint64 id)
{
    const Room r = room(id);
    if (isRoomUsed(id))
        throw Error(T("rooms.room_used"));
    Transaction transaction(m_db);
    Query tables(m_db, QStringLiteral("DELETE FROM dining_tables WHERE room_id = :id"));
    tables.bind(QStringLiteral(":id"), id);
    tables.exec();
    Query q(m_db, QStringLiteral("DELETE FROM rooms WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::RoomsChanged, QStringLiteral("Room %1 deleted.").arg(r.name), QStringLiteral("room"), id);
    transaction.commit();
}

// --- Tables ---

QList<DiningTable> RoomService::tables(qint64 roomId, bool includeInactive) const
{
    Query q(m_db, QStringLiteral("SELECT id, room_id, name, seats, active FROM dining_tables WHERE room_id = :room "
                                 "AND (active = 1 OR :all = 1) ORDER BY sort_order, id"));
    q.bind(QStringLiteral(":room"), roomId);
    q.bind(QStringLiteral(":all"), includeInactive ? 1 : 0);
    q.exec();
    QList<DiningTable> list;
    while (q.next()) {
        DiningTable t;
        t.id = q.int64(0);
        t.roomId = q.int64(1);
        t.name = q.text(2);
        t.seats = int(q.int64(3));
        t.active = q.int64(4) != 0;
        list << t;
    }
    return list;
}

DiningTable RoomService::table(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT id, room_id, name, seats, active FROM dining_tables WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(T("rooms.no_such_table"));
    DiningTable t;
    t.id = q.int64(0);
    t.roomId = q.int64(1);
    t.name = q.text(2);
    t.seats = int(q.int64(3));
    t.active = q.int64(4) != 0;
    return t;
}

QString RoomService::checkTableName(qint64 roomId, const QString &name, qint64 exceptId) const
{
    const QString clean = name.simplified();
    if (clean.isEmpty())
        throw Error(T("rooms.enter_table_name"));
    if (clean.size() > 32)
        throw Error(T("rooms.table_name_too_long"));
    for (const DiningTable &other : tables(roomId, true)) {
        if (other.id != exceptId && other.name.compare(clean, Qt::CaseInsensitive) == 0)
            throw Error(T("rooms.table_exists").arg(other.name));
    }
    return clean;
}

qint64 RoomService::addTable(qint64 roomId, const QString &name, int seats)
{
    const Room r = room(roomId);
    const QString clean = checkTableName(roomId, name, 0);
    if (seats < 0 || seats > 999)
        throw Error(T("rooms.seats_range"));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO dining_tables (room_id, name, seats, sort_order, created_at) VALUES (:room, "
                                 ":name, :seats, (SELECT COALESCE(MAX(sort_order), 0) + 1 FROM dining_tables WHERE "
                                 "room_id = :room2), :now)"));
    q.bind(QStringLiteral(":room"), roomId);
    q.bind(QStringLiteral(":name"), clean);
    q.bind(QStringLiteral(":seats"), seats);
    q.bind(QStringLiteral(":room2"), roomId);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.exec();
    const qint64 id = q.lastInsertId();
    m_audit.record(audit::RoomsChanged, QStringLiteral("Table %1 added to %2.").arg(clean, r.name),
                   QStringLiteral("dining_table"), id);
    transaction.commit();
    return id;
}

void RoomService::updateTable(qint64 id, const QString &name, int seats)
{
    const DiningTable t = table(id);
    const QString clean = checkTableName(t.roomId, name, id);
    if (seats < 0 || seats > 999)
        throw Error(T("rooms.seats_range"));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE dining_tables SET name = :name, seats = :seats WHERE id = :id"));
    q.bind(QStringLiteral(":name"), clean);
    q.bind(QStringLiteral(":seats"), seats);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::RoomsChanged, QStringLiteral("Table %1 changed to %2, %3 seats.").arg(t.name, clean).arg(seats),
                   QStringLiteral("dining_table"), id);
    transaction.commit();
}

void RoomService::moveTable(qint64 id, int delta)
{
    const DiningTable t = table(id);
    move(QStringLiteral("dining_tables"), QStringLiteral("room_id"), t.roomId, id, delta);
}

void RoomService::setTableActive(qint64 id, bool active)
{
    const DiningTable t = table(id);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE dining_tables SET active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":active"), active ? 1 : 0);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::RoomsChanged,
                   QStringLiteral("Table %1 %2.").arg(t.name, active ? QStringLiteral("activated") : QStringLiteral("deactivated")),
                   QStringLiteral("dining_table"), id);
    transaction.commit();
}

bool RoomService::isTableUsed(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM bills WHERE table_id = :id)"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    return q.next() && q.int64(0) != 0;
}

void RoomService::removeTable(qint64 id)
{
    const DiningTable t = table(id);
    if (isTableUsed(id))
        throw Error(T("rooms.table_used"));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("DELETE FROM dining_tables WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::RoomsChanged, QStringLiteral("Table %1 deleted.").arg(t.name), QStringLiteral("dining_table"), id);
    transaction.commit();
}

} // namespace rm
