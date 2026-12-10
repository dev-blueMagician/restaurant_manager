#include "money.h"
#include "texts.h"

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
        throw Error(T("money.currency_code_must_be_three"));
    if (currency->name.isEmpty())
        throw Error(T("money.enter_currency_s_name"));
    if (currency->name.size() > 60 || hasControlCharacters(currency->name))
        throw Error(T("money.currency_s_name_is_too"));
    if (currency->symbol.isEmpty())
        throw Error(T("money.enter_currency_s_symbol_such"));
    if (currency->symbol.size() > 8 || hasControlCharacters(currency->symbol))
        throw Error(T("money.currency_symbol_can_have_at"));
    if (currency->decimals < 0 || currency->decimals > 3)
        throw Error(T("money.currency_has_from_0_to"));
}

QString formatAmount(qint64 minor, const Currency &currency)
{
    return formatScaled(minor, currency.decimals, currency.decimals, true);
}

QString formatMoney(qint64 minor, const Currency &currency, MoneyLabel label)
{
    const QString prefix = label == MoneyLabel::Code ? currency.code : currency.symbol;
    // A symbol in Chinese, such as 元, follows the amount, as it is written: "450元".
    if (label == MoneyLabel::Symbol && !prefix.isEmpty() && prefix.at(0).unicode() >= 0x2E80)
        return formatAmount(minor, currency) + prefix;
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
