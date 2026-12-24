#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <deque>
#include <functional>
#include <memory>
#include <optional>

/// A serial connection.
class KeyerPort {
public:
    virtual ~KeyerPort() = default;
    /// Writes every byte in bounded time, or returns false.
    virtual bool write(const QByteArray &bytes) = 0;
    virtual void close(bool discardingOutput) = 0;
};

/// Runs a function later, on the keyer's thread. `after` returns a function that cancels it.
class Scheduler {
public:
    virtual ~Scheduler() = default;
    virtual std::function<void()> after(int millis, std::function<void()> block) = 0;
};

struct KeyerState {
    bool isConnected = false;
    bool isConnecting = false;
    std::optional<int> firmwareVersion;
    bool isBusy = false;
    /// The paddle is in use, or was until a moment ago: the keyer reports when it's finished.
    bool isPaddling = false;
    /// The speed the keyer's knob is set to, whether or not it's used. Empty until it reports.
    std::optional<int> knobWpm;
    QString sentText;
    QString droppedText;
    int queuedCount = 0;
    /// Text from this app is being sent; paddle sending doesn't count.
    bool isSending = false;
    /// How much of it has been sent, 0 to 1, by approximate Morse length.
    double progress = 0;
    int wpm = 25;
    int radio = 1;
    std::optional<QString> error;

    bool operator==(const KeyerState &) const = default;
};

/// Talks to a K1EL WinKeyer or a WinKeyer 2.3 emulator such as the Mortty v5 running K3NG's
/// CW Keyer. A port of android/.../WinKeyer.kt; keep the two in step. Use it from one thread.
class WinKeyer : public QObject {
    Q_OBJECT

public:
    static constexpr int sentLimit = 4000;
    static constexpr int sentKept = 3000;
    static constexpr int connectTimeout = 2000;

    explicit WinKeyer(Scheduler &scheduler, QObject *parent = nullptr);

    const KeyerState &state() const { return current; }

    void connectTo(std::shared_ptr<KeyerPort> newPort);
    /// Stops sending, releases the key, returns the keyer to standalone mode and closes the
    /// port. Also used when quitting the app.
    void disconnect();
    /// The port failed or was unplugged. Ignored unless `lostPort` is the current one.
    void onPortLost(const KeyerPort *lostPort);
    void fail(const QString &message);
    void dismissError();

    void send(const QString &text);
    /// Stops sending right away and throws away everything queued.
    void abort();
    void setWpm(int wpm);
    /// The speeds at the two ends of the keyer's speed knob, in WPM. K1EL only documents 32
    /// steps, so a genuine WinKeyer may not reach the top of a wider range.
    void setKnobRange(int lowest, int highest);
    /// How far apart the knob's speeds are, in WPM. Used from the next time it's turned.
    void setKnobInterval(int interval);
    /// Whether the knob sets the speed. Turning it on uses the knob's current position.
    void setKnobEnabled(bool enabled);
    void setRadio(int radio);
    void clearSentText();

    void onData(const KeyerPort *from, const QByteArray &bytes);

    struct Encoded {
        QByteArray bytes;
        QString dropped;
    };
    /// What will be sent for `text`, and the characters that can't be, each once.
    static Encoded encode(const QString &text);

signals:
    void stateChanged(const KeyerState &state);

private:
    void setState(const KeyerState &state);
    int queued() const { return int(pending.size() + inFlight.size()); }
    void publishQueue();
    void clearQueue();
    void countKeyed(int characters);
    bool write(std::initializer_list<int> values);
    void configure();
    void sendSpeed();
    void sendKnobRange();
    void setPaddling(bool paddling);
    void setKnobWpm(std::optional<int> wpm);
    void sendPinConfig();
    void pump();
    void handleStatus(int byte);
    void handleSpeedPot(int byte);
    void handleEcho(int byte);
    void connectionLost();
    void teardown(bool discardingOutput = false);

    Scheduler &scheduler;
    KeyerState current;
    std::shared_ptr<KeyerPort> port;
    std::deque<char> pending;
    std::deque<char> inFlight;
    /// How many characters of each message haven't been keyed, oldest message first.
    std::deque<int> messagesLeft;
    /// The next character keyed for us starts a new line in sentText.
    bool startNewLine = false;
    /// Total length of the text being sent, in dits. Zero when none is.
    int batchLength = 0;
    int knobLowest = 5;
    int knobHighest = 40;
    int knobInterval = 2;
    bool knobEnabled = true;
    bool xoff = false;
    bool paddleBreakIn = false;
    std::function<void()> cancelConnectTimeout;
};
