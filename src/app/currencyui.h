#ifndef RM_CURRENCYUI_H
#define RM_CURRENCYUI_H

#include <QColor>
#include <QString>

class QAbstractItemView;
class QAbstractButton;
class QLabel;
class QWidget;

namespace rm {

class CurrencyService;

namespace ui {

// The three currencies in colour (2026-12-10): the home currency (内货) in blue, the second (外货1) in red and the
// third (外货2) in green. The colours are currencyA, currencyB and currencyC in theme.json.

// The colour of the currency at that place: 0 home, 1 second, 2 third.
QColor currencyColor(int place);

// A label for a currency's name, in its colour (style.qss, property "currency").
QLabel *currencyLabel(int place, const QString &text = QString(), QWidget *parent = nullptr);
// Gives a widget, such as a button, its currency's colour.
void setCurrencyPlace(QWidget *widget, int place);

// Which currency an amount is in, from its symbol or code ("450元", "$ 5.00", "RMB 35.00", "TWD 450"), or -1.
int moneyPlace(const QString &amount, const CurrencyService &currencies);

// Shows amounts such as "450元 | $ 5.00 | RMB 35.00" with each in its currency's colour, side by side or, when
// stacked, one under another. The text is escaped, so it is never read as formatting (NFR-6); moneyText() gives it
// back as it was.
void setMoneyText(QLabel *label, const QString &text, const CurrencyService &currencies, bool stacked = false);
QString moneyText(const QLabel *label);

// Draws the amounts in a table's cells in their currencies' colours. Other cells are drawn as usual.
void colorMoney(QAbstractItemView *view, const CurrencyService &currencies);

} // namespace ui
} // namespace rm

#endif
