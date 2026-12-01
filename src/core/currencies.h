#ifndef RM_CURRENCIES_H
#define RM_CURRENCIES_H

#include "money.h"

#include <QCoreApplication>
#include <QDate>
#include <QList>

namespace rm {

class AuditLog;
class Clock;
class Database;

// Currencies offered at first run (FR-C1). Decimals are those in everyday use, so TWD has none.
QList<Currency> commonCurrencies();

// "1 USD = 32.45 TWD on 2026-11-15" (FR-C3).
struct ExchangeRate
{
    qint64 id;
    QString currency;
    QDate date;
    qint64 rate; // home units per one unit of the currency, in 10^-10 (kRateScale)

    ExchangeRate()
        : id(0)
        , rate(0)
    {
    }
};

struct CurrencyInfo
{
    Currency currency;
    bool home;
    bool active;
    bool hasRate;
    ExchangeRate latestRate;

    CurrencyInfo()
        : home(false)
        , active(true)
        , hasRate(false)
    {
    }
};

// Currencies and exchange rates (section 4).
class CurrencyService
{
    Q_DECLARE_TR_FUNCTIONS(CurrencyService)

public:
    CurrencyService(Database &db, AuditLog &audit, const Clock &clock);

    bool hasHome() const;
    // Throws Error if there is no home currency yet.
    Currency home() const;
    // Returns an invalid Currency if there is none with this code.
    Currency find(const QString &code) const;

    // Home currency first, then the others by code.
    QList<CurrencyInfo> list(bool includeInactive = true) const;

    // FR-C2. Throws Error if the code is taken or something is invalid.
    void add(const Currency &currency);

    // Changes a currency's name and symbol at any time. Its code and decimals can change only while
    // canChangeCodeAndDecimals() is true (FR-C1).
    void update(const QString &code, const Currency &changed);
    bool canChangeCodeAndDecimals(const QString &code) const;

    void setActive(const QString &code, bool active);

    // True once any money in the home currency has been recorded (FR-C1).
    bool anyMoneyRecorded() const;

    // --- Exchange rates (FR-C3, FR-C4) ---

    // Newest first.
    QList<ExchangeRate> rates(const QString &code) const;
    // Saves the rate for that date, replacing one already saved for the same date.
    void saveRate(const QString &code, const QDate &date, qint64 rate);
    void deleteRate(qint64 id);
    // The latest rate on or before the date. Returns false if there is none (FR-C6).
    bool rateOn(const QString &code, const QDate &date, ExchangeRate *rate) const;

    // "1 USD = 32.45 TWD"
    QString describeRate(const QString &code, qint64 rate) const;

    // --- The second currency (FR-M1, FR-M4) ---

    // The second currency, such as CNY, or an invalid Currency if none is chosen.
    Currency second() const;
    // Chooses the second currency: an active one other than the home currency. An empty code means none. Refused
    // once prices or other amounts have been recorded in it (canChangeSecond()).
    void setSecond(const QString &code);
    bool canChangeSecond() const;
    // A home amount in the second currency at the latest rate on or before the date. Returns false if there is no
    // second currency or no rate.
    bool toSecond(qint64 homeMinor, const QDate &date, qint64 *secondMinor) const;
    // "NT$ 3,900 | ¥ 870.00": a home amount in both currencies, the second at the rate of the date (today if no date
    // is given). Just the home amount when there is no second currency; "no rate" when there is no rate.
    QString both(qint64 homeMinor, const QDate &date = QDate()) const;
    // Both amounts as they were recorded, such as a dish's two prices. Just the home amount with no second currency.
    QString bothNative(qint64 homeMinor, qint64 secondMinor) const;

private:
    void checkForeign(const QString &code) const;
    bool moneyRecordedIn(const QString &code) const;
    void clearCache() const;

    Database &m_db;
    AuditLog &m_audit;
    const Clock &m_clock;
    // Looked up for every amount shown, so kept until a currency, rate or the setting changes.
    mutable bool m_secondKnown = false;
    mutable Currency m_secondCache;
    mutable QDate m_rateDate;
    mutable bool m_rateFound = false;
    mutable qint64 m_rateCache = 0;
};

} // namespace rm

#endif
