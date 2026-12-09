#pragma once

#include "WinKeyer.h"

#include <QList>
#include <QObject>
#include <QSocketNotifier>
#include <memory>

/// A POSIX serial port for macOS and Linux, run from the main thread. At 1200 baud a WinKeyer
/// sends at most about 120 bytes a second, so it needs no threads of its own.
class SerialPort : public QObject, public KeyerPort {
    Q_OBJECT

public:
    struct Info {
        QString path;
        QString name;
    };
    /// USB serial devices, the kind a keyer shows up as, sorted by path.
    static QList<Info> availablePorts();

    /// Opens `path` at 1200 baud, 8 data bits, no parity. Returns null and sets `error` on failure.
    static std::shared_ptr<SerialPort> open(const QString &path, bool twoStopBits, QString *error);

    ~SerialPort() override;

    bool write(const QByteArray &bytes) override;
    void close(bool discardingOutput) override;
    /// Like close; returns false if output still waiting had to be thrown away.
    bool closeReporting(bool discardingOutput);
    bool isOpen() const { return fd >= 0; }

    /// How long a write may wait for room in a full output buffer.
    static constexpr int writeTimeout = 250;
    /// How long closing may wait for output to go out.
    static constexpr int drainTimeout = 500;

signals:
    void dataReceived(const QByteArray &bytes);
    /// The device went away, for example because the USB cable was unplugged.
    void lost();

private:
    explicit SerialPort(int fd);
    void readAvailable();

    int fd;
    std::unique_ptr<QSocketNotifier> notifier;
};

/// Runs keyer timers on the Qt event loop.
class QtScheduler : public Scheduler {
public:
    std::function<void()> after(int millis, std::function<void()> block) override;
};
