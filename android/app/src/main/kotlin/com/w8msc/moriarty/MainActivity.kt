package com.w8msc.moriarty

import android.annotation.SuppressLint
import android.graphics.Color
import android.os.Bundle
import android.view.KeyEvent
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue

class MainActivity : ComponentActivity() {
    private val controller get() = (application as MoriartyApp).controller

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            val dark = when (controller.settings.appearance) {
                Appearance.SYSTEM -> isSystemInDarkTheme()
                Appearance.LIGHT -> false
                Appearance.DARK -> true
            }
            // Status and navigation bar icons must contrast with the app, not with the system setting.
            DisposableEffect(dark) {
                val bars = SystemBarStyle.auto(Color.TRANSPARENT, Color.TRANSPARENT) { dark }
                enableEdgeToEdge(bars, bars)
                onDispose {}
            }
            MaterialTheme(if (dark) darkColorScheme() else lightColorScheme()) {
                val state by controller.state.collectAsState()
                // If the screen slept, the app would stop and disconnect mid-contact.
                LaunchedEffect(state.isConnected) {
                    val flag = WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                    if (state.isConnected) window.addFlags(flag) else window.clearFlags(flag)
                }
                MoriartyScreen(controller, state) {
                    controller.exit()
                    finishAndRemoveTask()
                }
            }
        }
    }

    override fun onStart() {
        super.onStart()
        controller.enterForeground()
    }

    override fun onStop() {
        // Rotation stops and restarts the activity; the keyer carries on through it.
        if (!isChangingConfigurations) {
            controller.leaveForeground()
        }
        super.onStop()
    }

    /** The desktop app's shortcuts, for a hardware keyboard. */
    @SuppressLint("RestrictedApi")  // false positive: dispatchKeyEvent is public API
    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        val step = when (event.keyCode) {
            KeyEvent.KEYCODE_DPAD_UP -> 1
            KeyEvent.KEYCODE_DPAD_DOWN -> -1
            else -> 0
        }
        val isEscape = event.keyCode == KeyEvent.KEYCODE_ESCAPE
        if (!isEscape && !(event.isAltPressed && step != 0)) return super.dispatchKeyEvent(event)
        if (event.action == KeyEvent.ACTION_DOWN) {
            controller.post {
                if (it.state.isConnected) if (isEscape) it.abort() else it.setWpm(it.state.wpm + step)
            }
        }
        return true
    }
}
