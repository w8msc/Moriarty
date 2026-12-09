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
    const QList<Macro> &macros() const { return saved; }

    /// Saves a valid or blank call and returns true, or leaves the old one alone.
    bool updateCall(const QString &text);
    bool updateGrid(const QString &text);
    void setTwoStopBits(bool two);
    void setPort(const QString &port);
    void setAppearance(Appearance appearance);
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
    QList<Macro> saved;
};
