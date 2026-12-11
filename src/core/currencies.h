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

    // "1 US dollar = 32.45 New Taiwan dollar", by the currencies' names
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
    // The amounts as they were recorded, such as a dish's prices, in the home, second and third currencies: those
    // that are set, so just the home amount when there is no other.
    QString bothNative(qint64 homeMinor, qint64 secondMinor, qint64 thirdMinor) const;

    // --- The third currency (2026-12-10) ---
    //
    // The program works with three fixed currencies: the home currency (内货), the second (外货1, US dollars) and
    // the third (外货2, Chinese yuan). both() and bothNative() show all three: "450元 | $ 5.00 | RMB 35.00".

    // The third currency, or an invalid Currency if none is set.
    Currency third() const;
    // As setSecond(), for the third currency. It must differ from the home and second currencies.
    void setThird(const QString &code);
    bool canChangeThird() const;
    // A home amount in the third currency at the latest rate on or before the date.
    bool toThird(qint64 homeMinor, const QDate &date, qint64 *thirdMinor) const;
    // The currencies in use, in their order: home, second and third (those that are set).
    QList<Currency> inUse() const;
    // Which of them a currency is: 0 for home, 1 for second, 2 for third, or -1.
    int place(const QString &code) const;
    // The home (0), second (1) or third (2) currency; an invalid Currency if it isn't set.
    Currency atPlace(int place) const;

    // A home amount in another currency, at the latest rate on or before the date; the home currency as it is.
    // Returns false if there is no rate.
    bool convertFromHome(qint64 homeMinor, const Currency &to, const QDate &date, qint64 *minor) const;
    // An amount in a currency in the home currency, at the latest rate on or before the date.
    bool convertToHome(qint64 minor, const Currency &from, const QDate &date, qint64 *homeMinor) const;

    // Makes the currencies the three fixed ones, once: the home currency is renamed 内货 with the symbol 元, and US
    // dollars ($) and Chinese yuan (RMB) are added if needed and become the second (外货1) and third (外货2). A second
    // currency chosen in version 2 stays the second. Nothing happens if both are set already or there is no home
    // currency yet. The program calls this at start.
    void ensureFixedCurrencies();

private:
    void checkForeign(const QString &code) const;
    void setForeign(const char *key, const QString &code, const Currency &current, const Currency &other);
    bool rateFor(int which, const Currency &currency, const QDate &date, qint64 *rate) const;
    bool moneyRecordedIn(const QString &code) const;
    void clearCache() const;

    Database &m_db;
    AuditLog &m_audit;
    const Clock &m_clock;
    // Looked up for every amount shown, so kept until a currency, rate or the setting changes.
    mutable bool m_homeKnown = false;
    mutable Currency m_homeCache;
    mutable bool m_secondKnown = false;
    mutable Currency m_secondCache;
    mutable bool m_thirdKnown = false;
    mutable Currency m_thirdCache;
    // The last rate looked up for the second [0] and third [1] currencies.
    mutable QDate m_rateDate[2];
    mutable bool m_rateFound[2] = { false, false };
    mutable qint64 m_rateCache[2] = { 0, 0 };
};

} // namespace rm

#endif
