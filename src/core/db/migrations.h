#ifndef RM_MIGRATIONS_H
#define RM_MIGRATIONS_H

#include <QtGlobal>

namespace rm {

class Database;

// SQLite's application_id for Restaurant Manager files: "RMDB".
const qint32 kApplicationId = 0x524D4442;

// The schema version this build creates and understands.
int latestSchemaVersion();

// Brings the schema up to date, one migration per transaction. Throws Error if the file belongs to another
// program or was written by a newer version of this one.
void migrate(Database &db);

// The schema version stored in the file (PRAGMA user_version).
int schemaVersion(const Database &db);

} // namespace rm

#endif
