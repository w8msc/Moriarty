#include "Adif.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

class AdifTest : public QObject {
    Q_OBJECT

    const QDateTime time{QDate(2026, 12, 23), QTime(20, 5, 9), QTimeZone::utc()};

private slots:
    void writesAllFields() {
        const Qso qso{"K1ABC/P", "Bob", time, "20m", "599", "579", 7, "012", "W1AW", "FN31"};
        QCOMPARE(adifRecord(qso),
                 QByteArray("<CALL:7>K1ABC/P <QSO_DATE:8>20261223 <TIME_ON:6>200509 <BAND:3>20m <MODE:2>CW "
                            "<RST_SENT:3>599 <RST_RCVD:3>579 <NAME:3>Bob <STX:1>7 <SRX:2>12 "
                            "<STATION_CALLSIGN:4>W1AW <MY_GRIDSQUARE:4>FN31 <EOR>\n"));
    }

    void leavesOutBlankFieldsAndUsesUtc() {
        const QDateTime local(QDate(2026, 12, 23), QTime(22, 30), QTimeZone(-5 * 3600));
        QCOMPARE(adifRecord({.station = "K1ABC", .time = local, .band = "40m"}),
                 QByteArray("<CALL:5>K1ABC <QSO_DATE:8>20261224 <TIME_ON:6>033000 <BAND:3>40m <MODE:2>CW <EOR>\n"));
    }

    void keepsToAsciiWithRightLengths() {
        const QByteArray record =
            adifRecord({.station = "K1ABC", .name = QStringLiteral("José ☺"), .time = time, .exchangeReceived = "4A MI"});
        QVERIFY(record.contains("<NAME:4>Jose "));
        QVERIFY(record.contains("<SRX_STRING:5>4A MI "));
    }

    void appendsAfterOneHeader() {
        QTemporaryDir dir;
        const QString path = dir.filePath("log.adi");
        QVERIFY(!appendToLog(path, {.station = "K1ABC", .time = time}));
        QVERIFY(!appendToLog(path, {.station = "K2DEF", .time = time}));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray text = file.readAll();
        QCOMPARE(text.count("<EOH>"), 1);
        QCOMPARE(text.count("<EOR>"), 2);
        QVERIFY(text.indexOf("<EOH>") < text.indexOf("K1ABC") && text.indexOf("K1ABC") < text.indexOf("K2DEF"));
    }

    void reportsProblems() {
        QTemporaryDir dir;
        QVERIFY(appendToLog(dir.filePath("missing/log.adi"), {.station = "K1ABC"})->contains("doesn't exist"));
        QVERIFY(appendToLog(dir.path(), {.station = "K1ABC"}));  // a folder, not a file
    }
};

QTEST_GUILESS_MAIN(AdifTest)
#include "AdifTest.moc"
