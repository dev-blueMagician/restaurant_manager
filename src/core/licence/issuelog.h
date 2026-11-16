#ifndef RM_ISSUELOG_H
#define RM_ISSUELOG_H

#include <QDateTime>
#include <QString>

namespace rm {
namespace licence {

// The key generator's log of every key and code it issued (FR-L5): a CSV file kept beside the private key file
// and never committed. It records the date, kind, machine code and the vendor's note, not the key itself.
//
// Appends one line, creating the file with a header (and a UTF-8 byte order mark, so Excel reads names in any
// language) if it doesn't exist. Throws Error.
void appendIssueLog(const QString &path, const QDateTime &when, const QString &kind, const QString &machineCode,
                    const QString &note);

const char kIssueLogFileName[] = "issued_keys.csv";

} // namespace licence
} // namespace rm

#endif
