#ifndef RM_CSV_H
#define RM_CSV_H

#include <QString>
#include <QStringList>

namespace rm {

// Quotes one CSV field when needed. Text that a spreadsheet would run as a formula (starting with =, +, -, @
// or a tab) gets a leading apostrophe, unless isText is false, which is for numbers the app formatted itself.
QString csvField(const QString &value, bool isText = true);

// Joins already-quoted fields into one line ending in CRLF.
QString csvLine(const QStringList &quotedFields);

} // namespace rm

#endif
