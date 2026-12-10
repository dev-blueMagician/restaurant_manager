#ifndef RM_MONEY_H
#define RM_MONEY_H

#include <QString>
#include <QtGlobal>

// Money and exchange rates (section 4, NFR-3). Amounts are whole minor units of their currency, such as cents.

namespace rm {

struct Currency
{
    QString code;   // three capital letters, such as "TWD"
    QString name;   // "New Taiwan dollar"
    QString symbol; // "NT$"
    int decimals;   // 0 to 3

    Currency()
        : decimals(2)
    {
    }
    Currency(const QString &code, const QString &name, const QString &symbol, int decimals)
        : code(code)
        , name(name)
        , symbol(symbol)
        , decimals(decimals)
    {
    }

    bool isValid() const { return !code.isEmpty(); }
};

// Checks a currency entered by hand (FR-C1, FR-C2): trims the fields and puts the code in capitals.
// Throws Error with a message for the manager if something is wrong.
void validateCurrency(Currency *currency);

// "3,900" or "120.00": the amount in major units, with thousands separators.
QString formatAmount(qint64 minor, const Currency &currency);

enum class MoneyLabel { Symbol, Code };

// "NT$ 3,900" (with the symbol) or "USD 120.00" (with the code). A symbol in Chinese follows the amount: "450元".
QString formatMoney(qint64 minor, const Currency &currency, MoneyLabel label = MoneyLabel::Symbol);

// Parses an amount typed in major units, such as "1,234.50". Returns false if it isn't a number or has more
// decimals than the currency allows.
bool parseMoney(const QString &text, const Currency &currency, qint64 *minor);

// Exchange rates are whole units of 10^-10 (NFR-3). "1 USD = 32.45 TWD" is stored as 324500000000, and always
// means home-currency units per one unit of the other currency.
const int kRateScale = 10;
// The rate of the home currency against itself: 1.
const qint64 kRateOne = 10000000000LL;

// Parses a rate typed by the manager, such as "32.45". It must be above zero, with up to 10 decimals (FR-C3).
bool parseRate(const QString &text, qint64 *rate);

// "32.45"
QString formatRate(qint64 rate);

// Converts an amount in another currency to the home currency at the given rate (FR-C4).
qint64 toHome(qint64 minor, const Currency &from, qint64 rate, const Currency &home);

// Converts a home-currency amount to another currency at the given rate, for reports shown in that currency
// (FR-C5).
qint64 fromHome(qint64 homeMinor, const Currency &home, qint64 rate, const Currency &to);

} // namespace rm

#endif
