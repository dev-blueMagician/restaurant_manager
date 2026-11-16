#include "pickers.h"

#include "currencies.h"
#include "decimal.h"
#include "ingredients.h"
#include "suppliers.h"
#include "uihelpers.h"

#include <QCoreApplication>
#include <QComboBox>
#include <QSignalBlocker>

namespace rm {
namespace ui {

void fillCurrencies(QComboBox *combo, CurrencyService &currencies, const QString &select)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    for (const CurrencyInfo &info : currencies.list(true)) {
        if (info.active || info.currency.code == select)
            combo->addItem(QStringLiteral("%1 - %2").arg(info.currency.code, info.currency.name), info.currency.code);
    }
    selectData(combo, select);
}

void fillSuppliers(QComboBox *combo, SupplierService &suppliers, qint64 select, const QString &noneText)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    if (!noneText.isEmpty())
        combo->addItem(noneText, qint64(0));
    for (const Supplier &s : suppliers.list(true)) {
        if (s.active)
            combo->addItem(s.name, s.id);
        else if (s.id == select)
            combo->addItem(QCoreApplication::translate("Pickers", "%1 (inactive)").arg(s.name), s.id);
    }
    selectData(combo, select);
}

void fillIngredients(QComboBox *combo, IngredientService &ingredients, qint64 select, const QString &noneText)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    if (!noneText.isEmpty())
        combo->addItem(noneText, qint64(0));
    IngredientFilter all;
    all.includeInactive = true;
    for (const Ingredient &i : ingredients.list(all)) {
        if (i.active)
            combo->addItem(i.name, i.id);
        else if (i.id == select)
            combo->addItem(QCoreApplication::translate("Pickers", "%1 (inactive)").arg(i.name), i.id);
    }
    selectData(combo, select);
}

QString moneyPair(const Currency &currency, qint64 amount, const Currency &home, qint64 homeAmount)
{
    if (currency.code == home.code)
        return money(home, homeAmount);
    return formatMoney(amount, currency, MoneyLabel::Code) + QStringLiteral(" | ") + money(home, homeAmount);
}

QString percentText(qint64 basisPoints)
{
    const QString number = formatScaled(basisPoints, 2, 2, true);
    return (basisPoints > 0 ? QStringLiteral("+") : QString()) + number + QLatin1Char('%');
}

} // namespace ui
} // namespace rm
