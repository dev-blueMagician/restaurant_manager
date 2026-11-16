#ifndef RM_CHARTVIEW_H
#define RM_CHARTVIEW_H

#include "reports.h"

#include <QImage>
#include <QWidget>

class QPainter;

namespace rm {

// Draws a report's bar or line chart with QPainter (section 13: no Qt Charts).
void paintChart(QPainter *painter, const QRect &area, const ReportChart &chart, const QColor &text,
                const QColor &grid, const QColor &background);

// The chart as an image, for PDF and printing.
QImage renderChart(const ReportChart &chart, const QSize &size);

class ChartView : public QWidget
{
    Q_OBJECT

public:
    explicit ChartView(QWidget *parent = nullptr);

    void setChart(const ReportChart &chart);
    const ReportChart &chart() const { return m_chart; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    ReportChart m_chart;
};

} // namespace rm

#endif
