#ifndef RM_PICKERS_H
#define RM_PICKERS_H

#include <QString>

class QComboBox;

namespace rm {

class CurrencyService;
class IngredientService;
class SupplierService;
struct Currency;

namespace ui {

// Fills a combo with the active currencies (data: the code), keeping `select` even if it has been deactivated.
void fillCurrencies(QComboBox *combo, CurrencyService &currencies, const QString &select);

// Fills a combo with the active suppliers (data: the id). With a noneText, a first item with id 0 is added. The
// selected supplier is kept even if it has been deactivated.
void fillSuppliers(QComboBox *combo, SupplierService &suppliers, qint64 select, const QString &noneText = QString());

// Fills a combo with the active ingredients (data: the id), keeping `select` even if it has been deactivated.
void fillIngredients(QComboBox *combo, IngredientService &ingredients, qint64 select,
                     const QString &noneText = QString());

// FR-C5: "USD 120.00 | NT$ 3,894", or just "NT$ 3,894" when the amount is in the home currency.
QString moneyPair(const Currency &currency, qint64 amount, const Currency &home, qint64 homeAmount);

// "+10.00%" from basis points.
QString percentText(qint64 basisPoints);

} // namespace ui
} // namespace rm

#endif
