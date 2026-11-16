#ifndef RM_CLOCK_H
#define RM_CLOCK_H

#include <QDateTime>
#include <QString>

namespace rm {

// The current time. Services take a Clock so tests can control time.
class Clock
{
public:
    virtual ~Clock() {}
    virtual QDateTime nowUtc() const = 0;
};

class SystemClock : public Clock
{
public:
    QDateTime nowUtc() const override;
};

// Row creation times are stored as UTC text, to the second: "2026-11-15T09:30:00Z".
QString toIsoUtc(const QDateTime &time);

// Parses toIsoUtc() text. Returns an invalid QDateTime if the text isn't valid.
QDateTime fromIsoUtc(const QString &text);

} // namespace rm

#endif
