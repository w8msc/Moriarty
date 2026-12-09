#include "SerialPort.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QSerialPortInfo>
#include <QTimer>
#include <algorithm>
#include <cerrno>
#include <condition_variable>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <poll.h>
#include <termios.h>
#include <thread>
#include <unistd.h>

QList<SerialPort::Info> SerialPort::availablePorts() {
    QList<Info> ports;
    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
        // Keyers are USB devices; this leaves out Bluetooth and built-in ports.
        if (!info.hasVendorIdentifier()) continue;
#ifdef Q_OS_MACOS
        // macOS lists each device twice. The tty. one waits for a carrier signal when opened.
        if (!info.portName().startsWith("cu.")) continue;
#endif
        const QString description = info.description().trimmed();
        ports.append({info.systemLocation(),
                      description.isEmpty() ? info.portName()
                                            : QStringLiteral("%1 (%2)").arg(info.portName(), description)});
    }
    std::sort(ports.begin(), ports.end(), [](const Info &a, const Info &b) { return a.path < b.path; });
    return ports;
}

std::shared_ptr<SerialPort> SerialPort::open(const QString &path, bool twoStopBits, QString *error) {
    const QByteArray name = path.toLocal8Bit();
    const int fd = ::open(name.constData(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        const int code = errno;
        if (code == EACCES) {
#ifdef Q_OS_LINUX
            *error = QStringLiteral(
                "You don't have permission to use %1. Add yourself to the dialout group (uucp on "
                "Arch) with: sudo usermod -aG dialout $USER, then log out and back in.").arg(path);
#else
            *error = QStringLiteral("You don't have permission to use %1.").arg(path);
#endif
        } else if (code == EBUSY) {
            *error = QStringLiteral("%1 is in use by another program.").arg(path);
        } else {
            *error = QStringLiteral("Couldn't open %1: %2. Another program may be using the keyer.")
                         .arg(path, QString::fromLocal8Bit(strerror(code)));
        }
        return nullptr;
    }

    termios settings{};
    bool configured = tcgetattr(fd, &settings) == 0;
    if (configured) {
        cfmakeraw(&settings);
        cfsetispeed(&settings, B1200);
        cfsetospeed(&settings, B1200);
        settings.c_cflag |= CS8 | CREAD | CLOCAL;
        settings.c_cflag &= ~PARENB;
#ifdef CRTSCTS
        settings.c_cflag &= ~CRTSCTS;
#endif
#ifdef CCTS_OFLOW
        settings.c_cflag &= ~(CCTS_OFLOW | CRTS_IFLOW);
#endif
        if (twoStopBits) settings.c_cflag |= CSTOPB;
        else settings.c_cflag &= ~CSTOPB;
        configured = tcsetattr(fd, TCSANOW, &settings) == 0;
    }
    if (!configured) {
        const int code = errno;
        ::close(fd);
        *error = QStringLiteral("Couldn't set up %1: %2.").arg(path, QString::fromLocal8Bit(strerror(code)));
        return nullptr;
    }
    tcflush(fd, TCIOFLUSH);
    return std::shared_ptr<SerialPort>(new SerialPort(fd));
}

SerialPort::SerialPort(int fd) : fd(fd), notifier(std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read)) {
    QObject::connect(notifier.get(), &QSocketNotifier::activated, this, &SerialPort::readAvailable);
}

SerialPort::~SerialPort() { closeReporting(true); }

bool SerialPort::write(const QByteArray &bytes) {
    if (fd < 0 || bytes.isEmpty()) return false;
    QElapsedTimer clock;
    clock.start();
    qsizetype offset = 0;
    while (offset < bytes.size()) {
        const ssize_t written = ::write(fd, bytes.constData() + offset, size_t(bytes.size() - offset));
        if (written > 0) {
            offset += written;
            continue;
        }
        if (written < 0 && errno == EINTR) continue;
        // The output buffer is full: wait briefly for room. Anything else is fatal, and the
        // keyer closes the port when told so.
        if (!(written < 0 && errno == EAGAIN) || clock.elapsed() >= writeTimeout) return false;
        pollfd descriptor{fd, POLLOUT, 0};
        poll(&descriptor, 1, 20);
    }
    return true;
}

void SerialPort::close(bool discardingOutput) { closeReporting(discardingOutput); }

bool SerialPort::closeReporting(bool discardingOutput) {
    if (fd < 0) return true;
    notifier.reset();
    const int closing = fd;
    fd = -1;

    bool sentEverything = false;
    if (!discardingOutput) {
        // Let the last bytes (like key-up and "host close") go out first. tcdrain has no
        // timeout and blocks while the device is stalled, so it runs on its own thread.
        struct Drain {
            std::mutex lock;
            std::condition_variable done;
            bool drained = false;
        };
        auto drain = std::make_shared<Drain>();
        std::thread([drain, closing] {
            if (tcdrain(closing) == 0) {
                std::lock_guard guard(drain->lock);
                drain->drained = true;
                drain->done.notify_all();
            }
        }).detach();
        std::unique_lock guard(drain->lock);
        sentEverything = drain->done.wait_for(guard, std::chrono::milliseconds(drainTimeout),
                                              [&] { return drain->drained; });
    }
    if (!sentEverything) tcflush(closing, TCOFLUSH);  // also releases a thread stuck in tcdrain

    // Closing lowers DTR. An RP2040 board such as the Mortty v5 may reboot into its bootloader
    // if that happens at 1200 baud, so move to another speed first. Unconfirmed on a Mortty.
    termios settings{};
    if (tcgetattr(closing, &settings) == 0) {
        cfsetispeed(&settings, B9600);
        cfsetospeed(&settings, B9600);
        tcsetattr(closing, TCSANOW, &settings);
    }
    // Closing a serial port can block too, so keep it off the main thread.
    std::thread([closing] { ::close(closing); }).detach();
    return sentEverything;
}

void SerialPort::readAvailable() {
    if (fd < 0) return;
    char buffer[256];
    const ssize_t count = ::read(fd, buffer, sizeof buffer);
    if (count > 0) {
        emit dataReceived(QByteArray(buffer, count));
    } else if (count == 0 || (errno != EAGAIN && errno != EINTR)) {
        // End of file or a real error: the device has gone away.
        closeReporting(true);
        emit lost();
    }
}

std::function<void()> QtScheduler::after(int millis, std::function<void()> block) {
    auto *timer = new QTimer;
    timer->setSingleShot(true);
    QObject::connect(timer, &QTimer::timeout, [timer, block = std::move(block)] {
        timer->deleteLater();
        block();
    });
    timer->start(millis);
    return [guard = QPointer<QTimer>(timer)] {
        if (guard) {
            guard->stop();
            guard->deleteLater();
        }
    };
}
