#include "AppSettings.h"
#include "MainWindow.h"
#include "SerialPort.h"
#include "WinKeyer.h"

#include <QApplication>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("W8MSC"));
    QApplication::setApplicationName(QStringLiteral("Moriarty"));
    QApplication::setApplicationVersion(QStringLiteral(MORIARTY_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("com.w8msc.moriarty"));

    AppSettings settings;
    QtScheduler scheduler;
    WinKeyer keyer(scheduler);
    // Clear the keyer's buffer, release the key and return it to standalone mode.
    QObject::connect(&app, &QApplication::aboutToQuit, &keyer, &WinKeyer::disconnect);

    MainWindow window(settings, keyer);
    window.show();
    return app.exec();
}
