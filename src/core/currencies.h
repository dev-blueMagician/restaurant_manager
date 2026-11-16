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

private:
    void checkForeign(const QString &code) const;
    bool moneyRecordedIn(const QString &code) const;

    Database &m_db;
    AuditLog &m_audit;
    const Clock &m_clock;
};

} // namespace rm

#endif
