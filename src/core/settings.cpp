#include "settings.h"

#include "audit.h"
#include "db/database.h"
#include "error.h"

namespace rm {

const int Settings::kDefaultIdleLockMinutes;
const int Settings::kMinIdleLockMinutes;
const int Settings::kMaxIdleLockMinutes;

Settings::Settings(Database &db, AuditLog &audit)
    : m_db(db)
    , m_audit(audit)
{
}

QString Settings::value(const char *key, const QString &fallback) const
{
    Query query(m_db, QStringLiteral("SELECT value FROM settings WHERE key = :key"));
    query.bind(QStringLiteral(":key"), QString::fromLatin1(key));
    query.exec();
    if (!query.next())
        return fallback;
    return query.text(0);
}

void Settings::setValue(const char *key, const QString &value)
{
    Query query(m_db, QStringLiteral("INSERT OR REPLACE INTO settings (key, value) VALUES (:key, :value)"));
    query.bind(QStringLiteral(":key"), QString::fromLatin1(key));
    query.bind(QStringLiteral(":value"), value);
    query.exec();
}

QString Settings::restaurantName() const
{
    return value(setting::RestaurantName);
}

QString Settings::restaurantAddress() const
{
    return value(setting::RestaurantAddress);
}

int Settings::idleLockMinutes() const
{
    bool ok = false;
    const int minutes = value(setting::IdleLockMinutes).toInt(&ok);
    if (!ok || minutes < kMinIdleLockMinutes || minutes > kMaxIdleLockMinutes)
        return kDefaultIdleLockMinutes;
    return minutes;
}

QString Settings::checkRestaurantName(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        throw Error(tr("Enter the restaurant's name."));
    if (trimmed.size() > 100)
        throw Error(tr("The restaurant's name can have at most 100 characters."));
    return trimmed;
}

void Settings::setRestaurantDetails(const QString &name, const QString &address)
{
    const QString cleanName = checkRestaurantName(name);
    const QString cleanAddress = address.trimmed();
    if (cleanAddress.size() > 500)
        throw Error(tr("The address can have at most 500 characters."));
    if (cleanName == restaurantName() && cleanAddress == restaurantAddress())
        return;

    Transaction transaction(m_db);
    setValue(setting::RestaurantName, cleanName);
    setValue(setting::RestaurantAddress, cleanAddress);
    m_audit.record(audit::SettingsChanged, QStringLiteral("Restaurant name and address changed."));
    transaction.commit();
}

void Settings::setIdleLockMinutes(int minutes)
{
    if (minutes < kMinIdleLockMinutes || minutes > kMaxIdleLockMinutes)
        throw Error(tr("The idle lock time must be from %1 to %2 minutes.")
                        .arg(kMinIdleLockMinutes)
                        .arg(kMaxIdleLockMinutes));
    const int old = idleLockMinutes();
    if (old == minutes)
        return;

    Transaction transaction(m_db);
    setValue(setting::IdleLockMinutes, QString::number(minutes));
    m_audit.record(audit::SettingsChanged,
                   QStringLiteral("Idle lock changed from %1 to %2 minutes.").arg(old).arg(minutes));
    transaction.commit();
}

} // namespace rm
