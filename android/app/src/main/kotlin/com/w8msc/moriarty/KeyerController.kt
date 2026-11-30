package com.w8msc.moriarty

import android.app.Application
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbManager
import androidx.core.content.ContextCompat
import com.hoho.android.usbserial.driver.UsbSerialDriver
import com.hoho.android.usbserial.driver.UsbSerialProber
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

class MoriartyApp : Application() {
    val controller by lazy { KeyerController(this) }
}

/** Owns the keyer and its thread, and finds USB devices. Call it from the main thread. */
class KeyerController(private val context: Context) {
    private val usb = context.getSystemService(Context.USB_SERVICE) as UsbManager
    private val thread = Executors.newSingleThreadScheduledExecutor()
    private val mutableState = MutableStateFlow(KeyerState())
    private val mutableDevices = MutableStateFlow<List<UsbDevice>>(emptyList())
    private val keyer = WinKeyer(
        { millis, block ->
            val future = thread.schedule({ block() }, millis, TimeUnit.MILLISECONDS)
            ({ future.cancel(false); Unit })
        },
        { mutableState.value = it },
    )

    val state: StateFlow<KeyerState> = mutableState
    val devices: StateFlow<List<UsbDevice>> = mutableDevices

    private var inForeground = false
    private var resumeWith: Pair<String, Boolean>? = null
    private var lastConnect: Pair<String, Boolean>? = null

    init {
        val filter = IntentFilter().apply {
            addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED)
            addAction(UsbManager.ACTION_USB_DEVICE_DETACHED)
        }
        val plugged = object : BroadcastReceiver() {
            override fun onReceive(context: Context, intent: Intent) = refresh()
        }
        ContextCompat.registerReceiver(context, plugged, filter, ContextCompat.RECEIVER_EXPORTED)

        val permission = object : BroadcastReceiver() {
            override fun onReceive(context: Context, intent: Intent) {
                val (name, stopBits) = lastConnect ?: return
                val driver = find(name) ?: return
                if (usb.hasPermission(driver.device)) open(driver, stopBits)
                else post { it.fail("Permission to use the keyer was refused.") }
            }
        }
        ContextCompat.registerReceiver(
            context, permission, IntentFilter(ACTION_PERMISSION), ContextCompat.RECEIVER_NOT_EXPORTED,
        )
        refresh()
    }

    /** Runs [action] on the keyer's thread. */
    fun post(action: (WinKeyer) -> Unit) {
        thread.execute { action(keyer) }
    }

    fun refresh() {
        mutableDevices.value = drivers().map { it.device }
    }

    fun connect(deviceName: String, twoStopBits: Boolean) {
        val driver = find(deviceName) ?: return refresh()
        lastConnect = deviceName to twoStopBits
        if (usb.hasPermission(driver.device)) return open(driver, twoStopBits)
        val reply = PendingIntent.getBroadcast(
            context, 0, Intent(ACTION_PERMISSION).setPackage(context.packageName),
            // The system adds the answer to the intent, so it has to be mutable.
            if (android.os.Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0,
        )
        usb.requestPermission(driver.device, reply)
    }

    fun enterForeground() {
        inForeground = true
        refresh()
        val (name, stopBits) = resumeWith ?: return
        resumeWith = null
        // Keep a warning from last time on screen; connecting would clear it.
        if (state.value.error != null) return
        val driver = find(name) ?: return
        if (usb.hasPermission(driver.device)) open(driver, stopBits)
    }

    /** Releases the key and closes the port. Returns a warning if the key may be stuck down. */
    fun leaveForeground(): String? {
        inForeground = false
        val before = state.value
        if (before.isConnected) resumeWith = lastConnect
        // Android may freeze the process soon, so wait, but not long enough to hang the app.
        try {
            thread.submit { keyer.suspend() }.get(2, TimeUnit.SECONDS)
        } catch (_: Exception) {
            if (before.isTuning) return WinKeyer.KEYED_WARNING
        }
        return state.value.error?.takeIf { it == WinKeyer.KEYED_WARNING }
    }

    private fun drivers(): List<UsbSerialDriver> = UsbSerialProber.getDefaultProber().findAllDrivers(usb)

    private fun find(deviceName: String) = drivers().firstOrNull { it.device.deviceName == deviceName }

    private fun open(driver: UsbSerialDriver, twoStopBits: Boolean) {
        if (!inForeground) return
        post { keyer ->
            if (keyer.state.isConnected || keyer.state.isConnecting) return@post
            val port = UsbPort(
                driver.ports[0],
                onData = { from, bytes -> post { it.onData(from, bytes) } },
                onLost = { from -> post { it.onPortLost(from) } },
            )
            try {
                port.open(usb, twoStopBits)
                keyer.connect(port)
            } catch (e: Exception) {
                keyer.fail("Couldn't open the keyer: ${e.message}. Another app may be using it.")
            }
        }
    }

    private companion object {
        const val ACTION_PERMISSION = "com.w8msc.moriarty.USB_PERMISSION"
    }
}
