// Ported from android/.../WinKeyerTest.kt; keep the two in step.

#include "WinKeyer.h"

#include <QTest>
#include <list>

namespace {

class FakePort : public KeyerPort {
public:
    QList<int> received;
    bool working = true;
    bool closed = false;

    bool write(const QByteArray &bytes) override {
        if (working)
            for (char byte : bytes) received << static_cast<unsigned char>(byte);
        return working;
    }
    void close(bool) override { closed = true; }

    QString text() const {
        QString result;
        for (int byte : received) result += QChar(byte);
        return result;
    }
};

class Clock : public Scheduler {
public:
    std::function<void()> after(int millis, std::function<void()> block) override {
        auto timer = std::make_shared<Timer>(Timer{now + millis, std::move(block)});
        timers.push_back(timer);
        return [this, timer] { timers.remove(timer); };
    }
    void advance(int millis) {
        now += millis;
        const auto due = timers;
        for (const auto &timer : due) {
            if (timer->at > now) continue;
            const auto before = timers.size();
            timers.remove(timer);
            if (timers.size() < before) timer->block();
        }
    }

private:
    struct Timer {
        qint64 at;
        std::function<void()> block;
    };
    std::list<std::shared_ptr<Timer>> timers;
    qint64 now = 0;
};

QList<int> bytes(std::initializer_list<int> values) { return QList<int>(values); }

}  // namespace

class WinKeyerTest : public QObject {
    Q_OBJECT

    std::unique_ptr<Clock> clock;
    std::unique_ptr<WinKeyer> keyer;
    std::shared_ptr<FakePort> port;

    void reply(std::initializer_list<int> values) { reply(port.get(), values); }
    void reply(const KeyerPort *from, std::initializer_list<int> values) {
        QByteArray data;
        for (int value : values) data.append(char(value));
        keyer->onData(from, data);
    }
    void connected() {
        keyer->connectTo(port);
        reply({23});
        port->received.clear();
    }
    const KeyerState &state() { return keyer->state(); }

private slots:
    void init() {
        clock = std::make_unique<Clock>();
        keyer = std::make_unique<WinKeyer>(*clock);
        port = std::make_shared<FakePort>();
    }

    void configuresWithSerialEchoOnly() {
        keyer->connectTo(port);
        QCOMPARE(port->received, bytes({0, 2}));
        port->received.clear();
        reply({23});
        // Pin config 0x07 is the current Radio 1 mapping, unconfirmed on hardware.
        QCOMPARE(port->received, bytes({0x0E, 0x04, 0x02, 25, 0x09, 0x07, 0x15}));
        QCOMPARE(state().firmwareVersion, 23);
    }

    void strayBytesDoNotConnect() {
        keyer->connectTo(port);
        reply({0xC0, 0x90, 0x41, 0x00, 0xFF});
        QVERIFY(!state().isConnected);
        reply({23});
        QVERIFY(state().isConnected);
    }

    void timeoutReportsErrorAndSendsHostClose() {
        keyer->connectTo(port);
        clock->advance(WinKeyer::connectTimeout);
        QCOMPARE(port->received, bytes({0, 2, 0, 3}));
        QVERIFY(port->closed && !state().isConnecting);
        QVERIFY(state().error->contains("No WinKeyer"));
    }

    void oldConnectTimeoutLeavesRetryAlone() {
        keyer->connectTo(port);
        clock->advance(1200);
        keyer->disconnect();
        keyer->connectTo(std::make_shared<FakePort>());
        clock->advance(1200);
        QVERIFY(state().isConnecting);
        QVERIFY(!state().error);
    }

    void stalePortIsIgnored() {
        keyer->connectTo(port);
        keyer->disconnect();
        auto second = std::make_shared<FakePort>();
        keyer->connectTo(second);
        reply({23});
        keyer->onPortLost(port.get());
        QVERIFY(state().isConnecting && !second->closed);
    }

    void secondConnectIsRefused() {
        connected();
        auto second = std::make_shared<FakePort>();
        keyer->connectTo(second);
        QVERIFY(second->closed && state().isConnected && !port->closed);
    }

    void sendsInWindowsPacedByEcho() {
        connected();
        keyer->send("CQ CQ DE TEST");
        QCOMPARE(port->received.size(), 8);
        QCOMPARE(state().queuedCount, 13);
        for (int echoed = 0; echoed < port->received.size(); ++echoed) reply({port->received[echoed]});
        QCOMPARE(state().sentText, QString("CQ CQ DE TEST"));
        QCOMPARE(state().queuedCount, 0);
    }

    void xoffHoldsText() {
        connected();
        reply({0xC5});
        keyer->send("X");
        QVERIFY(port->received.isEmpty());
        reply({0xC4});
        QCOMPARE(port->text(), QString("X"));
    }

