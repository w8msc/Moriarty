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

/** Runs the real activity in a simulated Android, with a fake port in place of USB. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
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
        rule.waitUntil(5000) { controller.state.value.isConnected && received.size == 9 }
        received.clear()
    }

    private fun text(bytes: List<Int>) = String(bytes.map { it.toChar() }.toCharArray())

    private fun menu(item: String) {
        rule.onNodeWithContentDescription("Menu").performClick()
        rule.onNodeWithText(item).performClick()
    }

    private fun box() = rule.onNode(hasSetTextAction())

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

    @Test fun macroCanBeEdited() {
        menu("Settings")
        rule.onNodeWithText("QRZ").performScrollTo().performClick()
        rule.onNodeWithText("Label").performTextReplacement("HI")
        rule.onNodeWithText("Message").performTextReplacement("HI<TXX>")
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
        assertEquals(listOf(0x0A, 0x0B, 0, 0x0B, 0, 0, 3), received.toList())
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

    @Test fun aboutShowsTheVersion() {
        menu("About")
        rule.onNodeWithText("Version 0.1", substring = true).assertExists()
        rule.onNodeWithText("OK").performClick()
        rule.onNodeWithText("Version 0.1", substring = true).assertDoesNotExist()
    }

    @Test fun exitStopsSendingAndCloses() {
        connect()
        controller.post { it.send("CQ") }
        rule.waitUntil(5000) { text(received) == "CQ" }
        received.clear()
        menu("Exit")
        assertEquals(listOf(0x0A, 0x0B, 0, 0x0B, 0, 0, 3), received.toList())
        assertFalse(controller.state.value.isConnected)
        assertTrue(rule.activity.isFinishing)
    }
}
