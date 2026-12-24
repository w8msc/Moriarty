#include "AppSettings.h"
#include "MainWindow.h"
#include "SerialPort.h"
#include "WinKeyer.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("W8MSC"));
    QApplication::setApplicationName(QStringLiteral("Moriarty"));
    QApplication::setApplicationVersion(QStringLiteral(MORIARTY_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("com.w8msc.moriarty"));

#ifndef Q_OS_MACOS  // the Mac takes it from the bundle, in sharper sizes
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/moriarty.png")));
#endif

    AppSettings settings;
    QtScheduler scheduler;
    WinKeyer keyer(scheduler);
    // Clear the keyer's buffer, release the key and return it to standalone mode.
    QObject::connect(&app, &QApplication::aboutToQuit, &keyer, &WinKeyer::disconnect);

    MainWindow window(settings, keyer);
    window.show();
    return app.exec();
}
