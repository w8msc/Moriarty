package com.w8msc.moriarty

import org.junit.Assert.*
import org.junit.Test

class MacroTest {
    @Test fun expandsFieldsAndDropsTx() {
        val macro = Macro("CQ", "CQ DE * {grid}{TX} ")
        assertTrue(macro.sends)
        assertEquals("CQ DE W1AW FN31", macro.expand(MacroValues("W1AW", "FN31")))
        assertFalse(Macro("A", "NAME ").sends)
        assertEquals("NAME ", Macro("A", "NAME ").expand(MacroValues()))
    }

    @Test fun blankFieldsBlockOnlyMacrosThatUseThem() {
        assertEquals("Needs My call", Macro("A", "{mycall}").missing(MacroValues("", "FN31")))
        assertEquals("Needs grid square", Macro("A", "{GRID}").missing(MacroValues("W1AW", "")))
        assertEquals("Needs Station", Macro("A", "TU{LOG}{TX}").missing(MacroValues("W1AW")))
        assertNull(Macro("A", "73").missing(MacroValues()))
    }

    @Test fun fillsInTheOtherStation() {
        val macro = Macro("HI", "{call} DE * TU {NAME} #{LOG}{TX}")
        assertTrue(macro.logs)
        assertEquals("K1ABC DE W1AW TU BOB 007", macro.expand(MacroValues("W1AW", "", 7, "K1ABC", "BOB")))
        assertEquals("Needs Station", macro.missing(MacroValues("W1AW", name = "BOB")))
        assertEquals("Needs Name", macro.missing(MacroValues("W1AW", station = "K1ABC")))
        assertEquals("1234", qsoNumberText(1234))
    }

    @Test fun updatesOldTags() =
        assertEquals(
            "! ! TU {NAME} {NAME} {GRID} DE * #{LOG}{TX}",
            withCurrentTags("<sta> <station> TU <NAM> <Name> <GRID> DE <mycall> #<NEXT><TX>"),
        )

    @Test fun leavesTagsInTheNameAlone() =
        assertEquals("K1ABC #*!", Macro("A", "! {NAME}").expand(MacroValues("W1AW", "", 1, "K1ABC", "#*!")))

    @Test fun rejectsBadTags() {
        for (bad in listOf("{TX} CQ", "{TX}{TX}", "{TXX}", "A < B", "TU{LOG}", "<MYCALL>", "{EXCH}")) {
            assertNotNull(bad, Macro("A", bad).problem())
        }
        for (good in listOf("", "{TX}", "cq {mycall}{tx}", "CQ {GRID} ", "{call} 5NN #{TX}", "TU {NAME}{LOG}{TX}")) {
            assertNull(good, Macro("A", good).problem())
        }
    }

    @Test fun startersAreValid() {
        assertEquals(10, STARTER_MACROS.size)
        STARTER_MACROS.forEach {
            assertNull(it.problem())
            assertTrue(it.label.length <= Macro.MAX_LABEL)
        }
    }

    @Test fun joinsWithOneSpace() {
        assertEquals("K1ABC DE", joinText("K1ABC", "DE"))
        assertEquals("K1ABC DE", joinText("K1ABC ", "DE"))
        assertEquals("K1ABC DE", joinText("K1ABC", " DE"))
        assertEquals("DE", joinText("", "DE"))
        assertEquals("K1ABC", joinText("K1ABC", ""))
    }

    @Test fun checksCallAndGrid() {
        for (good in listOf("W1AW", "VE3/W1AW/P", "GB100RSGB")) assertTrue(isValidCall(good))
        for (bad in listOf("", "/P", "W1 AW", "W1AW/")) assertFalse(isValidCall(bad))
        for (good in listOf("FN31", "FN31PR")) assertTrue(isValidGrid(good))
        for (bad in listOf("FN3", "SN31", "FN31P", "FN31YA")) assertFalse(isValidGrid(bad))
    }

    @Test fun ignoresStrayTaps() {
        val guard = TapGuard()
        assertEquals(TapGuard.Action.SEND, guard.tap(1000))
        guard.update(true, 1010)
        assertEquals(TapGuard.Action.IGNORE, guard.tap(1200))
        assertEquals(TapGuard.Action.STOP, guard.tap(1400))
        guard.update(false, 1500)
        assertEquals(TapGuard.Action.IGNORE, guard.tap(1900))
        assertEquals(TapGuard.Action.SEND, guard.tap(2100))
    }

    @Test fun ignoresQuickRepeatOfTheSameMacro() {
        val guard = TapGuard()
        assertTrue(guard.macro(0, 1000))
        assertFalse(guard.macro(0, 1300))
        assertTrue(guard.macro(1, 1350))
        assertTrue(guard.macro(1, 1900))
    }
}
