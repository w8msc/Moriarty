#pragma once

// Pure logic, ported from android/.../Macros.kt; keep the two in step. The QSO number, station and name
// are only here.

#include <QList>
#include <QString>
#include <optional>

/// What a macro's tags stand for.
struct MacroValues {
    QString myCall = {};
    QString grid = {};
    int qsoNumber = 1;
    /// The other station's call and the operator's name.
    QString station = {};
    QString name = {};
};

/// A one-touch message, with N1MM's macros: * is my call, ! the other station's, # the QSO number, and {NAME}
/// and {GRID} the other operator's name and my grid square. {MYCALL} and {CALL} work for * and ! too.
/// {LOG} logs the contact once the message is on its way.
/// One ending in {TX} is sent at once, along with whatever is in the text box; the rest are only added to the
/// box. That's our own: in N1MM every key sends, and {TX} just turns on the transmitter.
struct Macro {
    QString label;
    QString message;

    static inline const QString tx = QStringLiteral("{TX}");
    static inline const QString myCall = QStringLiteral("*");
    static inline const QString grid = QStringLiteral("{GRID}");
    static inline const QString station = QStringLiteral("!");
    static inline const QString name = QStringLiteral("{NAME}");
    static inline const QString number = QStringLiteral("#");
    static inline const QString log = QStringLiteral("{LOG}");
    static constexpr int maxLabel = 6;

    bool isEmpty() const { return message.trimmed().isEmpty(); }
    bool sends() const;
    /// Whether using it logs the contact.
    bool logs() const { return message.contains(log, Qt::CaseInsensitive); }
    /// The text to send, without {TX} and {LOG}.
    QString expand(const MacroValues &values) const;
    /// Why it can't be used, or nothing.
    std::optional<QString> missing(const MacroValues &values) const;
    /// What is wrong with the message, or nothing.
    std::optional<QString> problem() const;

    bool operator==(const Macro &) const = default;

private:
    QString body() const;
};

/// A saved message with our earlier tags, such as <MYCALL>, changed to N1MM's.
QString withCurrentTags(QString message);

/// A QSO number as shown and sent: at least three digits, like 001.
QString qsoNumberText(int number);

const QList<Macro> &starterMacros();

bool isValidCall(const QString &text);
bool isValidGrid(const QString &text);

/// Adds macro text after what's in the box, with a space between them if there isn't one.
QString joinText(const QString &box, const QString &addition);

/// Ignores clicks that probably weren't meant for what the button has just become.
/// Times are in milliseconds.
class TapGuard {
public:
    enum class Action { Send, Stop, Ignore };
    static constexpr qint64 afterStop = 500;
    static constexpr qint64 doubleTap = 300;

    /// Call whenever the button's meaning may have changed.
    void update(bool isSending, qint64 now);
    Action tap(qint64 now);
    /// False for a quick repeat of the same macro.
    bool macro(int index, qint64 now);

private:
    static constexpr qint64 longAgo = -1'000'000;
    bool wasSending = false;
    qint64 stoppedAt = longAgo;
    qint64 sentAt = longAgo;
    qint64 macroAt = longAgo;
    int lastMacro = -1;
};
