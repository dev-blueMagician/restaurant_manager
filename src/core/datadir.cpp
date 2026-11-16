#include "datadir.h"

#include <QDir>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace rm {

QString defaultDataDirectory()
{
    // QProcessEnvironment reads the environment as Unicode, so folder names in any language work.
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    const QString overridden = env.value(QStringLiteral("RESTAURANT_DATA_DIR")).trimmed();
    if (!overridden.isEmpty())
        return QDir::cleanPath(QDir::fromNativeSeparators(overridden));

    QString base = env.value(QStringLiteral("APPDATA")).trimmed();
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir::cleanPath(QDir::fromNativeSeparators(base) + QStringLiteral("/RestaurantManager"));
}

} // namespace rm
