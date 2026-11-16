#include "application.h"
#include "startup.h"

int main(int argc, char *argv[])
{
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    rm::Application app(argc, argv);
    return rm::runApplication(app);
}
