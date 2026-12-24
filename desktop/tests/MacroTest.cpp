// Ported from android/.../MacroTest.kt; keep the two in step.

#include "Macros.h"

#include <QTest>

class MacroTest : public QObject {
    Q_OBJECT

private slots:
    void expandsFieldsAndDropsTx() {
        const Macro macro{"CQ", "CQ DE * {grid}{TX} "};
        QVERIFY(macro.sends());
        QCOMPARE(macro.expand({"W1AW", "FN31"}), QString("CQ DE W1AW FN31"));
        QVERIFY(!Macro({"A", "NAME "}).sends());
        QCOMPARE(Macro({"A", "NAME "}).expand({}), QString("NAME "));
    }

    void fillsInTheOtherStation() {
        const Macro macro{"HI", "{call} DE * TU {NAME}{TX}"};
        QVERIFY(!macro.problem());
        QCOMPARE(macro.expand({"W1AW", "", 1, "K1ABC", "Bob"}), QString("K1ABC DE W1AW TU Bob"));
        QCOMPARE(macro.missing({"W1AW", "", 1, "", "Bob"}), QString("Needs Station"));
        QCOMPARE(macro.missing({"W1AW", "", 1, "K1ABC", ""}), QString("Needs Name"));
        QVERIFY(!macro.missing({"W1AW", "", 1, "K1ABC", "Bob"}));
    }

    void leavesTagsInTheNameAlone() {
        QCOMPARE(Macro({"A", "! {NAME}"}).expand({"W1AW", "", 1, "K1ABC", "#*!"}), QString("K1ABC #*!"));
    }

    void updatesOldTags() {
        QCOMPARE(withCurrentTags("<sta> <station> TU <NAM> <Name> <GRID> DE <mycall> #<NEXT><TX>"),
                 QString("! ! TU {NAME} {NAME} {GRID} DE * #{LOG}{TX}"));
    }

    void numbersQsos() {
        const Macro exchange{"EXCH", "5NN # #{TX}"};
        QCOMPARE(exchange.expand({"", "", 7}), QString("5NN 007 007"));
        QCOMPARE(exchange.expand({"", "", 1234}), QString("5NN 1234 1234"));
        QVERIFY(!exchange.logs());
        const Macro thanks{"TU", "TU {log}DE *{TX}"};
        QVERIFY(thanks.logs());
        QCOMPARE(thanks.expand({"W1AW", "", 7}), QString("TU DE W1AW"));
    }

    void blankFieldsBlockOnlyMacrosThatUseThem() {
        QCOMPARE(Macro({"A", "{mycall}"}).missing({"", "FN31"}), QString("Needs My call"));
        QCOMPARE(Macro({"A", "{GRID}"}).missing({"W1AW", ""}), QString("Needs grid square"));
        QCOMPARE(Macro({"A", "TU{LOG}{TX}"}).missing({"W1AW", ""}), QString("Needs Station"));
        QVERIFY(!Macro({"A", "73"}).missing({}));
    }

    void rejectsBadTags() {
        for (const char *bad : {"{TX} CQ", "{TX}{TX}", "{TXX}", "A < B", "<MYCALL>", "TU {LOG}", "{EXCH}"})
            QVERIFY2(Macro({"A", bad}).problem(), bad);
        for (const char *good : {"", "{TX}", "cq {mycall}{tx}", "CQ {GRID} ", "5NN #", "CQ*", "TU !{log}{TX}"})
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
