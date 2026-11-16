#ifndef RM_UNITS_H
#define RM_UNITS_H

#include <QList>
#include <QString>
#include <QtGlobal>

// Units and quantities (section 5, NFR-3). Each ingredient has one base unit, and quantities are whole
// thousandths of it: 1.5 kg of flour is 1,500,000 thousandths of a gram.

namespace rm {

enum class BaseUnit { Gram = 0, Millilitre = 1, Piece = 2 };

// Quantities are whole thousandths of a base unit.
const int kQuantityScale = 3;

struct Unit
{
    BaseUnit base;
    QString symbol; // "g", "kg", "ml", "L", "pcs"
    int exponent;   // the unit is 10^exponent base units: kg is 3

    Unit()
        : base(BaseUnit::Gram)
        , exponent(0)
    {
    }
    Unit(BaseUnit base, const QString &symbol, int exponent)
        : base(base)
        , symbol(symbol)
        , exponent(exponent)
    {
    }
};

// The units a quantity of this base unit can be typed in, base unit first.
QList<Unit> unitsFor(BaseUnit base);
Unit baseUnit(BaseUnit base);

// Finds a unit by its symbol or name ("kg", "kilos", "L", "litre", "pcs"), ignoring case. Returns false if it
// isn't a unit of this base unit.
bool findUnit(BaseUnit base, const QString &name, Unit *unit);

// Parses a typed quantity such as "1.5 kg" or "250" (in defaultUnit) into thousandths of the base unit.
// Returns false if it isn't a number, the unit doesn't fit the base unit, it is more precise than a thousandth
// of the base unit, or it is negative and allowNegative is false.
bool parseQuantity(const QString &text, BaseUnit base, const Unit &defaultUnit, qint64 *thousandths,
                   bool allowNegative = false);

// Formats a quantity in the given unit, exactly: 1,500,000 in kg is "1.5 kg".
QString formatQuantity(qint64 thousandths, const Unit &unit, bool withSymbol = true);

} // namespace rm

#endif
