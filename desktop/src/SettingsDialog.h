#pragma once

#include <QDialog>

class AppSettings;
class WinKeyer;
class QButtonGroup;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QWidget;

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    SettingsDialog(AppSettings &settings, WinKeyer &keyer, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    QWidget *generalTab();
    QWidget *macrosTab();
    void refreshPorts();
    void followKeyer();
    void showMacros();
    void showKnob();

    AppSettings &settings;
    WinKeyer &keyer;
    QLineEdit *call;
    QLineEdit *grid;
    QLabel *callProblem;
    QLabel *gridProblem;
    QLabel *lockedNote;
    QComboBox *port;
    QPushButton *lookAgain;
    QButtonGroup *stopBits;
    QSpinBox *knobLowest;
    QSpinBox *knobHighest;
    QSpinBox *knobInterval;
    QLineEdit *logName;
    QLabel *logNameProblem;
    QLineEdit *logFolder;
    QButtonGroup *appearance;
    QGridLayout *macroRows;
};

/// Edits one macro.
class MacroEditor : public QDialog {
    Q_OBJECT

public:
    MacroEditor(AppSettings &settings, int index, QWidget *parent = nullptr);

private:
    void check();
    void insert(const QString &tag);

    AppSettings &settings;
    int index;
    QLineEdit *label;
    QPlainTextEdit *message;
    QLabel *problem;
    QLabel *preview;
    QPushButton *save;
};
