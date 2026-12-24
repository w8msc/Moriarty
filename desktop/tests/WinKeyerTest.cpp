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

    /// The speeds seen while turning the knob from one end to the other and back.
    QList<int> sweep(int lowest, int highest) {
        QList<int> speeds;
        auto turnTo = [&](int exact) {
            reply({0x80 | (exact - lowest)});
            if (speeds.isEmpty() || speeds.last() != state().wpm) speeds << state().wpm;
        };
        for (int exact = lowest; exact <= highest; ++exact) turnTo(exact);
        for (int exact = highest; exact >= lowest; --exact) turnTo(exact);
        return speeds;
    }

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
        QCOMPARE(port->received, bytes({0x0E, 0x04, 0x02, 25, 0x05, 5, 35, 0, 0x09, 0x07, 0x15}));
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

    void speedKnobSetsTheSpeed() {
        connected();
        reply({0x80});  // fully down
        QCOMPARE(state().wpm, 5);
        reply({0xA3});  // fully up
        QCOMPARE(state().wpm, 40);
        reply({0xA3});  // no change, nothing to send
        reply({0xBF});  // out of range
        QCOMPARE(state().wpm, 40);
        QCOMPARE(port->received, bytes({2, 5, 2, 40}));
        QVERIFY(state().sentText.isEmpty());
        keyer->setWpm(55);  // the app can still go past the knob
        QCOMPARE(state().wpm, 55);
    }

    void knobMovesByTheInterval_data() {
        QTest::addColumn<int>("interval");
        QTest::addColumn<int>("lowest");
        QTest::addColumn<int>("highest");
        QTest::addColumn<QList<int>>("up");
        QTest::newRow("1") << 1 << 5 << 10 << bytes({5, 6, 7, 8, 9, 10});
        QTest::newRow("2") << 2 << 5 << 40
                           << bytes({5, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32, 34, 36, 38, 40});
        QTest::newRow("3") << 3 << 5 << 20 << bytes({5, 9, 12, 15, 18, 20});
        QTest::newRow("4") << 4 << 5 << 22 << bytes({5, 8, 12, 16, 20, 22});
        QTest::newRow("5") << 5 << 5 << 40 << bytes({5, 10, 15, 20, 25, 30, 35, 40});
        QTest::newRow("uneven ends") << 5 << 12 << 33 << bytes({12, 15, 20, 25, 30, 33});
    }

    void knobMovesByTheInterval() {
        QFETCH(int, interval);
        QFETCH(int, lowest);
        QFETCH(int, highest);
        QFETCH(QList<int>, up);
        connected();
        keyer->setKnobInterval(interval);
        keyer->setKnobRange(lowest, highest);
        QList<int> expected = up;
        for (qsizetype i = up.size() - 2; i >= 0; --i) expected << up[i];
        QCOMPARE(sweep(lowest, highest), expected);
    }

    void knobReachesItsEndsWhenItStopsShort() {
        connected();
        keyer->setKnobRange(10, 40);
        reply({0x80 | 10});
        QCOMPARE(state().wpm, 20);
        reply({0x80 | 1});  // 11, as seen from a Mortty turned all the way down
        QCOMPARE(state().wpm, 10);
        reply({0x80 | 2});
        QCOMPARE(state().wpm, 12);
        reply({0x80 | 29});
        QCOMPARE(state().wpm, 40);
        keyer->setKnobInterval(1);  // every speed counts
        reply({0x80 | 1});
        QCOMPARE(state().wpm, 11);
    }

    void showsEachMessageOnItsOwnLine() {
        connected();
        auto echoAll = [&] {
            for (qsizetype i = 0; i < port->received.size(); ++i) reply({port->received[i]});
            port->received.clear();
        };
        keyer->send("5NN 001 ");
        keyer->send("TU ");  // queued behind it
        echoAll();
        QCOMPARE(state().sentText, QString("5NN 001\nTU "));
        reply({0xC0});
        keyer->send("CQ TEST");
        QVERIFY(!port->received.contains('\n'));  // only on the screen
        reply({0xC4, 'C', 'Q'});
        keyer->abort();
        reply({0xC0, ' '});  // the character that was cut off
        port->received.clear();
        keyer->send("AGN ");
        echoAll();
        QCOMPARE(state().sentText, QString("5NN 001\nTU\nCQ\nAGN "));

        keyer->clearSentText();
        keyer->send("E");
        reply({0xC4, 0xC0});  // its echo was lost
        port->received.clear();
        keyer->send("TT");
        echoAll();
        keyer->send("K");
        echoAll();
        QCOMPARE(state().sentText, QString("TT\nK"));
    }

    void reportsThePaddle() {
        connected();
        QVERIFY(!state().isPaddling);
        reply({0xC2});
        QVERIFY(state().isPaddling);
        reply({0xC6});
        QVERIFY(state().isPaddling && state().isBusy);
        reply({0xC0});
        QVERIFY(!state().isPaddling && !state().isBusy);
        reply({0xC2});
        keyer->abort();
        QVERIFY(!state().isPaddling);
        reply({0xC2});
        keyer->disconnect();
        QVERIFY(!state().isPaddling);
    }

    void knobCanBeTurnedOff() {
        connected();
        QVERIFY(!state().knobWpm);
        reply({0x80 | 15});
        QCOMPARE(state().wpm, 20);
        keyer->setKnobEnabled(false);
        reply({0x80 | 25});
        QCOMPARE(state().wpm, 20);
        QCOMPARE(state().knobWpm, 30);  // still shown
        QVERIFY(state().sentText.isEmpty());
        keyer->setWpm(33);
        QCOMPARE(state().wpm, 33);
        keyer->setKnobEnabled(true);  // goes to where the knob is now
        QCOMPARE(state().wpm, 30);
        reply({0x80 | 15});
        QCOMPARE(state().wpm, 20);
    }

    void knobIgnoresSmallMoves() {
        connected();  // the interval is 2 unless set
        auto turnTo = [&](int exact) { reply({0x80 | (exact - 5)}); };
        turnTo(20);
        for (int exact : {21, 20, 19, 20, 21}) turnTo(exact);
        QCOMPARE(state().wpm, 20);
        keyer->setWpm(33);
        turnTo(19);  // a nudge doesn't undo a speed set in the app
        QCOMPARE(state().wpm, 33);
        turnTo(22);
        QCOMPARE(state().wpm, 22);
        keyer->setKnobInterval(5);
        turnTo(20);
        for (int exact : {22, 23, 22, 23, 18, 17}) turnTo(exact);  // near the halfway points
        QCOMPARE(state().wpm, 20);
    }

    void knobRangeCanChange() {
        keyer->setKnobRange(15, 30);
        QVERIFY(port->received.isEmpty());  // not connected yet
        keyer->connectTo(port);
        reply({23});
        QCOMPARE(port->received.mid(6, 4), bytes({0x05, 15, 15, 0}));
        port->received.clear();
        keyer->setKnobRange(15, 30);  // no change
        QVERIFY(port->received.isEmpty());
        keyer->setKnobRange(20, 50);
        QCOMPARE(port->received, bytes({0x05, 20, 30, 0}));
        reply({0x8A});
        QCOMPARE(state().wpm, 30);
    }

    void failedSendDisconnects() {
        connected();
        port->working = false;
        keyer->send("TEST");
        QVERIFY(!state().isConnected && !state().isSending);
        QVERIFY(state().error.has_value());
        QCOMPARE(state().queuedCount, 0);
    }

    void disconnectWhileSendingClearsTheKeyer() {
        connected();
        keyer->send("CQ");
        port->received.clear();
        keyer->disconnect();
        QCOMPARE(port->received, bytes({0x0A, 0x0B, 0, 0, 3}));
        QVERIFY(port->closed && !state().isSending);
    }

    void idleDisconnectSendsTheSame() {
        connected();
        keyer->disconnect();
        QCOMPARE(port->received, bytes({0x0A, 0x0B, 0, 0, 3}));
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
