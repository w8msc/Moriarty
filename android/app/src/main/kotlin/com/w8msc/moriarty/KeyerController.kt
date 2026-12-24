package com.w8msc.moriarty

import android.app.Application
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbManager
import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.content.ContextCompat
import com.hoho.android.usbserial.driver.UsbSerialDriver
import com.hoho.android.usbserial.driver.UsbSerialProber
import java.time.Instant
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

class MoriartyApp : Application() {
    val controller by lazy { KeyerController(this) }
}

/** Owns the keyer and its thread, and finds USB devices. Call it from the main thread. */
class KeyerController(private val context: Context) {
    private val usb = context.getSystemService(Context.USB_SERVICE) as UsbManager
    val settings = AppSettings(context.getSharedPreferences("settings", Context.MODE_PRIVATE))
    val contact = Contact(settings)
    internal var logFile: LogFile = DeviceLogFile(context)
    private val thread = Executors.newSingleThreadScheduledExecutor()
    private val logThread = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())
    private val mutableState = MutableStateFlow(KeyerState())
    private val mutableDevices = MutableStateFlow<List<UsbDevice>>(emptyList())
    private val keyer = WinKeyer(
        { millis, block ->
            val future = thread.schedule({ block() }, millis, TimeUnit.MILLISECONDS)
            ({ future.cancel(false); Unit })
        },
        {
            showPaddle(it)
            mutableState.value = it
        },
    )

    val state: StateFlow<KeyerState> = mutableState
    private val mutablePaddle = MutableStateFlow(false)
    /** The paddle was used. Its reports can be over in an instant, so this lasts long enough to see. */
    val paddleLight: StateFlow<Boolean> = mutablePaddle
    private var paddleOff: ScheduledFuture<*>? = null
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
        applyKnob()
    }

    /** Runs on the keyer's thread. */
    private fun showPaddle(state: KeyerState) {
        if (state.isPaddling) {
            paddleOff?.cancel(false)
            paddleOff = null
            mutablePaddle.value = true
        } else if (!state.isConnected) {
            mutablePaddle.value = false
        } else if (mutablePaddle.value && paddleOff == null) {
            paddleOff = thread.schedule({ paddleOff = null; mutablePaddle.value = false }, PADDLE_HOLD, TimeUnit.MILLISECONDS)
        }
    }

    /** Passes the knob settings on. Call it after changing them. */
    fun applyKnob() {
        val range = settings.knobRange
        val interval = settings.knobInterval
        val enabled = settings.knobEnabled
        post {
            it.setKnobInterval(interval)
            it.setKnobRange(range.first, range.last)
            it.setKnobEnabled(enabled)
        }
    }

    /** Runs [action] on the keyer's thread. */
    fun post(action: (WinKeyer) -> Unit) {
        thread.execute { action(keyer) }
    }

    /** True while a contact is being saved. */
    var isLogging by mutableStateOf(false)
        private set
    /** The last contact logged, for the screen. */
    var logNote by mutableStateOf<String?>(null)
        private set
    /** Why the contact wasn't logged, until dismissed. */
    var logProblem by mutableStateOf<String?>(null)

    /** Saves the contact and clears its boxes, or keeps them and sets [logProblem]. */
    fun log() {
        if (isLogging || contact.station.isEmpty()) return
        if (settings.band.isEmpty()) {
            logProblem = "Choose the band first."
            return
        }
        val qso = contact.qso(Instant.now())
        val folder = settings.logFolder
        val name = settings.logName
        val version = context.packageManager.getPackageInfo(context.packageName, 0).versionName ?: ""
        isLogging = true
        // Off the main thread, since the folder chosen could be on a slow drive or online.
        logThread.execute {
            val problem = try {
                logFile.append(folder, name, adifHeader(version), adifRecord(qso))
                null
            } catch (e: Exception) {
                "Couldn't save to $name: ${e.message ?: e.javaClass.simpleName}. " +
                    "Check the log folder in Settings."
            }
            main.post {
                isLogging = false
                logProblem = problem
                if (problem == null) {
                    logNote = "Logged ${qso.station} on ${qso.band}"
                    contact.logged()
                }
            }
        }
    }

    fun refresh() {
        mutableDevices.value = drivers().map { it.device }
    }

    /** The saved keyer, or the first one found if none has been saved. */
    fun selected(devices: List<UsbDevice>): UsbDevice? {
        val saved = settings.keyer ?: return devices.firstOrNull()
        val matches = devices.filter { it.vendorId == saved.vendor && it.productId == saved.product }
        return matches.firstOrNull { saved.serial != null && serial(it) == saved.serial }
            // The serial number can't be read without permission, so go by the IDs alone.
            ?: matches.firstOrNull { saved.serial == null || serial(it) == null }
    }

    fun select(device: UsbDevice) = settings.updateKeyer(
        SavedKeyer(device.vendorId, device.productId, serial(device), device.productName ?: device.deviceName)
    )

    private fun serial(device: UsbDevice): String? =
        if (usb.hasPermission(device)) device.serialNumber else null

    fun connect() {
        val deviceName = selected(devices.value)?.deviceName ?: return refresh()
        val twoStopBits = settings.twoStopBits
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

    /** Stops sending, releases the key and closes the port. */
    fun leaveForeground() {
        inForeground = false
        if (state.value.isConnected) resumeWith = lastConnect
        // Android may freeze the process soon, so wait, but not long enough to hang the app.
        try {
            thread.submit { keyer.disconnect() }.get(2, TimeUnit.SECONDS)
        } catch (_: Exception) {
            // Any error is in the state, and is shown on return.
        }
    }

    /** Like leaving the app, but without reconnecting next time it's opened. */
    fun exit() {
        leaveForeground()
        resumeWith = null
    }

    private fun drivers(): List<UsbSerialDriver> = UsbSerialProber.getDefaultProber().findAllDrivers(usb)

    private fun find(deviceName: String) = drivers().firstOrNull { it.device.deviceName == deviceName }

    private fun open(driver: UsbSerialDriver, twoStopBits: Boolean) {
        if (!inForeground) return
        // With permission, the serial number may tell us this isn't the keyer that was chosen.
        val saved = settings.keyer
        val actual = serial(driver.device)
        if (saved?.serial != null && actual != null && saved.serial != actual) {
            post { it.fail("This isn't the keyer chosen in Settings. Choose it there to use it.") }
            return
        }
        select(driver.device)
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
        const val PADDLE_HOLD = 600L
        const val ACTION_PERMISSION = "com.w8msc.moriarty.USB_PERMISSION"
    }
}
