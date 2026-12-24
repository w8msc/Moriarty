#include "Macros.h"

#include "WinKeyer.h"

#include <QRegularExpression>

namespace {

QString trimmedEnd(const QString &text) {
    qsizetype end = text.size();
    while (end > 0 && text[end - 1].isSpace()) --end;
    return text.left(end);
}

QString fill(QString text, const QString &call, const QString &gridSquare, int qsoNumber) {
    return text.remove(Macro::next, Qt::CaseInsensitive)
        .replace(Macro::number, qsoNumberText(qsoNumber))
        .replace(Macro::myCall, call, Qt::CaseInsensitive)
        .replace(Macro::grid, gridSquare, Qt::CaseInsensitive);
}

}  // namespace

bool Macro::sends() const { return trimmedEnd(message).endsWith(tx, Qt::CaseInsensitive); }

QString Macro::body() const {
    return sends() ? trimmedEnd(message).chopped(tx.size()) : message;
}

QString Macro::expand(const QString &call, const QString &gridSquare, int qsoNumber) const {
    return fill(body(), call, gridSquare, qsoNumber);
}

std::optional<QString> Macro::missing(const QString &call, const QString &gridSquare) const {
    if (message.contains(myCall, Qt::CaseInsensitive) && call.isEmpty())
        return QStringLiteral("Needs My call");
    if (message.contains(grid, Qt::CaseInsensitive) && gridSquare.isEmpty())
        return QStringLiteral("Needs grid square");
    return std::nullopt;
}

std::optional<QString> Macro::problem() const {
    const QString text = body();
    if (text.contains(tx, Qt::CaseInsensitive)) return tx + " can only be used once, at the end.";
    if (countsQso() && !sends()) return QStringLiteral("%1 needs %2 at the end.").arg(next, tx);
    const QString plain = fill(text, {}, {}, 1);
    if (plain.contains('<') || plain.contains('>'))
        return QStringLiteral("Use only %1, %2, %3 and %4 in < >.").arg(myCall, grid, next, tx);
    const QString dropped = WinKeyer::encode(plain).dropped;
    if (!dropped.isEmpty()) return "No Morse equivalent: " + dropped;
    return std::nullopt;
}

QString qsoNumberText(int number) { return QStringLiteral("%1").arg(number, 3, 10, QLatin1Char('0')); }

const QList<Macro> &starterMacros() {
    static const QList<Macro> starters = {
        {"CQ", "CQ CQ CQ DE <MYCALL> <MYCALL> K<TX>"},
        {"CALL", "<MYCALL><TX>"},
        {"DE", "DE <MYCALL> K<TX>"},
        {"RST", "UR RST 599 599 "},
        {"NAME", "NAME "},
        {"QTH", "QTH "},
        {"GRID", "GRID <GRID> "},
        {"AGN", "AGN?<TX>"},
        {"TU 73", "TU 73 DE <MYCALL><TX>"},
        {"QRZ", "QRZ? DE <MYCALL> K<TX>"},
    };
    return starters;
}

bool isValidCall(const QString &text) {
    static const QRegularExpression pattern(QStringLiteral("^[A-Z0-9]+(/[A-Z0-9]+)*$"));
    return pattern.match(text).hasMatch();
}

bool isValidGrid(const QString &text) {
    static const QRegularExpression pattern(QStringLiteral("^[A-R]{2}[0-9]{2}([A-X]{2})?$"));
    return pattern.match(text).hasMatch();
}

QString joinText(const QString &box, const QString &addition) {
    if (box.isEmpty() || addition.isEmpty() || box.back().isSpace() || addition.front().isSpace())
        return box + addition;
    return box + ' ' + addition;
}

void TapGuard::update(bool isSending, qint64 now) {
    if (wasSending && !isSending) stoppedAt = now;
    wasSending = isSending;
}

TapGuard::Action TapGuard::tap(qint64 now) {
    if (now - sentAt < doubleTap) return Action::Ignore;
    if (wasSending) return Action::Stop;
    // A click meant for Stop, just too late, must not transmit the next draft.
    if (now - stoppedAt < afterStop) return Action::Ignore;
    sentAt = now;
    return Action::Send;
}

bool TapGuard::macro(int index, qint64 now) {
    if (index == lastMacro && now - macroAt < afterStop) return false;
    lastMacro = index;
    macroAt = now;
    return true;
}
