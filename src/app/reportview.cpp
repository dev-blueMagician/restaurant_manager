#include "reportview.h"
#include "texts.h"

#include "chartview.h"
#include "theme.h"
#include "uihelpers.h"

#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLayoutItem>
#include <QPdfWriter>
#include <QPrintDialog>
#include <QPrinter>
#include <QRegExp>
#include <QStandardItemModel>
#include <QTableView>
#include <QTextDocument>
#include <QUrl>
#include <QVBoxLayout>

namespace rm {
namespace ui {

namespace {

const QSize kChartImageSize(1600, 600);

// The report as HTML, with its chart added to the document as an image.
void prepareDocument(const Report &report, const QString &restaurantName, QTextDocument *document)
{
    const bool hasChart = !report.chart.isEmpty();
    QString html = reportHtml(report, restaurantName, hasChart ? QStringLiteral("chart") : QString());
    if (hasChart) {
        document->addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("chart")),
                              renderChart(report.chart, kChartImageSize));
        // Shown at a readable size on the page whatever the image's own size.
        html.replace(QStringLiteral("<img src=\"chart\">"), QStringLiteral("<img src=\"chart\" width=\"640\" height=\"240\">"));
    }
    document->setHtml(html);
}

} // namespace

void showReportSections(QVBoxLayout *layout, const Report &report)
{
    while (QLayoutItem *item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    int index = 0;
    for (const ReportSection &section : report.sections) {
        if (!section.title.isEmpty())
            layout->addWidget(titleLabel(section.title));
        QTableView *table = tableView();
        table->setObjectName(QStringLiteral("section%1").arg(index++));
        QStandardItemModel *model = new QStandardItemModel(table);
        model->setHorizontalHeaderLabels(section.columns);
        for (int r = 0; r < section.rows.size(); ++r) {
            QList<QStandardItem *> cells;
            const QStringList &row = section.rows.at(r);
            for (int c = 0; c < row.size(); ++c) {
                QStandardItem *item = cell(row.at(c), c < section.numeric.size() && section.numeric.at(c));
                if (section.boldRows.contains(r))
                    item->setFont(themeFont(FontStyle::Heading, FontSize::Normal));
                cells << item;
            }
            model->appendRow(cells);
        }
        table->setModel(model);
        table->resizeColumnsToContents();
        const int rows = qMin(section.rows.size(), 18);
        table->setMinimumHeight(table->horizontalHeader()->height() + (rows + 1) * table->verticalHeader()->defaultSectionSize() + 4);
        layout->addWidget(table);
    }
    layout->addStretch(1);
}

QString reportFileStem(const Report &report)
{
    QString name = report.title + QLatin1Char(' ') + report.subtitle;
    name.replace(QRegExp(QStringLiteral("[^A-Za-z0-9 _.-]")), QStringLiteral(" "));
    return name.simplified();
}

bool writeReportCsv(const Report &report, const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = file.errorString();
        return false;
    }
    file.write("\xEF\xBB\xBF"); // so spreadsheet programs read the file as UTF-8
    file.write(reportCsv(report).toUtf8());
    if (!file.flush()) {
        *error = file.errorString();
        return false;
    }
    return true;
}

bool writeReportPdf(const Report &report, const QString &restaurantName, const QString &path, QString *error)
{
    QTextDocument document;
    prepareDocument(report, restaurantName, &document);
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageOrientation(report.sections.isEmpty() || report.sections.first().columns.size() <= 7
                                  ? QPageLayout::Portrait
                                  : QPageLayout::Landscape);
    writer.setResolution(300);
    writer.setTitle(report.title);
    document.print(&writer);
    QFileInfo written(path);
    if (!written.exists() || written.size() == 0) {
        *error = T("reportspage.file_couldn_t_be_written");
        return false;
    }
    return true;
}

void printReport(const Report &report, const QString &restaurantName, QWidget *parent)
{
    QTextDocument document;
    prepareDocument(report, restaurantName, &document);
    QPrinter printer;
    printer.setDocName(report.title);
    QPrintDialog dialog(&printer, parent);
    if (dialog.exec() != QDialog::Accepted)
        return;
    document.print(&printer);
}

} // namespace ui
} // namespace rm
