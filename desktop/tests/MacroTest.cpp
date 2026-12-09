// Ported from android/.../MacroTest.kt; keep the two in step.

#include "Macros.h"

#include <QTest>

class MacroTest : public QObject {
    Q_OBJECT

private slots:
    void expandsFieldsAndDropsTx() {
        const Macro macro{"CQ", "CQ DE <MYCALL> <grid><TX> "};
        QVERIFY(macro.sends());
        QCOMPARE(macro.expand("W1AW", "FN31"), QString("CQ DE W1AW FN31"));
        QVERIFY(!Macro({"A", "NAME "}).sends());
        QCOMPARE(Macro({"A", "NAME "}).expand("", ""), QString("NAME "));
    }

    void blankFieldsBlockOnlyMacrosThatUseThem() {
        QCOMPARE(Macro({"A", "<mycall>"}).missing("", "FN31"), QString("Needs My call"));
        QCOMPARE(Macro({"A", "<GRID>"}).missing("W1AW", ""), QString("Needs grid square"));
        QVERIFY(!Macro({"A", "73"}).missing("", ""));
    }

    void rejectsBadTags() {
        for (const char *bad : {"<TX> CQ", "<TX><TX>", "<TXX>", "A < B", "CQ#"})
            QVERIFY2(Macro({"A", bad}).problem(), bad);
        for (const char *good : {"", "<TX>", "cq <mycall><tx>", "CQ <GRID> "})
            QVERIFY2(!Macro({"A", good}).problem(), good);
    }

    void startersAreValid() {
        QCOMPARE(starterMacros().size(), 10);
        for (const Macro &macro : starterMacros()) {
            QVERIFY(!macro.problem());
            QVERIFY(macro.label.size() <= Macro::maxLabel);
        }
    }

    void joinsWithOneSpace() {
        QCOMPARE(joinText("K1ABC", "DE"), QString("K1ABC DE"));
        QCOMPARE(joinText("K1ABC ", "DE"), QString("K1ABC DE"));
        QCOMPARE(joinText("K1ABC", " DE"), QString("K1ABC DE"));
        QCOMPARE(joinText("", "DE"), QString("DE"));
        QCOMPARE(joinText("K1ABC", ""), QString("K1ABC"));
    }

    void checksCallAndGrid() {
        for (const char *good : {"W1AW", "VE3/W1AW/P", "GB100RSGB"}) QVERIFY2(isValidCall(good), good);
        for (const char *bad : {"", "/P", "W1 AW", "W1AW/"}) QVERIFY2(!isValidCall(bad), bad);
        for (const char *good : {"FN31", "FN31PR"}) QVERIFY2(isValidGrid(good), good);
        for (const char *bad : {"FN3", "SN31", "FN31P", "FN31YA"}) QVERIFY2(!isValidGrid(bad), bad);
    }

    void ignoresStrayTaps() {
        TapGuard guard;
        QCOMPARE(guard.tap(1000), TapGuard::Action::Send);
        guard.update(true, 1010);
        QCOMPARE(guard.tap(1200), TapGuard::Action::Ignore);
        QCOMPARE(guard.tap(1400), TapGuard::Action::Stop);
        guard.update(false, 1500);
        QCOMPARE(guard.tap(1900), TapGuard::Action::Ignore);
        QCOMPARE(guard.tap(2100), TapGuard::Action::Send);
    }

    void ignoresQuickRepeatOfTheSameMacro() {
        TapGuard guard;
        QVERIFY(guard.macro(0, 1000));
        QVERIFY(!guard.macro(0, 1300));
        QVERIFY(guard.macro(1, 1350));
        QVERIFY(guard.macro(1, 1900));
    }
};

QTEST_GUILESS_MAIN(MacroTest)
#include "MacroTest.moc"
