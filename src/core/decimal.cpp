#include "decimal.h"

#include "error.h"

#include <QCoreApplication>

#include <limits>

namespace rm {

namespace {

typedef __int128 Wide;
typedef unsigned __int128 UWide;

const qint64 kPow10[19] = {
    1LL,
    10LL,
    100LL,
    1000LL,
    10000LL,
    100000LL,
    1000000LL,
    10000000LL,
    100000000LL,
    1000000000LL,
    10000000000LL,
    100000000000LL,
    1000000000000LL,
    10000000000000LL,
    100000000000000LL,
    1000000000000000LL,
    10000000000000000LL,
    100000000000000000LL,
    1000000000000000000LL,
};

Error overflowError()
{
    return Error(QCoreApplication::translate("Decimal", "The number is too large."));
}

Wide wideMul(Wide a, Wide b)
{
    Wide result;
    if (__builtin_mul_overflow(a, b, &result))
        throw overflowError();
    return result;
}

UWide magnitude(Wide value)
{
    return value < 0 ? UWide(0) - UWide(value) : UWide(value);
}

// Divides n by d, rounding halves away from zero. This is the only place in the app where rounding happens.
qint64 roundedDivide(Wide n, Wide d)
{
    if (d == 0)
        throw Error(QCoreApplication::translate("Decimal", "Division by zero."));

    const bool negative = (n < 0) != (d < 0);
    const UWide un = magnitude(n);
    const UWide ud = magnitude(d);
    UWide quotient = un / ud;
    const UWide remainder = un % ud;
    if (remainder >= ud - remainder) // remainder * 2 >= ud, without overflow
        ++quotient;

    const UWide maxPositive = UWide(std::numeric_limits<qint64>::max());
    if (!negative) {
        if (quotient > maxPositive)
            throw overflowError();
        return qint64(quotient);
    }
    if (quotient > maxPositive + 1)
        throw overflowError();
    if (quotient == maxPositive + 1)
        return std::numeric_limits<qint64>::min();
    return -qint64(quotient);
}

bool isAsciiDigit(QChar ch)
{
    return ch.unicode() >= '0' && ch.unicode() <= '9';
}

} // namespace

qint64 powerOf10(int n)
{
    if (n < 0 || n > 18)
        throw overflowError();
    return kPow10[n];
}

qint64 mulDiv(qint64 a, qint64 b, qint64 c, int up, int down)
{
    Wide numerator = wideMul(a, b);
    if (up != 0)
        numerator = wideMul(numerator, powerOf10(up));
    Wide denominator = wideMul(c, powerOf10(down));
    return roundedDivide(numerator, denominator);
}

qint64 checkedAdd(qint64 a, qint64 b)
{
    qint64 result;
    if (__builtin_add_overflow(a, b, &result))
        throw overflowError();
    return result;
}

qint64 checkedMul(qint64 a, qint64 b)
{
    qint64 result;
    if (__builtin_mul_overflow(a, b, &result))
        throw overflowError();
    return result;
}

QList<qint64> allocate(qint64 total, const QList<qint64> &weights)
{
    QList<qint64> parts;
    if (weights.isEmpty())
        return parts;
    qint64 sum = 0;
    int largest = 0;
    for (int i = 0; i < weights.size(); ++i) {
        sum = checkedAdd(sum, weights.at(i));
        if (weights.at(i) > weights.at(largest))
            largest = i;
    }
    if (sum == 0) {
        for (int i = 0; i < weights.size(); ++i)
            parts << (i == 0 ? total : 0);
        return parts;
    }
    qint64 given = 0;
    for (int i = 0; i < weights.size(); ++i) {
        const qint64 part = mulDiv(total, weights.at(i), sum);
        parts << part;
        given = checkedAdd(given, part);
    }
    parts[largest] = checkedAdd(parts.at(largest), total - given);
    return parts;
}

qint64 priceChangeBasisPoints(qint64 newPrice, qint64 newQuantity, qint64 oldPrice, qint64 oldQuantity)
{
    if (oldPrice <= 0 || newQuantity <= 0 || oldQuantity <= 0)
        throw Error(QCoreApplication::translate("Decimal", "A price change needs an old price above zero."));
    // (new / newQuantity - old / oldQuantity) / (old / oldQuantity) = (new * oldQuantity - old * newQuantity)
    // / (old * newQuantity), worked out in 128 bits.
    const Wide numerator = wideMul(newPrice, oldQuantity) - wideMul(oldPrice, newQuantity);
    const Wide denominator = wideMul(oldPrice, newQuantity);
    return roundedDivide(wideMul(numerator, 10000), denominator);
}

bool parseScaled(const QString &text, int scale, qint64 *out)
{
    if (scale < 0 || scale > 18)
        return false;

    // NFKC turns full-width digits and signs into ASCII ones.
    QString s = text.normalized(QString::NormalizationForm_KC).trimmed();
    s.replace(QChar(0x2212), QLatin1Char('-')); // the Unicode minus sign

    const UWide limit = UWide(1) << 64; // any bound above 2^63 will do; it keeps the value small
    int i = 0;
    const int n = s.size();
    bool negative = false;
    if (i < n && (s.at(i) == QLatin1Char('-') || s.at(i) == QLatin1Char('+'))) {
        negative = s.at(i) == QLatin1Char('-');
        ++i;
    }

    UWide value = 0;
    int digits = 0;
    int decimals = 0;
    bool point = false;
    for (; i < n; ++i) {
        const QChar ch = s.at(i);
        if (isAsciiDigit(ch)) {
            if (point && ++decimals > scale)
                return false;
            value = value * 10 + UWide(ch.unicode() - '0');
            if (value > limit)
                return false;
            ++digits;
        } else if (ch == QLatin1Char(',') && !point && digits > 0 && i + 1 < n && isAsciiDigit(s.at(i + 1))) {
            continue; // a thousands separator
        } else if (ch == QLatin1Char('.') && !point) {
            point = true;
        } else {
            return false;
        }
    }
    if (digits == 0)
        return false;

    for (int k = decimals; k < scale; ++k)
        value *= 10; // at most 2^64 * 10^18, well inside 128 bits

    const UWide maxPositive = UWide(std::numeric_limits<qint64>::max());
    if (!negative) {
        if (value > maxPositive)
            return false;
        *out = qint64(value);
    } else {
        if (value > maxPositive + 1)
            return false;
        *out = value == maxPositive + 1 ? std::numeric_limits<qint64>::min() : -qint64(value);
    }
    return true;
}

QString formatScaled(qint64 value, int scale, int minDecimals, bool grouping)
{
    const quint64 p = quint64(powerOf10(scale));
    const bool negative = value < 0;
    const quint64 mag = negative ? quint64(0) - quint64(value) : quint64(value);

    QString whole = QString::number(mag / p);
    if (grouping) {
        for (int pos = whole.size() - 3; pos > 0; pos -= 3)
            whole.insert(pos, QLatin1Char(','));
    }

    QString fraction;
    if (scale > 0) {
        fraction = QString::number(mag % p).rightJustified(scale, QLatin1Char('0'));
        int keep = scale;
        while (keep > minDecimals && fraction.at(keep - 1) == QLatin1Char('0'))
            --keep;
        fraction.truncate(keep);
    }

    QString result;
    if (negative && mag != 0)
        result += QLatin1Char('-');
    result += whole;
    if (!fraction.isEmpty()) {
        result += QLatin1Char('.');
        result += fraction;
    }
    return result;
}

} // namespace rm
