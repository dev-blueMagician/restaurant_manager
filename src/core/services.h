#ifndef RM_SERVICES_H
#define RM_SERVICES_H

#include "account.h"
#include "audit.h"
#include "currencies.h"
#include "db/database.h"
#include "settings.h"

#include <QString>

namespace rm {

class Clock;

// Everything the app works with, opened on one data folder (section 13, Files on disk). Constructing it opens
// restaurant.db and applies any new migrations. Throws Error.
class Services
{
public:
    Services(const QString &dataDir, const Clock &clock);

    QString dataDir() const { return m_dataDir; }
    QString databasePath() const;
    QString licenceKeyPath() const;
    QString uiStatePath() const;

    const Clock &clock() const { return m_clock; }
    Database &database() { return m_db; }
    AuditLog &audit() { return m_audit; }
    Settings &settings() { return m_settings; }
    CurrencyService &currencies() { return m_currencies; }
    AccountService &account() { return m_account; }

private:
    static QString prepareDatabasePath(const QString &dataDir);

    QString m_dataDir;
    const Clock &m_clock;
    Database m_db;
    AuditLog m_audit;
    Settings m_settings;
    CurrencyService m_currencies;
    AccountService m_account;

    Q_DISABLE_COPY(Services)
};

} // namespace rm

#endif
