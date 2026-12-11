#include "chartview.h"
#include "theme.h"
#include "texts.h"

#include "decimal.h"

#include <QCoreApplication>
#include <QFontMetrics>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace rm {

namespace {

// The series take the theme's chart colours in turn (theme.json, "chart").

// A "nice" step for about `ticks` gridlines over the range: 1, 2 or 5 times a power of 10.
qint64 niceStep(qint64 range, int ticks)
{
    if (range <= 0)
        return 1;
    const qint64 rough = qMax<qint64>(1, range / ticks);
    qint64 power = 1;
    while (power <= rough / 10)
        power *= 10;
    for (qint64 factor : { 1, 2, 5, 10 }) {
        if (power * factor >= rough)
            return power * factor;
    }
    return power * 10;
}

QString axisLabel(qint64 value, const ReportChart &chart)
{
    // Whole units on the axis are enough to read the chart.
    const qint64 whole = value / powerOf10(chart.decimals);
    QString text = formatScaled(whole, 0, 0);
    if (chart.unit == QLatin1String("%"))
        return text + QLatin1Char('%');
    // A Chinese symbol, such as 元, follows the amount, as formatMoney() writes it.
    if (!chart.unit.isEmpty() && chart.unit.at(0).unicode() >= 0x2E80)
        return text + chart.unit;
    return chart.unit.isEmpty() ? text : chart.unit + QLatin1Char(' ') + text;
}

} // namespace

