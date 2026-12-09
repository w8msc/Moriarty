#pragma once

#include <QDialog>

class AppSettings;
class WinKeyer;
class QButtonGroup;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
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
    QLineEdit *message;
    QLabel *problem;
    QLabel *preview;
    QPushButton *save;
};
