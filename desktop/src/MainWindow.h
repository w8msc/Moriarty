#pragma once

#include "Macros.h"
#include "SerialPort.h"
#include "WinKeyer.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QPointer>
#include <array>

class AppSettings;
class MacroEditor;
class SendButton;
class SettingsDialog;
class QAction;
class QButtonGroup;
class QLabel;
class QLineEdit;
class QMessageBox;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(AppSettings &settings, WinKeyer &keyer, QWidget *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void buildMenus();
    QWidget *buildContent();
    void connectOrDisconnect();
    void connectKeyer();
    void showState();
    void showMacros();
    void useMacro(int index);
    void editMacro(int index);
    /// Returns false if nothing was sent.
    bool submit(const QString &text);
    void sendClicked();
    void showSettings();
    void showAbout();
    qint64 now() const { return clock.elapsed(); }

    AppSettings &settings;
    WinKeyer &keyer;
    TapGuard guard;
    bool wasConnected = false;
    QElapsedTimer clock;

    QAction *connectAction;
    QLabel *statusDot;
    QLabel *statusText;
    QPushButton *connectButton;
    QSpinBox *speed;
    QButtonGroup *radio;
    QSpinBox *qsoNumber;
    QList<QWidget *> needsConnection;
    QPlainTextEdit *sent;
    QList<QPushButton *> macroButtons;
    QLineEdit *input;
    SendButton *sendButton;
    QLabel *dropped;
    QPointer<SettingsDialog> settingsDialog;
    std::array<QPointer<MacroEditor>, 10> macroEditors;
    QPointer<QMessageBox> errorBox;
    QPointer<QMessageBox> aboutBox;
};