void paintChart(QPainter *p, const QRect &area, const ReportChart &chart, const QColor &text, const QColor &grid,
                const QColor &background)
{
    p->save();
    p->fillRect(area, background);
    p->setRenderHint(QPainter::Antialiasing, true);
    const QFontMetrics fm = p->fontMetrics();
    const int line = fm.height();
    if (chart.isEmpty()) {
        p->setPen(text);
        p->drawText(area, Qt::AlignCenter, T("chartview.nothing_to_chart_in_this"));
        p->restore();
        return;
    }

    // The range of the values, always including 0.
    qint64 low = 0, high = 0;
    for (const QList<qint64> &values : chart.series) {
        for (qint64 v : values) {
            if (v == ReportChart::kNoValue)
                continue;
            low = qMin(low, v);
            high = qMax(high, v);
        }
    }
    if (high == low)
        high = low + powerOf10(chart.decimals);
    const qint64 step = niceStep(high - low, 5);
    const qint64 axisLow = low < 0 ? -((-low + step - 1) / step) * step : 0;
    const qint64 axisHigh = ((high + step - 1) / step) * step;

    int labelWidth = 0;
    for (qint64 v = axisLow; v <= axisHigh; v += step)
        labelWidth = qMax(labelWidth, fm.width(axisLabel(v, chart)));
    const bool legend = chart.seriesNames.size() > 1;
    QRect plot = area.adjusted(labelWidth + 12, line + 8 + (legend ? line + 4 : 0), -12, -(line * 2 + 6));
    if (plot.width() < 40 || plot.height() < 40) {
        p->restore();
        return;
    }

    // Title and legend.
    p->setPen(text);
    const QFont original = p->font();
    QFont bold = original;
    bold.setBold(true);
    p->setFont(bold);
    p->drawText(QRect(area.left() + 4, area.top() + 2, area.width() - 8, line), Qt::AlignLeft | Qt::AlignVCenter,
                chart.title);
    p->setFont(original);
    if (legend) {
        int x = area.left() + 4;
        const int y = area.top() + line + 6;
        for (int i = 0; i < chart.seriesNames.size(); ++i) {
            const QColor color = ui::chartColor(i);
            p->fillRect(QRect(x, y + line / 4, line / 2, line / 2), color);
            x += line / 2 + 4;
            const QString name = fm.elidedText(chart.seriesNames.at(i), Qt::ElideRight, 160);
            p->drawText(QRect(x, y, fm.width(name) + 2, line), Qt::AlignLeft | Qt::AlignVCenter, name);
            x += fm.width(name) + 16;
        }
    }

    auto yFor = [&](qint64 v) {
        return plot.bottom() - double(v - axisLow) * plot.height() / double(axisHigh - axisLow);
    };

    // Gridlines and the value axis.
    for (qint64 v = axisLow; v <= axisHigh; v += step) {
        const double y = yFor(v);
        p->setPen(QPen(v == 0 ? text : grid, 1));
        p->drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p->setPen(text);
        p->drawText(QRectF(area.left(), y - line / 2.0, labelWidth + 6, line), Qt::AlignRight | Qt::AlignVCenter,
                    axisLabel(v, chart));
    }

    const int n = chart.labels.size();
    const double slot = double(plot.width()) / n;
    // Labels along the bottom; with many, only some.
    int widest = 1;
    for (const QString &label : chart.labels)
        widest = qMax(widest, qMin(fm.width(label), 120));
    const int every = qMax(1, int((widest + 8) / qMax(1.0, slot)) + 1);
    p->setPen(text);
    for (int i = 0; i < n; i += every) {
        const QRectF box(plot.left() + slot * i - slot * (every - 1) / 2.0, plot.bottom() + 4, slot * every, line);
        p->drawText(box, Qt::AlignHCenter | Qt::AlignTop, fm.elidedText(chart.labels.at(i), Qt::ElideRight, int(box.width())));
    }

    const int seriesCount = qMax(1, chart.series.size());
    if (chart.kind == ReportChart::Bars) {
        const double groupWidth = slot * 0.75;
        const double barWidth = groupWidth / seriesCount;
        for (int s = 0; s < chart.series.size(); ++s) {
            const QColor color = ui::chartColor(s);
            for (int i = 0; i < n && i < chart.series.at(s).size(); ++i) {
                const qint64 v = chart.series.at(s).at(i);
                if (v == ReportChart::kNoValue)
                    continue;
                const double x = plot.left() + slot * i + (slot - groupWidth) / 2 + barWidth * s;
                const double y0 = yFor(0), y1 = yFor(v);
                p->fillRect(QRectF(x, qMin(y0, y1), qMax(1.0, barWidth - 1), qAbs(y1 - y0)), color);
            }
        }
    } else {
        for (int s = 0; s < chart.series.size(); ++s) {
            const QColor color = ui::chartColor(s);
            p->setPen(QPen(color, 2));
            QPainterPath path;
            bool drawing = false;
            for (int i = 0; i < n && i < chart.series.at(s).size(); ++i) {
                const qint64 v = chart.series.at(s).at(i);
                if (v == ReportChart::kNoValue) {
                    drawing = false;
                    continue;
                }
                const QPointF point(plot.left() + slot * (i + 0.5), yFor(v));
                if (drawing)
                    path.lineTo(point);
                else
                    path.moveTo(point);
                drawing = true;
                p->setBrush(color);
                p->drawEllipse(point, 3, 3);
                p->setBrush(Qt::NoBrush);
            }
            p->drawPath(path);
        }
    }
    p->restore();
}

QImage renderChart(const ReportChart &chart, const QSize &size)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    QFont font = painter.font();
    font.setPixelSize(qMax(12, size.height() / 24));
    painter.setFont(font);
    paintChart(&painter, image.rect(), chart, Qt::black, QColor(220, 220, 220), Qt::white);
    return image;
}

ChartView::ChartView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("chart"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void ChartView::setChart(const ReportChart &chart)
{
    m_chart = chart;
    update();
}

QSize ChartView::sizeHint() const
{
    return QSize(600, 240);
}

QSize ChartView::minimumSizeHint() const
{
    return QSize(200, 160);
}

void ChartView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    paintChart(&painter, rect(), m_chart, palette().color(QPalette::WindowText), palette().color(QPalette::Midlight),
               palette().color(QPalette::Base));
}

} // namespace rm
