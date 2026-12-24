#include "WinKeyer.h"

#include <QHash>
#include <QTextBoundaryFinder>
#include <algorithm>
#include <cstdlib>

namespace {

constexpr int maxInFlight = 8;

constexpr int admin = 0x00;
constexpr int hostOpen = 0x02;
constexpr int hostClose = 0x03;
constexpr int setSpeed = 0x02;
constexpr int setupSpeedPot = 0x05;
constexpr int pinConfig = 0x09;
constexpr int clearBuffer = 0x0A;
constexpr int keyImmediate = 0x0B;
constexpr int setMode = 0x0E;
constexpr int requestStatus = 0x15;
/// Iambic B with serial echo. Paddle echo stays off: it would be counted against inFlight.
constexpr int serialEcho = 0x04;
/// Version bytes accepted as a reply to "host open": WK1 (10) through WK3 (31).
constexpr int firstVersion = 10, lastVersion = 31;

const QString sendable = QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ./?=+-,'\"():;@");

const QHash<QString, QString> &plainEquivalents() {
    static const QHash<QString, QString> map = {
        {QStringLiteral(u"‘"), "'"}, {QStringLiteral(u"’"), "'"},
        {QStringLiteral(u"“"), "\""}, {QStringLiteral(u"”"), "\""},
        {QStringLiteral(u"‐"), "-"}, {QStringLiteral(u"‑"), "-"},
        {QStringLiteral(u"‒"), "-"}, {QStringLiteral(u"–"), "-"},
        {QStringLiteral(u"—"), "-"}, {QStringLiteral(u"−"), "-"},
        {QStringLiteral(u"…"), "..."},
    };
    return map;
}

/// Roughly how long each character takes, in dits, including the gap after it.
int morseLength(char c) {
    static const QHash<char, int> lengths = [] {
        const QString codes = QStringLiteral(
            "A.- B-... C-.-. D-.. E. F..-. G--. H.... I.. J.--- K-.- L.-.. M-- N-. O--- P.--. "
            "Q--.- R.-. S... T- U..- V...- W.-- X-..- Y-.-- Z--.. 0----- 1.---- 2..--- "
            "3...-- 4....- 5..... 6-.... 7--... 8---.. 9----. ..-.-.- /-..-. ?..--.. =-...- "
            "+.-.-. --....- ,--..-- '.----. \".-..-. (-.--. )-.--.- :---... ;-.-.-. @.--.-.");
        QHash<char, int> result{{' ', 4}};
        for (const QString &entry : codes.split(' ')) {
            int length = 2;
            for (QChar mark : entry.mid(1)) length += mark == '-' ? 4 : 2;
            result.insert(entry[0].toLatin1(), length);
        }
        return result;
    }();
    return lengths.value(c, 0);
}

}  // namespace

WinKeyer::WinKeyer(Scheduler &scheduler, QObject *parent) : QObject(parent), scheduler(scheduler) {}

void WinKeyer::setState(const KeyerState &state) {
    if (state == current) return;
    current = state;
    emit stateChanged(current);
}

// Connecting

void WinKeyer::connectTo(std::shared_ptr<KeyerPort> newPort) {
    if (port) return newPort->close(true);
    port = newPort;
    KeyerState next = current;
    next.isConnecting = true;
    next.firmwareVersion.reset();
    next.error.reset();
    setState(next);
    if (!write({admin, hostOpen})) return;

    const KeyerPort *opened = newPort.get();
    cancelConnectTimeout = scheduler.after(connectTimeout, [this, opened] {
        if (port.get() != opened || !current.isConnecting) return;
        // It may have opened without our hearing the reply; don't leave it in host mode.
        write({admin, hostClose});
        teardown();
        fail(QStringLiteral("No WinKeyer response. If this is a Mortty, set the rear switch to CW "
                            "(green LED lit), then unplug and replug the USB cable."));
    });
}

void WinKeyer::disconnect() {
    if (current.isConnected) {
        abort();  // otherwise the keyer would finish the text in its buffer
        write({admin, hostClose});
    }
    teardown();
}

void WinKeyer::onPortLost(const KeyerPort *lostPort) {
    if (port && port.get() == lostPort) connectionLost();
}

void WinKeyer::fail(const QString &message) {
    KeyerState next = current;
    next.error = message;
    setState(next);
}

void WinKeyer::dismissError() {
    KeyerState next = current;
    next.error.reset();
    setState(next);
}

// Sending

void WinKeyer::send(const QString &text) {
    if (!current.isConnected) return;
    const Encoded encoded = encode(text);
    if (!encoded.bytes.isEmpty()) messagesLeft.push_back(int(encoded.bytes.size()));
    for (char c : encoded.bytes) {
        pending.push_back(c);
        batchLength += morseLength(c);
    }
    KeyerState next = current;
    next.droppedText = encoded.dropped;
    setState(next);
    pump();
    publishQueue();
}

