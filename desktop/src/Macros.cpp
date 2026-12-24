#include "Macros.h"

#include "WinKeyer.h"

#include <QRegularExpression>

namespace {

QString trimmedEnd(const QString &text) {
    qsizetype end = text.size();
    while (end > 0 && text[end - 1].isSpace()) --end;
    return text.left(end);
}

QString fill(QString text, const MacroValues &values) {
    return text.remove(Macro::log, Qt::CaseInsensitive)
        .replace(QStringLiteral("{MYCALL}"), Macro::myCall, Qt::CaseInsensitive)
        .replace(QStringLiteral("{CALL}"), Macro::station, Qt::CaseInsensitive)
        .replace(Macro::number, qsoNumberText(values.qsoNumber))
        .replace(Macro::myCall, values.myCall)
        .replace(Macro::station, values.station)
        .replace(Macro::grid, values.grid, Qt::CaseInsensitive)
        // Last, since a name could have any of the others in it.
        .replace(Macro::name, values.name, Qt::CaseInsensitive);
}

}  // namespace

bool Macro::sends() const { return trimmedEnd(message).endsWith(tx, Qt::CaseInsensitive); }

QString Macro::body() const {
    return sends() ? trimmedEnd(message).chopped(tx.size()) : message;
}

QString Macro::expand(const MacroValues &values) const {
    return fill(body(), values);
}

std::optional<QString> Macro::missing(const MacroValues &values) const {
    const auto uses = [this](const QString &tag) { return message.contains(tag, Qt::CaseInsensitive); };
    if ((uses(myCall) || uses(QStringLiteral("{MYCALL}"))) && values.myCall.isEmpty())
        return QStringLiteral("Needs My call");
    if (uses(grid) && values.grid.isEmpty())
        return QStringLiteral("Needs grid square");
    if ((uses(station) || uses(QStringLiteral("{CALL}")) || logs()) && values.station.isEmpty())
        return QStringLiteral("Needs Station");
    if (uses(name) && values.name.isEmpty())
        return QStringLiteral("Needs Name");
    return std::nullopt;
}

std::optional<QString> Macro::problem() const {
    const QString text = body();
    if (text.contains(tx, Qt::CaseInsensitive)) return tx + " can only be used once, at the end.";
    if (logs() && !sends()) return QStringLiteral("%1 needs %2 at the end.").arg(log, tx);
    const QString plain = fill(text, {});
    for (const QChar bracket : QStringLiteral("<>{}"))
        if (plain.contains(bracket))
            return QStringLiteral("Use only %1, %2, %3, %4, %5, %6 and %7 as tags.")
                .arg(myCall, station, number, name, grid, log, tx);
    const QString dropped = WinKeyer::encode(plain).dropped;
    if (!dropped.isEmpty()) return "No Morse equivalent: " + dropped;
    return std::nullopt;
}

QString withCurrentTags(QString message) {
    const std::pair<const char *, QString> changes[] = {
        {"<MYCALL>", Macro::myCall}, {"<GRID>", Macro::grid}, {"<STATION>", Macro::station},
        {"<STA>", Macro::station},   {"<NAME>", Macro::name}, {"<NAM>", Macro::name},
        {"<NEXT>", Macro::log},      {"<TX>", Macro::tx},
    };
    for (const auto &[old, tag] : changes) message.replace(QLatin1String(old), tag, Qt::CaseInsensitive);
    return message;
}

QString qsoNumberText(int number) { return QStringLiteral("%1").arg(number, 3, 10, QLatin1Char('0')); }

const QList<Macro> &starterMacros() {
    static const QList<Macro> starters = {
        {"CQ", "CQ CQ CQ DE * * K{TX}"},
        {"CALL", "*{TX}"},
        {"DE", "DE * K{TX}"},
        {"RST", "UR RST 599 599 "},
        {"NAME", "NAME "},
        {"QTH", "QTH "},
        {"GRID", "GRID {GRID} "},
        {"AGN", "AGN?{TX}"},
        {"TU 73", "TU 73 DE *{TX}"},
        {"QRZ", "QRZ? DE * K{TX}"},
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
