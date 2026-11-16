#ifndef RM_DECIMAL_H
#define RM_DECIMAL_H

#include <QList>
#include <QString>
#include <QtGlobal>

// Exact decimal arithmetic on 64-bit integers (NFR-3). Money, quantities and rates are all whole numbers of
// some small unit, and every conversion between them rounds in mulDiv().

namespace rm {

// Returns 10^n, for n from 0 to 18.
qint64 powerOf10(int n);

// The app's one rounding rule. Returns (a * b * 10^up) / (c * 10^down), rounded to the nearest whole number,
// with halves rounded away from zero: 2.5 becomes 3 and -2.5 becomes -3, so negating an amount negates its
// conversion. Every conversion of money, quantities and rates goes through this function.
//
// Throws Error if c is 0, if up or down is outside 0 to 18, or if the result doesn't fit in 64 bits.
qint64 mulDiv(qint64 a, qint64 b, qint64 c, int up = 0, int down = 0);

// a + b and a * b, throwing Error on overflow.
qint64 checkedAdd(qint64 a, qint64 b);
qint64 checkedMul(qint64 a, qint64 b);

// Splits total into parts in proportion to the weights, so the parts add up to exactly total: each part is
// rounded with mulDiv(), and what rounding leaves over goes to the part with the largest weight. With no weight at
// all, everything goes to the first part. Used to spread discounts, charges and home-currency cost over lines.
QList<qint64> allocate(qint64 total, const QList<qint64> &weights);

// The change from an old price to a new one, in basis points (1/100 of a percent), rounded with the same rule.
// Each price is per its own quantity, so packs of different sizes compare fairly: 100 per 1000 g to 110 per 1000 g
// is +1000. The old price must be above zero.
qint64 priceChangeBasisPoints(qint64 newPrice, qint64 newQuantity, qint64 oldPrice, qint64 oldQuantity);

// Parses a number typed by the user, such as "1,234.5" or "-0.25", into a whole number scaled by 10^scale, so
// "1.5" with scale 2 gives 150. Commas between the digits of the whole part are ignored. Full-width digits, as
// typed with an East Asian input method, are accepted.
//
// Returns false if the text isn't a number, has more than `scale` decimals, or doesn't fit in 64 bits.
bool parseScaled(const QString &text, int scale, qint64 *out);

// Formats a whole number scaled by 10^scale. Trailing zeros after the point are dropped, but at least
// minDecimals decimals are kept. With grouping, the whole part has commas: "1,234.5".
QString formatScaled(qint64 value, int scale, int minDecimals, bool grouping = true);

} // namespace rm

#endif
