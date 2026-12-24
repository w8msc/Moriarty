#include "AppSettings.h"

#include <QTemporaryDir>
#include <QTest>

class SettingsTest : public QObject {
    Q_OBJECT

private slots:
    void areCheckedAndSaved() {
        QTemporaryDir dir;
        const QString file = dir.filePath("settings.ini");
        auto open = [&] {
            return std::make_unique<AppSettings>(std::make_unique<QSettings>(file, QSettings::IniFormat));
        };

        auto settings = open();
        QVERIFY(settings->updateCall("ve3/w1aw/p"));
        QVERIFY(!settings->updateCall("W1AW/"));
        QVERIFY(settings->updateGrid("fn31pr"));
        QVERIFY(!settings->updateGrid("SN31"));
        QVERIFY(!settings->updateGrid("FN31P"));
        settings->setTwoStopBits(true);
        settings->setPort("/dev/ttyACM0");
        QCOMPARE(settings->appearance(), Appearance::System);
        settings->setAppearance(Appearance::Dark);
        QCOMPARE(settings->knobLowest(), 5);
        QCOMPARE(settings->knobHighest(), 40);
        QVERIFY(settings->setKnobRange(12, 35));
        QVERIFY(!settings->setKnobRange(4, 35));
        QVERIFY(!settings->setKnobRange(12, 61));
        QVERIFY(!settings->setKnobRange(20, 20));
        QCOMPARE(settings->knobInterval(), 2);
        QVERIFY(settings->setKnobInterval(3));
        QVERIFY(!settings->setKnobInterval(0));
        QVERIFY(!settings->setKnobInterval(6));
        QVERIFY(settings->knobEnabled());
        settings->setKnobEnabled(false);
        QCOMPARE(settings->qsoNumber(), 1);
        QVERIFY(settings->setQsoNumber(42));
        QVERIFY(!settings->setQsoNumber(0));
        QVERIFY(!settings->setQsoNumber(10000));
        QCOMPARE(settings->logName(), QString("moriarty.adi"));
        QVERIFY(!settings->logFolder().isEmpty() && settings->band().isEmpty());
        QVERIFY(settings->setLogName("contest"));
        for (const char *bad : {"", " ", "a/b", "..", "a:b"}) QVERIFY2(!settings->setLogName(bad), bad);
        settings->setLogFolder("/tmp/logs");
        settings->setBand("40m");
        settings->updateMacro(9, {"HI", "HI OM"});
        settings->updateMacro(8, {"OLD", "<STA> <NAM>"});  // the tags' first names
        settings.reset();

        auto again = open();
        QCOMPARE(again->myCall(), QString("VE3/W1AW/P"));
        QCOMPARE(again->grid(), QString("FN31PR"));
        QVERIFY(again->twoStopBits());
        QCOMPARE(again->port(), QString("/dev/ttyACM0"));
        QCOMPARE(again->appearance(), Appearance::Dark);
        QCOMPARE(again->knobLowest(), 12);
        QCOMPARE(again->knobHighest(), 35);
        QCOMPARE(again->knobInterval(), 3);
        QVERIFY(!again->knobEnabled());
        QCOMPARE(again->qsoNumber(), 42);
        QCOMPARE(again->macros()[8].message, QString("! {NAME}"));
        QCOMPARE(again->logPath(), QString("/tmp/logs/contest.adi"));
        QCOMPARE(again->band(), QString("40m"));
        QCOMPARE(again->macros()[9], Macro({"HI", "HI OM"}));
        QCOMPARE(again->macros()[0], starterMacros()[0]);
    }
};

QTEST_GUILESS_MAIN(SettingsTest)
#include "SettingsTest.moc"
