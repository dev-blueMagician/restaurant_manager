#include "clock.h"

namespace rm {

QDateTime SystemClock::nowUtc() const
{
    return QDateTime::currentDateTimeUtc();
}

QString toIsoUtc(const QDateTime &time)
{
    QDateTime utc = time.toUTC();
    utc.setTime(QTime(utc.time().hour(), utc.time().minute(), utc.time().second()));
    return utc.toString(Qt::ISODate);
}

QDateTime fromIsoUtc(const QString &text)
{
    QDateTime time = QDateTime::fromString(text, Qt::ISODate);
    if (!time.isValid())
        return QDateTime();
    return time.toUTC();
}

QString toDateText(const QDate &date)
{
    return date.toString(Qt::ISODate);
}

QDate fromDateText(const QString &text)
{
    return QDate::fromString(text, Qt::ISODate);
}

QDate localToday(const Clock &clock)
{
    return clock.nowUtc().toLocalTime().date();
}

} // namespace rm