void WinKeyer::abort() {
    clearQueue();
    setPaddling(false);  // a way out if the end of a break-in is missed
    publishQueue();
    if (write({clearBuffer})) write({keyImmediate, 0});
}

void WinKeyer::setWpm(int wpm) {
    KeyerState next = current;
    next.wpm = std::clamp(wpm, 5, 60);
    setState(next);
    if (current.isConnected) sendSpeed();
}

void WinKeyer::setKnobRange(int lowest, int highest) {
    if (lowest == knobLowest && highest == knobHighest) return;
    knobLowest = lowest;
    knobHighest = highest;
    if (current.isConnected) sendKnobRange();  // the keyer answers with the knob's new speed
}

void WinKeyer::setKnobInterval(int interval) { knobInterval = interval; }

void WinKeyer::setKnobEnabled(bool enabled) {
    if (enabled == knobEnabled) return;
    knobEnabled = enabled;
    if (enabled && current.knobWpm && *current.knobWpm != current.wpm) setWpm(*current.knobWpm);
}

void WinKeyer::setRadio(int radio) {
    if (radio == current.radio) return;
    // Never move a live key line from one transmitter to the other.
    if (current.isConnected && (current.isBusy || queued() > 0)) abort();
    KeyerState next = current;
    next.radio = radio;
    setState(next);
    if (current.isConnected) sendPinConfig();
}

void WinKeyer::clearSentText() {
    KeyerState next = current;
    next.sentText.clear();
    setState(next);
}

// Receiving

void WinKeyer::onData(const KeyerPort *from, const QByteArray &bytes) {
    for (char signedByte : bytes) {
        if (!port || port.get() != from) return;  // stale data, or a write failed partway through
        const int byte = static_cast<unsigned char>(signedByte);

        if (current.isConnecting) {
            // The first byte after "host open" is the firmware version (23 is WinKeyer 2.3).
            if (byte < firstVersion || byte > lastVersion) continue;
            if (cancelConnectTimeout) cancelConnectTimeout();
            cancelConnectTimeout = nullptr;
            KeyerState next = current;
            next.isConnecting = false;
            next.isConnected = true;
            next.firmwareVersion = byte;
            setState(next);
            configure();
            continue;
        }
        switch (byte & 0xC0) {
        case 0xC0: handleStatus(byte); break;
        case 0x80: handleSpeedPot(byte); break;
        default: handleEcho(byte); break;
        }
    }
    publishQueue();
}

// Private

void WinKeyer::publishQueue() {
    if (queued() == 0 && !current.isBusy) batchLength = 0;
    int left = 0;
    for (char c : pending) left += morseLength(c);
    for (char c : inFlight) left += morseLength(c);
    KeyerState next = current;
    next.queuedCount = queued();
    next.isSending = batchLength > 0;
    next.progress = batchLength > 0 ? 1.0 - double(left) / batchLength : 0.0;
    setState(next);
}

/// Follows the messages as they're keyed, so that each gets its own line.
void WinKeyer::countKeyed(int characters) {
    while (characters > 0 && !messagesLeft.empty()) {
        const int counted = std::min(characters, messagesLeft.front());
        characters -= counted;
        messagesLeft.front() -= counted;
        if (messagesLeft.front() == 0) {
            messagesLeft.pop_front();
            startNewLine = true;
        }
    }
}

void WinKeyer::clearQueue() {
    if (!messagesLeft.empty()) startNewLine = true;
    messagesLeft.clear();
    pending.clear();
    inFlight.clear();
    batchLength = 0;
}

bool WinKeyer::write(std::initializer_list<int> values) {
    if (!port) return false;
    QByteArray bytes;
    for (int value : values) bytes.append(char(value));
    if (port->write(bytes)) return true;
    connectionLost();
    return false;
}

void WinKeyer::configure() {
    write({setMode, serialEcho});
    sendSpeed();
    sendKnobRange();
    sendPinConfig();
    write({requestStatus});
}

void WinKeyer::sendSpeed() { write({setSpeed, current.wpm}); }

void WinKeyer::sendKnobRange() {
    setKnobWpm(std::nullopt);
    write({setupSpeedPot, knobLowest, knobHighest - knobLowest, 0});
}

void WinKeyer::setPaddling(bool paddling) {
    paddleBreakIn = paddling;
    KeyerState next = current;
    next.isPaddling = paddling;
    setState(next);
}

void WinKeyer::setKnobWpm(std::optional<int> wpm) {
    KeyerState next = current;
    next.knobWpm = wpm;
    setState(next);
}

void WinKeyer::sendPinConfig() {
    // PTT + sidetone + key output. The output bits match K3NG, and Radio 1 was
    // confirmed on a Mortty v5. K1EL's datasheet has the two swapped.
    write({pinConfig, 0x01 | 0x02 | (current.radio == 1 ? 0x04 : 0x08)});
}

