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
        settings->updateMacro(9, {"HI", "HI OM"});
        settings.reset();

        auto again = open();
        QCOMPARE(again->myCall(), QString("VE3/W1AW/P"));
        QCOMPARE(again->grid(), QString("FN31PR"));
        QVERIFY(again->twoStopBits());
        QCOMPARE(again->port(), QString("/dev/ttyACM0"));
        QCOMPARE(again->appearance(), Appearance::Dark);
        QCOMPARE(again->macros()[9], Macro({"HI", "HI OM"}));
        QCOMPARE(again->macros()[0], starterMacros()[0]);
    }
};

QTEST_GUILESS_MAIN(SettingsTest)
#include "SettingsTest.moc"
