#include "keygenwindow.h"
#include "texts.h"

#include <QApplication>
#include <QDir>
#include <QSettings>

int main(int argc, char *argv[])
{
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("RestaurantManagerVendor"));
    QApplication::setApplicationName(QStringLiteral("RMKeygen"));
    // FR-T1: the texts, built in, with any corrections in a texts folder beside the program.
    rm::texts::load(rm::texts::languageFromEnvironment(),
                    QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("texts")));

    // Only the key file's location is remembered, never the passphrase.
    QSettings settings;
    rm::KeygenWindow window(settings.value(QStringLiteral("keyFile")).toString());
    QObject::connect(&window, &rm::KeygenWindow::keyFilePathChanged,
                     [&settings](const QString &path) { settings.setValue(QStringLiteral("keyFile"), path); });
    window.show();
    return app.exec();
}