void WinKeyer::pump() {
    if (!current.isConnected) return;
    // During a break-in the keyer ignores text, so hold it here until it ends.
    while (!xoff && !paddleBreakIn && int(inFlight.size()) < maxInFlight && !pending.empty()) {
        if (!write({static_cast<unsigned char>(pending.front())})) return;
        inFlight.push_back(pending.front());
        pending.pop_front();
    }
}

void WinKeyer::handleStatus(int byte) {
    xoff = byte & 0x01;
    const bool breakIn = byte & 0x02;
    const bool busy = byte & 0x04;
    // Only when it starts: status repeats, and text typed since then is kept.
    if (breakIn && !paddleBreakIn) clearQueue();
    setPaddling(breakIn);
    if (!busy) {  // when the keyer goes idle, nothing is left inside it
        countKeyed(int(inFlight.size()));
        inFlight.clear();
    }
    KeyerState next = current;
    next.isBusy = busy;
    setState(next);
    pump();
}

/// The speed knob was turned. The keyer only reports it; the speed is ours to set. It moves to
/// multiples of the interval, plus the ends of its range, so that it isn't too sensitive.
void WinKeyer::handleSpeedPot(int byte) {
    const std::optional<int> knobSpeed = current.knobWpm;
    // Turned all the way, a knob can stop 1 short of the end of its range, so that counts as the end.
    auto toEnd = [this](int wpm) {
        const int margin = knobInterval > 1 ? 1 : 0;
        if (wpm <= knobLowest + margin) return knobLowest;
        return wpm >= knobHighest - margin ? knobHighest : wpm;
    };
    const int exact = toEnd(knobLowest + (byte & 0x3F));
    const bool atEnd = exact == knobLowest || exact == knobHighest;
    const int nearest = (exact + knobInterval / 2) / knobInterval * knobInterval;
    const int wpm = atEnd ? exact : toEnd(nearest);
    if (wpm == knobSpeed) return;  // keep a speed set in the app until the knob really moves
    if (knobSpeed && !atEnd) {
        // Turn a little past halfway to the next speed, so it can't flicker between two.
        const int needed = std::min({knobInterval, knobInterval / 2 + 2, std::abs(wpm - *knobSpeed)});
        if (std::abs(exact - *knobSpeed) < needed) return;
    }
    setKnobWpm(wpm);
    if (knobEnabled && wpm != current.wpm) setWpm(wpm);
}

void WinKeyer::handleEcho(int byte) {
    KeyerState next = current;
    // With nothing in flight this is the end of a character cut off by Stop, which belongs to
    // the line before.
    if (startNewLine && !inFlight.empty()) {
        startNewLine = false;
        while (next.sentText.endsWith(' ')) next.sentText.chop(1);
        if (!next.sentText.isEmpty() && !next.sentText.endsWith('\n')) next.sentText.append('\n');
    }
    next.sentText.append(QChar(byte));
    if (next.sentText.size() > sentLimit) next.sentText = next.sentText.right(sentKept);
    setState(next);
    if (!inFlight.empty()) {
        inFlight.pop_front();
        countKeyed(1);
    }
    pump();
}

void WinKeyer::connectionLost() {
    teardown(true);
    fail(QStringLiteral("Lost contact with the keyer. Check the USB cable, then connect again."));
}

void WinKeyer::teardown(bool discardingOutput) {
    if (cancelConnectTimeout) cancelConnectTimeout();
    cancelConnectTimeout = nullptr;
    std::shared_ptr<KeyerPort> old = std::move(port);
    port.reset();
    xoff = false;
    paddleBreakIn = false;
    clearQueue();
    KeyerState next = current;
    next.isConnected = false;
    next.isConnecting = false;
    next.isBusy = false;
    next.isPaddling = false;
    next.knobWpm.reset();
    next.queuedCount = 0;
    next.isSending = false;
    next.progress = 0;
    setState(next);
    if (old) old->close(discardingOutput);
}

WinKeyer::Encoded WinKeyer::encode(const QString &text) {
    Encoded result;
    // Go by whole characters, so an accented letter is reported, not partly sent.
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    qsizetype start = 0;
    while (finder.toNextBoundary() != -1) {
        const qsizetype end = finder.position();
        const QString character = text.mid(start, end - start);
        start = end;
        QString plain;
        if (std::all_of(character.begin(), character.end(), [](QChar c) { return c.isSpace(); }))
            plain = QStringLiteral(" ");
        else
            plain = plainEquivalents().value(character, character.toUpper());
        if (std::all_of(plain.begin(), plain.end(), [](QChar c) { return sendable.contains(c); }))
            result.bytes.append(plain.toLatin1());
        else if (!result.dropped.contains(character))
            result.dropped.append(character);
    }
    return result;
}
