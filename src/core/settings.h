#ifndef RM_SETTINGS_H
#define RM_SETTINGS_H

#include <QCoreApplication>
#include <QString>

namespace rm {

class AuditLog;
class Database;

// The keys of the settings table.
namespace setting {
const char RestaurantName[] = "restaurant_name";
const char RestaurantAddress[] = "restaurant_address";
const char IdleLockMinutes[] = "idle_lock_minutes";
const char PriceAlertBasisPoints[] = "price_alert_basis_points";
const char TargetFoodCostBasisPoints[] = "target_food_cost_basis_points";
} // namespace setting

// The manager's settings (section 10), stored in the database. Missing settings have defaults.
class Settings
{
    Q_DECLARE_TR_FUNCTIONS(Settings)

public:
    static const int kDefaultIdleLockMinutes = 10;
    static const int kMinIdleLockMinutes = 1;
    static const int kMaxIdleLockMinutes = 60;
    // FR-P5: a price change of more than this is flagged. In basis points: 500 is 5%.
    static const int kDefaultPriceAlertBasisPoints = 500;
    static const int kMinPriceAlertBasisPoints = 1;
    static const int kMaxPriceAlertBasisPoints = 10000;
    // FR-R4: dishes whose food cost is above this are highlighted. 3000 is 30%.
    static const int kDefaultTargetFoodCostBasisPoints = 3000;

    Settings(Database &db, AuditLog &audit);

    // Raw access. setValue() writes no audit entry; the typed setters below do.
    QString value(const char *key, const QString &fallback = QString()) const;
    void setValue(const char *key, const QString &value);

    QString restaurantName() const;
    QString restaurantAddress() const;
    int idleLockMinutes() const;
    int priceAlertBasisPoints() const;
    int targetFoodCostBasisPoints() const;

    // Throws Error if the name is empty or too long.
    void setRestaurantDetails(const QString &name, const QString &address);
    // FR-A3: from 1 to 60 minutes. Throws Error otherwise.
    void setIdleLockMinutes(int minutes);
    // From 0.01% to 100%. Throws Error otherwise.
    void setPriceAlertBasisPoints(int basisPoints);
    // From 0.01% to 100%. Throws Error otherwise.
    void setTargetFoodCostBasisPoints(int basisPoints);

    // Checks a restaurant name and returns it trimmed. Throws Error if it is empty or too long.
    static QString checkRestaurantName(const QString &name);

private:
    Database &m_db;
    AuditLog &m_audit;
};

} // namespace rm

#endif
