package com.w8msc.moriarty

import android.os.SystemClock
import android.view.KeyEvent
import androidx.compose.ui.test.*
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.lifecycle.Lifecycle
import java.util.concurrent.CopyOnWriteArrayList
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

private const val SMALL = "w320dp-h470dp-mdpi"

/** Runs the real activity in a simulated Android, with a fake port in place of USB. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], qualifiers = "w411dp-h891dp-420dpi")
class AppTest {
    @get:Rule val rule = createAndroidComposeRule<MainActivity>()
    private val controller get() = (rule.activity.application as MoriartyApp).controller
    private val received = CopyOnWriteArrayList<Int>()
    @Volatile private var working = true
    private val port = object : KeyerPort {
        override fun write(bytes: ByteArray): Boolean {
            if (working) bytes.forEach { received += it.toInt() and 0xFF }
            return working
        }
        override fun close(discardingOutput: Boolean) {}
    }

    private fun connect() {
        controller.post { it.connect(port); it.onData(port, byteArrayOf(23)) }
        rule.waitUntil(5000) { controller.state.value.isConnected && received.size == 13 }
        received.clear()
    }

    private fun text(bytes: List<Int>) = String(bytes.map { it.toChar() }.toCharArray())

    private fun menu(item: String) {
        rule.onNodeWithContentDescription("Menu").performClick()
        rule.onNodeWithText(item).performClick()
    }

    private fun box() = rule.onNodeWithText("Text to send")

    @Test fun controlsFollowTheConnection() {
        rule.onNodeWithText("No keyer found").assertExists()
        rule.onNodeWithText("Connect").assertIsNotEnabled()
        rule.onNodeWithText("Tune").assertDoesNotExist()
        box().performTextInput("TEST")  // can be typed before connecting
        rule.onNodeWithText("Send").assertIsNotEnabled()
        connect()
        rule.onNodeWithText("Send").assertIsEnabled()
        rule.onNodeWithText("WinKeyer 2.3").assertExists()
    }

    @Test fun sendButtonBecomesStop() {
        connect()
        box().performTextInput("CQ")
        rule.onNodeWithText("Send").performClick()
        rule.waitUntil(5000) { text(received) == "CQ " }
        rule.waitUntil(5000) { controller.state.value.isSending }
        rule.onNodeWithText("3 left").assertExists()
        received.clear()
        box().performTextInput("NEXT")
        SystemClock.setCurrentTimeMillis(SystemClock.uptimeMillis() + 1000)
        rule.onNodeWithText("Stop").performClick()
        rule.waitUntil(5000) { received.toList() == listOf(0x0A, 0x0B, 0) }
        rule.onNodeWithText("Send").performClick()  // too soon after Stop
        rule.waitForIdle()
        assertEquals(3, received.size)
        rule.onNodeWithText("NEXT").assertExists()
    }

    @Test fun macrosFillOrSend() {
        rule.onNodeWithText("CQ").assertIsNotEnabled()
        rule.onNodeWithText("NAME").performClick()
        rule.onNodeWithText("NAME ").assertExists()
        rule.runOnUiThread { assertTrue(controller.settings.updateCall("w1aw")) }
        rule.onNodeWithText("DE").assertIsNotEnabled()  // not connected
        connect()
        rule.onNodeWithText("DE").performClick()
        rule.waitUntil(5000) { text(received) == "NAME DE " }  // the first window of 8
        assertEquals("NAME DE W1AW K ".length, controller.state.value.queuedCount)
    }

    /** Keeps the log in memory. */
    private class FakeLog : LogFile {
        val records = CopyOnWriteArrayList<String>()
        @Volatile var problem: String? = null
        override fun append(folder: String?, name: String, header: String, record: String) {
            problem?.let { throw java.io.IOException(it) }
            records += record
        }
    }

    private fun logged(log: FakeLog, call: String): String {
        val before = log.records.size
        rule.onNodeWithText("Station").performTextInput(call)
        rule.onNodeWithText("Log").performClick()
        rule.waitUntil(5000) { log.records.size > before && controller.contact.station.isEmpty() }
        return log.records.last()
    }

    private fun tapMacro(label: String) {
        SystemClock.setCurrentTimeMillis(SystemClock.uptimeMillis() + 1000)
        rule.onNodeWithText(label).performClick()
        rule.waitForIdle()
    }

    @Test fun macrosUseTheStationAndName() {
        rule.runOnUiThread { controller.settings.updateMacro(0, Macro("HI", "! GM {NAME}")) }
        rule.onNodeWithText("HI").assertIsNotEnabled()
        rule.onNodeWithText("Station").performTextInput("k1abc /p!")
        rule.onNodeWithText("K1ABC/P").assertExists()
        rule.onNodeWithText("Name").performTextInput("Bob")
        rule.onNodeWithText("HI").performClick()
        rule.onNodeWithText("K1ABC/P GM Bob").assertExists()
        rule.onNodeWithText("Clear").performClick()
        rule.onNodeWithText("HI").assertIsNotEnabled()
        rule.onNodeWithText("K1ABC/P GM Bob").assertExists()  // left alone
        rule.onNodeWithText("Clear").assertIsNotEnabled()
    }

    @Test fun logsContacts() {
        val log = FakeLog()
        controller.logFile = log
        rule.onNodeWithText("Log").assertIsNotEnabled()
        rule.onNodeWithText("Station").performTextInput("K1ABC")
        rule.onNodeWithText("Log").performClick()
        rule.onNodeWithText("Choose the band first.").assertExists()
        rule.onNodeWithText("OK").performClick()
        rule.onNodeWithText("Clear").performClick()
        rule.onNodeWithText("Band").performClick()
        rule.onNodeWithText("20m").performClick()
        rule.runOnUiThread {
            controller.settings.updateMacro(0, Macro("EXCH", "5NN #{TX}"))
            controller.settings.updateMacro(1, Macro("TU", "TU{LOG}{TX}"))
        }
        connect()

        assertFalse("<STX" in logged(log, "K1ABC"))  // no number was sent
        assertEquals(1, controller.settings.qsoNumber)
        rule.onNodeWithText("Logged K1ABC on 20m").assertExists()

        tapMacro("EXCH")
        rule.onNodeWithText("Exch rcvd").performTextInput("045")
        val second = logged(log, "K2DEF")
        assertTrue(second, "<STX:1>1 <SRX:2>45 " in second)
        assertEquals(2, controller.settings.qsoNumber)
        rule.onNodeWithText("TU").assertIsNotEnabled()  // nobody to log

        tapMacro("EXCH")
        rule.onNodeWithText("Station").performTextInput("K3GHI")
        tapMacro("TU")  // {LOG} does what the Log button does
        rule.waitUntil(5000) { log.records.size == 3 && controller.contact.station.isEmpty() }
        assertTrue(log.records.last(), "<CALL:5>K3GHI" in log.records.last() && "<STX:1>2 " in log.records.last())
        assertEquals(3, controller.settings.qsoNumber)
        rule.onNodeWithText("Next QSO 003").assertExists()
    }

    @Test fun keepsTheContactIfItCantBeSaved() {
        val log = FakeLog().apply { problem = "disk full" }
        controller.logFile = log
        rule.runOnUiThread { controller.settings.updateBand("40m") }
        rule.onNodeWithText("Station").performTextInput("K1ABC")
        rule.onNodeWithText("Log").performClick()
        rule.waitUntil(5000) { controller.logProblem != null }
        rule.onNodeWithText("disk full", substring = true).assertExists()
        rule.onNodeWithText("OK").performClick()
        rule.onNodeWithText("K1ABC").assertExists()
        rule.onNodeWithText("Log").assertIsEnabled()
    }

    @Test @Config(qualifiers = SMALL)
    fun qsoNumberCanBeSet() {
        rule.onNodeWithText("Next QSO 001").performScrollTo().performClick()
        rule.onNodeWithText("Number").performTextReplacement("0")
        rule.onNodeWithText("Save").assertIsNotEnabled()
        rule.onNodeWithText("Number").performTextReplacement("42")
        rule.onNodeWithText("Save").performClick()
        rule.onNodeWithText("Next QSO 042").assertExists()
    }

    @Test fun logSettingsAreSaved() {
        menu("Settings")
        rule.onNodeWithText("File name (ADIF)").performScrollTo().performTextReplacement("a/b")
        rule.onNodeWithText("Not saved", substring = true).assertExists()
        rule.onNodeWithText("File name (ADIF)").performTextReplacement("contest")
        rule.onNodeWithText("Contacts are saved in Documents, in contest.adi").assertExists()
        rule.runOnUiThread {
            controller.settings.updateBand("40m")
            controller.settings.updateQsoNumber(7)
            controller.settings.updateMacro(8, Macro("OLD", "<STA> <NAM>"))  // the tags' first names
        }
        val again = AppSettings(rule.activity.getSharedPreferences("settings", 0))
        assertEquals("! {NAME}", again.macros[8].message)
        assertEquals(listOf("contest.adi", "40m", 7), listOf(again.logName, again.band, again.qsoNumber))
    }

    /** About what's left of a Pixel 9a's screen above the keyboard. */
    @Test @Config(qualifiers = "w411dp-h540dp-420dpi")
    fun stopStaysInReachAboveTheKeyboard() {
        connect()
        rule.onNodeWithText("Station").performScrollTo().performTextInput("K1ABC")
        rule.onNodeWithText("CQ").assertIsDisplayed()
        box().performTextInput("TEST")
        rule.onNodeWithText("Send").assertIsDisplayed().performClick()
        rule.waitUntil(5000) { controller.state.value.isSending }
        rule.onNodeWithText("Stop").assertIsDisplayed()
        rule.onNodeWithText("Log").performScrollTo().assertIsDisplayed()
    }

    @Test fun settingsOpenWhileSending() {
        connect()
        box().performTextInput("CQ")
        rule.onNodeWithText("Send").performClick()
        rule.waitUntil(5000) { controller.state.value.isSending }
        menu("Settings")
        rule.onNodeWithText("Disconnect to change these.").assertExists()
        rule.onNodeWithText("My call").performTextInput("W1AW/")
        rule.onNodeWithText("Not saved", substring = true).assertExists()
        rule.onNodeWithText("My call").performTextInput("P")
        rule.waitForIdle()
        assertEquals("W1AW/P", controller.settings.myCall)
        assertTrue(controller.state.value.isSending)
        rule.onNodeWithContentDescription("Back").performClick()
        rule.onNodeWithText("Stop").assertExists()
    }

    // On a larger simulated screen, Robolectric measures a dialog with a text box forever.
    @Test @Config(qualifiers = SMALL)
    fun macroCanBeEdited() {
        menu("Settings")
        rule.onNodeWithText("QRZ").performScrollTo().performClick()
        rule.onNodeWithText("Label").performTextReplacement("HI")
        rule.onNodeWithText("Station and Name boxes", substring = true).assertExists()
        rule.onNodeWithText("Message").performTextReplacement("HI{TXX}")
        rule.onNodeWithText("Save").assertIsNotEnabled()
        rule.onNodeWithText("Message").performTextReplacement("HI OM")
        rule.onNodeWithText("Save").performClick()
        assertEquals(Macro("HI", "HI OM"), controller.settings.macros[9])
        val prefs = rule.activity.getSharedPreferences("settings", 0)
        assertEquals(Macro("HI", "HI OM"), AppSettings(prefs).macros[9])
    }

    @Test fun appearanceIsChosenAndSaved() {
        assertEquals(Appearance.SYSTEM, controller.settings.appearance)
        menu("Settings")
        rule.onNodeWithText("Dark").performScrollTo().performClick()
        assertEquals(Appearance.DARK, controller.settings.appearance)
        val prefs = rule.activity.getSharedPreferences("settings", 0)
        assertEquals(Appearance.DARK, AppSettings(prefs).appearance)
        rule.onNodeWithText("Light").performScrollTo().performClick()
        assertEquals(Appearance.LIGHT, AppSettings(prefs).appearance)
    }

    @Test fun leavingTheAppReleasesTheKey() {
        connect()
        rule.activityRule.scenario.moveToState(Lifecycle.State.CREATED)
        assertEquals(listOf(0x0A, 0x0B, 0, 0, 3), received.toList())
        assertFalse(controller.state.value.isConnected)
    }

    @Test fun rotationKeepsTheConnection() {
        connect()
        rule.activityRule.scenario.recreate()
        assertTrue(controller.state.value.isConnected)
        assertEquals(emptyList<Int>(), received.toList())
    }

    @Test fun warningIsStillThereOnReturn() {
        connect()
        working = false
        rule.activityRule.scenario.moveToState(Lifecycle.State.CREATED)
        rule.activityRule.scenario.moveToState(Lifecycle.State.RESUMED)
        rule.onNodeWithText("Lost contact", substring = true).assertExists()
    }

    @Test fun escapeStopsSending() {
        connect()
        rule.runOnUiThread {
            rule.activity.dispatchKeyEvent(KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ESCAPE))
        }
        rule.waitUntil(5000) { received.toList() == listOf(0x0A, 0x0B, 0) }
    }

    private fun reply(vararg bytes: Int) =
        controller.post { it.onData(port, ByteArray(bytes.size) { i -> bytes[i].toByte() }) }

    private fun waitFor(description: String) =
        rule.waitUntil(5000) { rule.onAllNodesWithContentDescription(description).fetchSemanticsNodes().isNotEmpty() }

    private fun stopIsInReach() {
        connect()
        box().assertIsDisplayed().performTextInput("TEST")
        rule.onNodeWithText("Send").assertIsDisplayed().performClick()
        rule.waitUntil(5000) { controller.state.value.isSending }
        rule.onNodeWithText("Stop").assertIsDisplayed()
    }

    @Test @Config(qualifiers = "w1101dp-h688dp-land-186dpi")
    fun everythingFitsOnATabletOnItsSide() {
        stopIsInReach()
        for (text in listOf("Disconnect", "Radio", "Use knob", "Station", "Log", "CQ", "QRZ", "Clear Text"))
            rule.onNodeWithText(text).assertIsDisplayed()
    }

    /** With the keyboard up. At 186 dpi, as on the tablet, performScrollTo never finishes. */
    @Test @Config(qualifiers = "w1101dp-h330dp-land-mdpi")
    fun stopStaysInReachOnATabletOnItsSide() {
        stopIsInReach()
        rule.onNodeWithText("Log").performScrollTo().assertIsDisplayed()
        rule.onNodeWithText("QRZ").performScrollTo().assertIsDisplayed()
    }

    @Test @Config(qualifiers = "w891dp-h380dp-land-420dpi")
    fun stopStaysInReachOnAPhoneOnItsSide() = stopIsInReach()

    @Test fun lightsFollowTheKeyer() {
        rule.onNodeWithContentDescription("Sending off").assertExists()
        connect()
        reply(0xC2, 0xC0)  // over at once, but still seen
        waitFor("Paddle on")
        waitFor("Paddle off")
        reply(0xC4)
        waitFor("Sending on")
        controller.post { it.send("CQ") }
        waitFor("Text waiting on")
        reply(0xC0)
        waitFor("Sending off")
        waitFor("Text waiting off")
    }

    @Test fun knobCanBeSetUpAndIgnored() {
        connect()
        reply(0x80 or 15)
        rule.waitUntil(5000) { controller.state.value.knobWpm == 20 }
        rule.onNodeWithText("Use knob (20)").assertIsOn().performClick()
        rule.onNodeWithText("Use knob (20)").assertIsOff()
        reply(0x80 or 25)
        rule.waitUntil(5000) { controller.state.value.knobWpm == 30 }
        rule.onNodeWithText("20 WPM").assertExists()
        received.clear()
        menu("Settings")
        rule.onNodeWithContentDescription("Lower Minimum").performScrollTo().assertIsNotEnabled()
        rule.onNodeWithContentDescription("Raise Minimum").performClick()
        rule.onNodeWithContentDescription("Lower Maximum").performScrollTo().performClick()
        rule.onNodeWithContentDescription("Raise Interval").performScrollTo().performClick()
        rule.onNodeWithText("3 WPM").assertExists()
        rule.waitUntil(5000) { received.toList() == listOf(5, 6, 34, 0, 5, 6, 33, 0) }
        val again = AppSettings(rule.activity.getSharedPreferences("settings", 0))
        assertEquals(listOf(6..39, 3, false), listOf(again.knobRange, again.knobInterval, again.knobEnabled))
    }

    @Test fun cutNumbersAreShown() {
        menu("Cut numbers")
        rule.onNodeWithContentDescription("dash dash dash dash dot").assertExists()
        rule.onNodeWithText("Close").performClick()
        rule.onNodeWithText("Close").assertDoesNotExist()
    }

    @Test fun aboutShowsTheVersion() {
        menu("About")
        rule.onNodeWithText("Version 0.1", substring = true).assertExists()
        rule.onNodeWithText("© 2026 Mike Case", substring = true).assertExists()
        rule.onNodeWithText("OK").performClick()
        rule.onNodeWithText("Version 0.1", substring = true).assertDoesNotExist()
    }

    @Test fun exitStopsSendingAndCloses() {
        connect()
        controller.post { it.send("CQ") }
        rule.waitUntil(5000) { text(received) == "CQ" }
        received.clear()
        menu("Exit")
        assertEquals(listOf(0x0A, 0x0B, 0, 0, 3), received.toList())
        assertFalse(controller.state.value.isConnected)
        assertTrue(rule.activity.isFinishing)
    }
}
