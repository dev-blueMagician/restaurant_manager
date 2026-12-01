#ifndef RM_REPORTVIEW_H
#define RM_REPORTVIEW_H

#include "reports.h"

#include <QString>

class QVBoxLayout;
class QWidget;

namespace rm {
namespace ui {

// Shows a report's sections as tables in a layout, replacing what was there. Tables are named section0,
// section1, ...
void showReportSections(QVBoxLayout *layout, const Report &report);

// A file name for the report, without the extension: its title and subtitle.
QString reportFileStem(const Report &report);

// CSV for a spreadsheet, in UTF-8 with a byte order mark.
bool writeReportCsv(const Report &report, const QString &path, QString *error);
// A4, landscape when a table has many columns.
bool writeReportPdf(const Report &report, const QString &restaurantName, const QString &path, QString *error);
// Asks for a printer, then prints.
void printReport(const Report &report, const QString &restaurantName, QWidget *parent);

} // namespace ui
} // namespace rm

#endif
