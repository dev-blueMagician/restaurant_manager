#include "money.h"

#include "decimal.h"
#include "error.h"

#include <QCoreApplication>

namespace rm {

namespace {

bool isControl(QChar ch)
{
    return ch.category() == QChar::Other_Control || ch.category() == QChar::Other_Format;
}

bool hasControlCharacters(const QString &text)
{
    for (int i = 0; i < text.size(); ++i) {
        if (isControl(text.at(i)))
            return true;
    }
    return false;
}

} // namespace

void validateCurrency(Currency *currency)
{
    currency->code = currency->code.trimmed().toUpper();
    currency->name = currency->name.trimmed();
    currency->symbol = currency->symbol.trimmed();

    const QString &code = currency->code;
    bool codeOk = code.size() == 3;
    for (int i = 0; codeOk && i < code.size(); ++i)
        codeOk = code.at(i).unicode() >= 'A' && code.at(i).unicode() <= 'Z';
    if (!codeOk)
        throw Error(QCoreApplication::translate("Money", "The currency code must be three letters, such as USD."));
    if (currency->name.isEmpty())
        throw Error(QCoreApplication::translate("Money", "Enter the currency's name."));
    if (currency->name.size() > 60 || hasControlCharacters(currency->name))
        throw Error(QCoreApplication::translate("Money", "The currency's name is too long or has characters that can't be used."));
    if (currency->symbol.isEmpty())
        throw Error(QCoreApplication::translate("Money", "Enter the currency's symbol, such as $."));
    if (currency->symbol.size() > 8 || hasControlCharacters(currency->symbol))
        throw Error(QCoreApplication::translate("Money", "The currency symbol can have at most 8 characters."));
    if (currency->decimals < 0 || currency->decimals > 3)
        throw Error(QCoreApplication::translate("Money", "A currency has from 0 to 3 decimal places."));
}

QString formatAmount(qint64 minor, const Currency &currency)
{
    return formatScaled(minor, currency.decimals, currency.decimals, true);
}

QString formatMoney(qint64 minor, const Currency &currency, MoneyLabel label)
{
    const QString prefix = label == MoneyLabel::Code ? currency.code : currency.symbol;
    return prefix + QLatin1Char(' ') + formatAmount(minor, currency);
}

bool parseMoney(const QString &text, const Currency &currency, qint64 *minor)
{
    return parseScaled(text, currency.decimals, minor);
}

bool parseRate(const QString &text, qint64 *rate)
{
    qint64 value = 0;
    if (!parseScaled(text, kRateScale, &value) || value <= 0)
        return false;
    *rate = value;
    return true;
}

QString formatRate(qint64 rate)
{
    return formatScaled(rate, kRateScale, 0, true);
}

qint64 toHome(qint64 minor, const Currency &from, qint64 rate, const Currency &home)
{
    // home = minor / 10^from.decimals * rate / 10^10 * 10^home.decimals
    return mulDiv(minor, rate, 1, home.decimals, kRateScale + from.decimals);
}

qint64 fromHome(qint64 homeMinor, const Currency &home, qint64 rate, const Currency &to)
{
    // other = homeMinor / 10^home.decimals / (rate / 10^10) * 10^to.decimals
    return mulDiv(homeMinor, 1, rate, kRateScale + to.decimals, home.decimals);
}

} // namespace rm
