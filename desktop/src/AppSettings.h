#pragma once

#include "Macros.h"

#include <QObject>
#include <QSettings>
#include <memory>

/// Light or dark colors, or whichever the system uses.
enum class Appearance { System, Light, Dark };

/// Everything the user sets, saved as it changes.
class AppSettings : public QObject {
    Q_OBJECT

public:
    /// Uses `store`, or the app's usual settings file when it's null.
    explicit AppSettings(std::unique_ptr<QSettings> store = nullptr, QObject *parent = nullptr);

    QString myCall() const { return call; }
    QString grid() const { return gridSquare; }
    bool twoStopBits() const { return stopBits; }
    /// The chosen port, kept even while it's unplugged. Empty if none has been chosen.
    QString port() const { return chosenPort; }
    Appearance appearance() const { return colors; }
    /// The speeds at the two ends of the keyer's speed knob, in WPM.
    int knobLowest() const { return lowest; }
    int knobHighest() const { return highest; }
    /// How far apart the knob's speeds are, in WPM.
    int knobInterval() const { return interval; }
    /// Whether the knob sets the speed.
    bool knobEnabled() const { return knob; }
    /// The number for the next QSO in a contest, 1 to 9999.
    int qsoNumber() const { return qso; }
    static constexpr int maxQsoNumber = 9999;
    /// For macros, without the station and name, which aren't saved.
    MacroValues macroValues() const { return {call, gridSquare, qso, {}, {}}; }
    /// The band contacts are logged on. Empty until one is chosen.
    QString band() const { return chosenBand; }
    QString logFolder() const { return folder; }
    QString logName() const { return fileName; }
    /// Where contacts are saved.
    QString logPath() const;
    const QList<Macro> &macros() const { return saved; }

    /// Saves a valid or blank call and returns true, or leaves the old one alone.
    bool updateCall(const QString &text);
    bool updateGrid(const QString &text);
    void setTwoStopBits(bool two);
    void setPort(const QString &port);
    void setAppearance(Appearance appearance);
    /// Saves a range within 5 to 60 WPM and returns true, or leaves the old one alone.
    bool setKnobRange(int newLowest, int newHighest);
    /// Saves an interval of 1 to 5 WPM and returns true, or leaves the old one alone.
    bool setKnobInterval(int newInterval);
    void setKnobEnabled(bool enabled);
    /// Saves a number, or leaves the old one alone if it's out of range.
    bool setQsoNumber(int number);
    void setBand(const QString &band);
    void setLogFolder(const QString &folder);
    /// Saves a file name, adding .adi if needed, or leaves the old one alone if it can't be used.
    bool setLogName(const QString &name);
    void updateMacro(int index, const Macro &macro);

signals:
    void changed();

private:
    std::unique_ptr<QSettings> store;
    QString call;
    QString gridSquare;
    bool stopBits;
    QString chosenPort;
    Appearance colors;
    int lowest = 5;
    int highest = 40;
    int interval = 2;
    bool knob = true;
    int qso = 1;
    QString chosenBand;
    QString folder;
    QString fileName;
    QList<Macro> saved;
};
