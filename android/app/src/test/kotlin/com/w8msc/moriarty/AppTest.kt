package com.w8msc.moriarty

import android.view.KeyEvent
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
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

    private fun tune() {
        rule.onNodeWithText("Tune").performClick()
        rule.waitUntil(5000) { received.toList() == listOf(0x0B, 1) }
        rule.waitUntil(5000) { controller.state.value.isTuning }
        received.clear()
    }

    @Test fun controlsFollowTheConnection() {
        rule.onNodeWithText("No keyer found").assertIsNotEnabled()
        rule.onNodeWithText("Tune").assertIsNotEnabled()
        connect()
        rule.onNodeWithText("Tune").assertIsEnabled()
        rule.onNodeWithText("Stop sending").assertIsEnabled()
        rule.onNodeWithText("WinKeyer 2.3").assertExists()
    }

    @Test fun tuneButtonTogglesTheKey() {
        connect()
        tune()
        rule.onNodeWithText("Key up").performClick()
        rule.waitUntil(5000) { received.toList() == listOf(0x0B, 0) }
    }

    @Test fun leavingTheAppReleasesTheKey() {
        connect()
        tune()
        rule.activityRule.scenario.moveToState(Lifecycle.State.CREATED)
        assertEquals(listOf(0x0B, 0, 0x0A, 0, 3), received.toList())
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
        tune()
        working = false
        rule.activityRule.scenario.moveToState(Lifecycle.State.CREATED)
        rule.activityRule.scenario.moveToState(Lifecycle.State.RESUMED)
        rule.onNodeWithText(WinKeyer.KEYED_WARNING).assertExists()
    }

    @Test fun escapeStopsSending() {
        connect()
        rule.runOnUiThread {
            rule.activity.dispatchKeyEvent(KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ESCAPE))
        }
        rule.waitUntil(5000) { received.toList() == listOf(0x0A) }
    }
}
