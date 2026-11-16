#include "licence/issuelog.h"

#include "csv.h"
#include "error.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>

namespace rm {
namespace licence {

void appendIssueLog(const QString &path, const QDateTime &when, const QString &kind, const QString &machineCode,
                    const QString &note)
{
    QFile file(path);
    const bool isNew = !file.exists() || file.size() == 0;
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
        throw Error(QCoreApplication::translate("IssueLog", "The log %1 can't be written: %2")
                        .arg(QDir::toNativeSeparators(path), file.errorString()));

    QByteArray out;
    if (isNew) {
        out += "\xEF\xBB\xBF";
        out += csvLine(QStringList() << QStringLiteral("issued_at") << QStringLiteral("kind")
                                     << QStringLiteral("machine_code") << QStringLiteral("note"))
                   .toUtf8();
    }
    out += csvLine(QStringList() << csvField(when.toString(Qt::ISODate), false) << csvField(kind)
                                 << csvField(machineCode) << csvField(note.simplified()))
               .toUtf8();
    if (file.write(out) != out.size() || !file.flush())
        throw Error(QCoreApplication::translate("IssueLog", "The log %1 can't be written: %2")
                        .arg(QDir::toNativeSeparators(path), file.errorString()));
}

} // namespace licence
} // namespace rm
