#include "units.h"

#include "decimal.h"

#include <QStringList>

namespace rm {

namespace {

struct UnitName
{
    BaseUnit base;
    int exponent;
    const char *symbol;
    const char *names; // other accepted spellings, separated by spaces
};

const UnitName kUnits[] = {
    { BaseUnit::Gram, 0, "g", "gram grams gr" },
    { BaseUnit::Gram, 3, "kg", "kilo kilos kilogram kilograms kgs" },
    { BaseUnit::Millilitre, 0, "ml", "millilitre millilitres milliliter milliliters" },
    { BaseUnit::Millilitre, 3, "L", "l litre litres liter liters ltr" },
    { BaseUnit::Piece, 0, "pcs", "pc piece pieces ea each" },
};

int unitScale(const Unit &unit)
{
    return kQuantityScale + unit.exponent;
}

} // namespace

QList<Unit> unitsFor(BaseUnit base)
{
    QList<Unit> units;
    for (const UnitName &u : kUnits) {
        if (u.base == base)
            units << Unit(u.base, QString::fromLatin1(u.symbol), u.exponent);
    }
    return units;
}

Unit baseUnit(BaseUnit base)
{
    return unitsFor(base).first();
}

bool findUnit(BaseUnit base, const QString &name, Unit *unit)
{
    const QString wanted = name.trimmed().toLower();
    if (wanted.isEmpty())
        return false;
    for (const UnitName &u : kUnits) {
        if (u.base != base)
            continue;
        QStringList names = QString::fromLatin1(u.names).split(QLatin1Char(' '));
        names << QString::fromLatin1(u.symbol).toLower();
        if (names.contains(wanted)) {
            *unit = Unit(u.base, QString::fromLatin1(u.symbol), u.exponent);
            return true;
        }
    }
    return false;
}

bool parseQuantity(const QString &text, BaseUnit base, const Unit &defaultUnit, qint64 *thousandths,
                   bool allowNegative)
{
    const QString s = text.normalized(QString::NormalizationForm_KC).trimmed();

    // The number is everything up to the last digit or point; the unit, if any, follows it.
    int end = s.size();
    while (end > 0 && !(s.at(end - 1).isDigit() || s.at(end - 1) == QLatin1Char('.')))
        --end;
    const QString number = s.left(end);
    const QString unitText = s.mid(end).trimmed();

    Unit unit = defaultUnit;
    if (!unitText.isEmpty() && !findUnit(base, unitText, &unit))
        return false;
    if (unit.base != base)
        return false;

    qint64 value = 0;
    if (!parseScaled(number, unitScale(unit), &value))
        return false;
    if (value < 0 && !allowNegative)
        return false;
    *thousandths = value;
    return true;
}

QString formatQuantity(qint64 thousandths, const Unit &unit, bool withSymbol)
{
    QString text = formatScaled(thousandths, unitScale(unit), 0, true);
    if (withSymbol) {
        text += QLatin1Char(' ');
        text += unit.symbol;
    }
    return text;
}

} // namespace rm
