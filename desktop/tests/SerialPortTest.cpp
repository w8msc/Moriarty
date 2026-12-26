// Runs SerialPort against a pseudo-terminal. It records what the app writes and sends back only
// what a test tells it to, so it doesn't emulate keyer firmware.

#include "SerialPort.h"

#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <fcntl.h>
#include <termios.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <unistd.h>
#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif

namespace {

class FakeKeyer {
public:
    FakeKeyer() {
        int slave = -1;
        if (openpty(&device, &slave, nullptr, nullptr, nullptr) != 0) qFatal("openpty failed");
        termios settings{};
        tcgetattr(slave, &settings);
        cfmakeraw(&settings);
        tcsetattr(slave, TCSANOW, &settings);
        fcntl(device, F_SETFL, O_NONBLOCK);
        path = QString::fromLocal8Bit(ttyname(slave));
        // Keeps the terminal open, so its settings can be read after the app closes it.
        watcher = slave;
        // Reads like a keyer would, unless stalled.
        reader = std::thread([this] {
            char buffer[4096];
            while (running) {
                {
                    std::lock_guard guard(lock);
                    if (reading && device >= 0) {
                        const ssize_t count = ::read(device, buffer, sizeof buffer);
                        if (count > 0) bytes.append(buffer, count);
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        });
    }
    ~FakeKeyer() {
        running = false;
        reader.join();
        if (device >= 0) ::close(device);
        ::close(watcher);
    }

    QByteArray received() {
        std::lock_guard guard(lock);
        return bytes;
    }
    void send(const QByteArray &reply) { ::write(device, reply.constData(), size_t(reply.size())); }

    /// Stops reading, like a stalled USB device.
    void stall() {
        std::lock_guard guard(lock);
        reading = false;
    }
    void unstall() {
        std::lock_guard guard(lock);
        reading = true;
    }

    /// Stops reading and fills the terminal's output buffer, so the app's next write blocks.
    void stallWithFullBuffer() {
        stall();
        const int extra = ::open(path.toLocal8Bit().constData(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        const char junk[64] = {};
        while (::write(extra, junk, sizeof junk) > 0) {}
        while (::write(extra, junk, 1) > 0) {}
        ::close(extra);
    }

    /// Like unplugging the cable.
    void unplug() {
        std::lock_guard guard(lock);
        ::close(device);
        device = -1;
    }

    termios settings() const {
        termios result{};
        tcgetattr(watcher, &result);
        return result;
    }

    QString path;

private:
    int device = -1;
    int watcher = -1;
    std::mutex lock;
    QByteArray bytes;
    bool reading = true;
    std::atomic<bool> running = true;
    std::thread reader;
};

}  // namespace

class SerialPortTest : public QObject {
    Q_OBJECT

private slots:
    void opensAt1200WithChosenStopBits() {
        FakeKeyer fake;
        QString error;
        auto port = SerialPort::open(fake.path, true, &error);
        QVERIFY2(port, qPrintable(error));
        termios settings = fake.settings();
        QCOMPARE(cfgetospeed(&settings), speed_t(B1200));
        QVERIFY(settings.c_cflag & CSTOPB);
        port->close(true);
        auto oneStop = SerialPort::open(fake.path, false, &error);
        QVERIFY(!(fake.settings().c_cflag & CSTOPB));
        oneStop->close(true);
    }

    void carriesBytesBothWays() {
        FakeKeyer fake;
        QString error;
        auto port = SerialPort::open(fake.path, false, &error);
        QVERIFY(port->write(QByteArray("\x00\x02", 2)));
        QTRY_COMPARE(fake.received(), QByteArray("\x00\x02", 2));
        QSignalSpy received(port.get(), &SerialPort::dataReceived);
        fake.send("\x17");
        QTRY_COMPARE(received.size(), 1);
        QCOMPARE(received[0][0].toByteArray(), QByteArray("\x17"));
        port->close(true);
    }

    void stalledWriteFailsInBoundedTime() {
        FakeKeyer fake;
        QString error;
        auto port = SerialPort::open(fake.path, false, &error);
        fake.stallWithFullBuffer();
        QElapsedTimer clock;
        clock.start();
        QVERIFY(!port->write("TEST"));
        QVERIFY(clock.elapsed() < 1000);
        port->close(true);
    }

    void briefStallRecovers() {
        FakeKeyer fake;
        QString error;
        auto port = SerialPort::open(fake.path, false, &error);
        fake.stallWithFullBuffer();
        std::thread reader([&fake] {
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            fake.unstall();
        });
        const bool written = port->write("E");
        reader.join();
        QVERIFY(written);
        port->close(true);
    }

    void closeIsBoundedWhenStalled() {
        FakeKeyer fake;
        QString error;
        auto port = SerialPort::open(fake.path, false, &error);
        fake.stallWithFullBuffer();
        QElapsedTimer clock;
        clock.start();
        const bool sentEverything = port->closeReporting(false);
        QVERIFY(clock.elapsed() < 2000);
#ifdef __APPLE__
        // A Linux pseudo-terminal reports its output drained even when nothing has read it.
        QVERIFY(!sentEverything);  // output had to be thrown away
#else
        Q_UNUSED(sentEverything);
#endif
        QVERIFY(!port->isOpen());
    }

    void cleanCloseDeliversLastBytesAndMovesOffOf1200Baud() {
        FakeKeyer fake;
        QString error;
        auto port = SerialPort::open(fake.path, false, &error);
        QVERIFY(port->write(QByteArray("\x0B\x00\x00\x03", 4)));
        QVERIFY(port->closeReporting(false));
        // Waits, because Linux reports the output drained before the fake keyer has read it.
        QTRY_COMPARE(fake.received(), QByteArray("\x0B\x00\x00\x03", 4));
        // So that lowering DTR at 1200 baud can't reboot an RP2040 into its bootloader.
        termios settings = fake.settings();
        QCOMPARE(cfgetospeed(&settings), speed_t(B9600));
    }

    void unpluggingIsReported() {
        FakeKeyer fake;
        QString error;
        auto port = SerialPort::open(fake.path, false, &error);
        QSignalSpy lost(port.get(), &SerialPort::lost);
        fake.unplug();
        QTRY_COMPARE(lost.size(), 1);
        QVERIFY(!port->isOpen());
    }

    void explainsMissingPermission() {
        if (geteuid() == 0) QSKIP("File permissions don't apply to root.");
        QTemporaryDir dir;
        const QString path = dir.filePath("locked");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        file.setPermissions(QFileDevice::Permissions());
        QString error;
        QVERIFY(!SerialPort::open(path, false, &error));
        QVERIFY2(error.contains("permission"), qPrintable(error));
    }
};

QTEST_GUILESS_MAIN(SerialPortTest)
#include "SerialPortTest.moc"
