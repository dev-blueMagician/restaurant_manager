#ifndef RM_ROOMS_H
#define RM_ROOMS_H

#include <QList>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class Database;

// A dining room or area of the restaurant, such as Main hall or Room 8 (FR-R6).
struct Room
{
    qint64 id = 0;
    QString name;
    bool active = true;
};

// A table in a room.
struct DiningTable
{
    qint64 id = 0;
    qint64 roomId = 0;
    QString name; // "1", "A1"
    int seats = 0; // 0 when not given
    bool active = true;
};

// Settings > Rooms and tables (FR-R6). Rooms and tables keep the order they are put in. One that has been used
// on a bill can only be deactivated.
class RoomService
{
public:
    RoomService(Database &db, AuditLog &audit, const Clock &clock);

    // In display order. Inactive ones are left out unless asked for.
    QList<Room> rooms(bool includeInactive = false) const;
    Room room(qint64 id) const; // throws Error if there is none
    qint64 addRoom(const QString &name);
    void renameRoom(qint64 id, const QString &name);
    void moveRoom(qint64 id, int delta);
    void setRoomActive(qint64 id, bool active);
    bool isRoomUsed(qint64 id) const;
    // Deletes a room that has never been used, with its tables.
    void removeRoom(qint64 id);

    QList<DiningTable> tables(qint64 roomId, bool includeInactive = false) const;
    DiningTable table(qint64 id) const; // throws Error if there is none
    qint64 addTable(qint64 roomId, const QString &name, int seats = 0);
    void updateTable(qint64 id, const QString &name, int seats);
    void moveTable(qint64 id, int delta);
    void setTableActive(qint64 id, bool active);
    bool isTableUsed(qint64 id) const;
    void removeTable(qint64 id);

private:
    QString checkRoomName(const QString &name, qint64 exceptId) const;
    QString checkTableName(qint64 roomId, const QString &name, qint64 exceptId) const;
    void move(const QString &table, const QString &scope, qint64 scopeId, qint64 id, int delta);

    Database &m_db;
    AuditLog &m_audit;
    const Clock &m_clock;
};

} // namespace rm

#endif
