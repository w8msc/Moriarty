#pragma once

#include "Macros.h"
#include "SerialPort.h"
#include "WinKeyer.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>
#include <array>
#include <optional>

class AppSettings;
class MacroEditor;
class SendButton;
class SettingsDialog;
class StatusLight;
class QAction;
class QButtonGroup;
class QCheckBox;
class QComboBox;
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
    MacroValues macroValues() const;
    void useMacro(int index);
    void editMacro(int index);
    /// Returns false if nothing was sent.
    bool submit(const QString &text);
    void sendClicked();
    void clearQso();
    void logQso();
    void showProblem(const QString &title, const QString &text);
    void showSettings();
    void showCutNumbers();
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
    StatusLight *sendingLight;
    StatusLight *paddleLight;
    StatusLight *waitingLight;
    QTimer paddleHold;
    QPushButton *connectButton;
    QSpinBox *speed;
    QCheckBox *useKnob;
    QLabel *knobText;
    QButtonGroup *radio;
    QSpinBox *qsoNumber;
    QList<QWidget *> needsConnection;
    QPlainTextEdit *sent;
    QLineEdit *station;
    QLineEdit *name;
    QPushButton *clearText;
    QPushButton *clearContact;
    QComboBox *band;
    QLineEdit *rstSent;
    QLineEdit *rstReceived;
    QLineEdit *exchange;
    QPushButton *logButton;
    /// The QSO number last sent to this station, if any.
    std::optional<int> numberSent;
    /// Logging has already moved on to the next number, so <NEXT> mustn't as well.
    bool countedByLog = false;
    QList<QPushButton *> macroButtons;
    QLineEdit *input;
    SendButton *sendButton;
    QLabel *dropped;
    QPointer<SettingsDialog> settingsDialog;
    std::array<QPointer<MacroEditor>, 10> macroEditors;
    QPointer<QMessageBox> errorBox;
    QPointer<QMessageBox> aboutBox;
    QPointer<QMessageBox> cutNumbersBox;
};