    void breakInHoldsTextUntilItEnds() {
        connected();
        keyer->send("ABCDEFGHIJKL");
        reply({0xC2});
        QCOMPARE(state().queuedCount, 0);
        port->received.clear();
        keyer->send("XY");
        reply({0xC6});
        QVERIFY(port->received.isEmpty());
        QCOMPARE(state().queuedCount, 2);
        reply({0xC0});
        QCOMPARE(port->text(), QString("XY"));
    }

    void stopEndsStuckBreakIn() {
        connected();
        reply({0xC2});
        keyer->abort();
        keyer->send("Z");
        QCOMPARE(port->received, bytes({0x0A, 0x0B, 0, 0x5A}));
    }

    void typographicCharactersBecomePlain() {
        connected();
        keyer->send(QString::fromUtf8("‘’“”–—"));
        QCOMPARE(port->text(), QString("''\"\"--"));
        keyer->abort();
        port->received.clear();
        keyer->send(QString::fromUtf8("A…\r\nB\tc"));
        QCOMPARE(port->text(), QString("A... B C"));
        QCOMPARE(state().droppedText, QString());
    }

    void reportsDroppedCharactersUntilNextSend() {
        connected();
        // é written as e plus a combining accent, which must be reported whole.
        keyer->send(QString::fromUtf8("a#éb#"));
        QCOMPARE(port->text(), QString("AB"));
        QCOMPARE(state().droppedText, QString::fromUtf8("#é"));
        keyer->send("c");
        QCOMPARE(state().droppedText, QString());
    }

    void sentTextIsBoundedAndKeepsTheNewest() {
        connected();
        for (int i = 0; i < WinKeyer::sentLimit; ++i) reply({'E'});
        QCOMPARE(state().sentText.size(), WinKeyer::sentLimit);
        reply({'T'});
        QCOMPARE(state().sentText.size(), WinKeyer::sentKept);
        QVERIFY(state().sentText.endsWith("EET"));
    }

    void radioChangeWhileSendingClearsFirst() {
        connected();
        keyer->send("ABCDEFGHIJKL");
        keyer->setRadio(2);
        QCOMPARE(port->received.mid(port->received.size() - 5), bytes({0x0A, 0x0B, 0, 0x09, 0x0B}));
        QCOMPARE(state().queuedCount, 0);
    }

    void speedIsLimited() {
        connected();
        keyer->setWpm(99);
        keyer->setWpm(1);
        QCOMPARE(port->received, bytes({2, 60, 2, 5}));
    }

    void failedSendDisconnects() {
        connected();
        port->working = false;
        keyer->send("TEST");
        QVERIFY(!state().isConnected && !state().isSending);
        QVERIFY(state().error.has_value());
        QCOMPARE(state().queuedCount, 0);
    }

    void quittingWhileSendingClearsTheKeyer() {
        connected();
        keyer->send("CQ");
        port->received.clear();
        keyer->suspend();
        QCOMPARE(port->received, bytes({0x0A, 0x0B, 0, 0x0B, 0, 0, 3}));
        QVERIFY(port->closed && !state().isSending);
    }

    void disconnectSendsKeyUpAndHostClose() {
        connected();
        keyer->disconnect();
        QCOMPARE(port->received, bytes({0x0B, 0, 0, 3}));
        QVERIFY(!state().error);
    }

    void progressFollowsEchoes() {
        connected();
        QVERIFY(!state().isSending);
        keyer->send("E0");  // 4 and 22 dits
        QVERIFY(state().isSending);
        QCOMPARE(state().progress, 0.0);
        reply({'E'});
        QVERIFY(qAbs(state().progress - 4.0 / 26) < 0.001);
        keyer->send("0");
        QVERIFY(qAbs(state().progress - 4.0 / 48) < 0.001);
        reply({'0', '0'});
        QVERIFY(!state().isSending);
        QCOMPARE(state().progress, 0.0);
    }

    void staysSendingUntilTheLastCharacterIsKeyed() {
        connected();
        keyer->send("E");
        reply({0xC4});
        reply({'E'});
        QVERIFY(state().isSending);
        QCOMPARE(state().progress, 1.0);
        reply({0xC0});
        QVERIFY(!state().isSending);
    }

    void paddleAloneIsNotSending() {
        connected();
        reply({0xC6});
        QVERIFY(state().isBusy && !state().isSending);
    }

    void stopAndBreakInEndSending() {
        connected();
        reply({0xC4});
        keyer->send("CQ");
        keyer->abort();
        QVERIFY(!state().isSending);
        keyer->send("CQ");
        reply({0xC6});
        QVERIFY(!state().isSending);
    }

    void everySendableCharacterHasALength() {
        connected();
        keyer->send("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ./?=+-,'\"():;@");
        QCOMPARE(state().droppedText, QString());
        QCOMPARE(state().queuedCount, 51);
    }
};

QTEST_GUILESS_MAIN(WinKeyerTest)
#include "WinKeyerTest.moc"
