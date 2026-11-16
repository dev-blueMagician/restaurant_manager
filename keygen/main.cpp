#include "keygenwindow.h"

#include <QApplication>
#include <QSettings>

int main(int argc, char *argv[])
{
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("RestaurantManagerVendor"));
    QApplication::setApplicationName(QStringLiteral("RMKeygen"));

    // Only the key file's location is remembered, never the passphrase.
    QSettings settings;
    rm::KeygenWindow window(settings.value(QStringLiteral("keyFile")).toString());
    QObject::connect(&window, &rm::KeygenWindow::keyFilePathChanged,
                     [&settings](const QString &path) { settings.setValue(QStringLiteral("keyFile"), path); });
    window.show();
    return app.exec();
}
