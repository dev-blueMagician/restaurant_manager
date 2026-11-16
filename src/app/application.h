#ifndef RM_APPLICATION_H
#define RM_APPLICATION_H

#include <QApplication>

namespace rm {

// The QApplication for RestaurantManager.exe. It catches any error that escapes a screen, logs it and tells the
// manager, instead of letting the program end.
class Application : public QApplication
{
    Q_OBJECT

public:
    Application(int &argc, char **argv);

    bool notify(QObject *receiver, QEvent *event) override;

private slots:
    void showUnexpectedError(const QString &message);
};

} // namespace rm

#endif
