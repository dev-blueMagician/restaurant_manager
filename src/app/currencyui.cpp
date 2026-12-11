#include "currencyui.h"

#include "currencies.h"
#include "theme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QLabel>
#include <QPainter>
#include <QStyledItemDelegate>

namespace rm {
namespace ui {

namespace {

const char kPlainMoney[] = "plainMoney";

QString placeName(int place)
{
    static const char *const names[3] = { "a", "b", "c" };
    return place >= 0 && place < 3 ? QLatin1String(names[place]) : QString();
}

QString separator()
{
    return QStringLiteral(" | ");
}

// The amounts of a text such as "450元 | $ 5.00", with their currencies; false if none of it is money.
bool splitMoney(const QString &text, const CurrencyService &currencies, QStringList *parts, QList<int> *places)
{
    if (text.isEmpty())
        return false;
    *parts = text.split(separator());
    places->clear();
    bool any = false;
    for (const QString &part : *parts) {
        const int place = moneyPlace(part, currencies);
        *places << place;
        any = any || place >= 0;
    }
    return any;
}

// Draws the amounts of a cell in their currencies' colours.
class MoneyDelegate : public QStyledItemDelegate
{
public:
    MoneyDelegate(const CurrencyService &currencies, QObject *parent)
        : QStyledItemDelegate(parent)
        , m_currencies(currencies)
    {
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStringList parts;
        QList<int> places;
        // A cell with its own colour, such as a cancelled bill's, keeps it.
        if (index.data(Qt::ForegroundRole).isValid()
            || !splitMoney(index.data(Qt::DisplayRole).toString(), m_currencies, &parts, &places)) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const QWidget *widget = opt.widget;
        QStyle *style = widget ? widget->style() : QApplication::style();
        opt.text.clear();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

        QRect rect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, widget);
        const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, widget) + 1;
        rect.adjust(margin, 0, -margin, 0);
        const QFontMetrics metrics(opt.font);
        int width = 0;
        for (int i = 0; i < parts.size(); ++i)
            width += metrics.width(parts.at(i)) + (i > 0 ? metrics.width(separator()) : 0);
        int x = rect.left();
        if (opt.displayAlignment & Qt::AlignRight)
            x = qMax(rect.left(), rect.right() + 1 - width);
        else if (opt.displayAlignment & Qt::AlignHCenter)
            x = qMax(rect.left(), rect.left() + (rect.width() - width) / 2);
        const bool selected = opt.state & QStyle::State_Selected;
        const QColor plain = opt.palette.color(QPalette::Normal, selected ? QPalette::HighlightedText : QPalette::Text);

        painter->save();
        painter->setClipRect(rect);
        painter->setFont(opt.font);
        auto draw = [&](const QString &piece, const QColor &color) {
            const int w = metrics.width(piece);
            painter->setPen(color);
            painter->drawText(QRect(x, rect.top(), w, rect.height()), Qt::AlignLeft | Qt::AlignVCenter, piece);
            x += w;
        };
        for (int i = 0; i < parts.size(); ++i) {
            if (i > 0)
                draw(separator(), themeColor(QStringLiteral("muted")));
            draw(parts.at(i), places.at(i) >= 0 ? currencyColor(places.at(i)) : plain);
        }
        painter->restore();
    }

private:
    const CurrencyService &m_currencies;
};

} // namespace

QColor currencyColor(int place)
{
    static const char *const names[3] = { "currencyA", "currencyB", "currencyC" };
    return place >= 0 && place < 3 ? themeColor(QLatin1String(names[place])) : themeColor(QStringLiteral("text"));
}

QLabel *currencyLabel(int place, const QString &text, QWidget *parent)
{
    QLabel *label = new QLabel(parent);
    label->setTextFormat(Qt::PlainText);
    label->setText(text);
    label->setProperty("currency", placeName(place));
    return label;
}

void setCurrencyPlace(QWidget *widget, int place)
{
    if (widget->property("currency").toString() == placeName(place))
        return;
    widget->setProperty("currency", placeName(place));
    repolish(widget);
}

int moneyPlace(const QString &amount, const CurrencyService &currencies)
{
    const QString text = amount.trimmed();
    if (text.isEmpty())
        return -1;
    for (int place = 0; place < 3; ++place) {
        const Currency c = currencies.atPlace(place);
        if (!c.isValid())
            continue;
        const QString marks[2] = { c.symbol, c.code };
        for (const QString &mark : marks) {
            if (mark.isEmpty())
                continue;
            if (text.startsWith(mark + QLatin1Char(' ')) || text.startsWith(QLatin1Char('-') + mark + QLatin1Char(' '))
                || (text.endsWith(mark) && text.size() > mark.size() && text.at(0).isDigit())
                || (text.endsWith(mark) && text.size() > mark.size() + 1 && text.at(0) == QLatin1Char('-')))
                return place;
        }
    }
    return -1;
}

void setMoneyText(QLabel *label, const QString &text, const CurrencyService &currencies, bool stacked)
{
    label->setProperty(kPlainMoney, text);
    QStringList parts;
    QList<int> places;
    if (!splitMoney(text, currencies, &parts, &places)) {
        label->setTextFormat(Qt::PlainText);
        label->setText(text);
        return;
    }
    QStringList html;
    for (int i = 0; i < parts.size(); ++i) {
        const QString escaped = parts.at(i).toHtmlEscaped();
        html << (places.at(i) >= 0
                     ? QStringLiteral("<span style=\"color:%1\">%2</span>").arg(currencyColor(places.at(i)).name(), escaped)
                     : escaped);
    }
    label->setTextFormat(Qt::RichText);
    label->setText(stacked ? html.join(QStringLiteral("<br>"))
                           : html.join(QStringLiteral("<span style=\"color:%1\"> | </span>")
                                           .arg(themeColor(QStringLiteral("muted")).name())));
}

QString moneyText(const QLabel *label)
{
    const QVariant plain = label->property(kPlainMoney);
    return plain.isValid() ? plain.toString() : label->text();
}

void colorMoney(QAbstractItemView *view, const CurrencyService &currencies)
{
    view->setItemDelegate(new MoneyDelegate(currencies, view));
}

} // namespace ui
} // namespace rm
