#include "application.h"
#include "texts.h"

#include "uihelpers.h"

#include <QMetaObject>
#include <QtDebug>

#include <exception>

namespace rm {

Application::Application(int &argc, char **argv)
    : QApplication(argc, argv)
{
    setApplicationName(QStringLiteral("RestaurantManager"));
    setApplicationDisplayName(T("application.restaurant_manager"));
    setApplicationVersion(QStringLiteral("1.0.0"));
}

bool Application::notify(QObject *receiver, QEvent *event)
{
    try {
        return QApplication::notify(receiver, event);
    } catch (const std::exception &e) {
        qCritical() << "Unexpected error:" << e.what();
        QMetaObject::invokeMethod(this, "showUnexpectedError", Qt::QueuedConnection,
                                  Q_ARG(QString, QString::fromUtf8(e.what())));
    } catch (...) {
        qCritical() << "Unexpected error of unknown type";
        QMetaObject::invokeMethod(this, "showUnexpectedError", Qt::QueuedConnection, Q_ARG(QString, QString()));
    }
    return false;
}

void Application::showUnexpectedError(const QString &message)
{
    QString text = T("application.something_went_wrong_and_last");
    if (!message.isEmpty())
        text += QStringLiteral("\n\n") + message;
    ui::showError(activeWindow(), text);
}

} // namespace rm
