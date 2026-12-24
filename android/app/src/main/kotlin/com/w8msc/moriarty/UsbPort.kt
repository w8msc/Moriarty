package com.w8msc.moriarty

import android.hardware.usb.UsbManager
import com.hoho.android.usbserial.driver.UsbSerialPort
import com.hoho.android.usbserial.util.SerialInputOutputManager
import java.io.IOException

/** A USB serial port at 1200 baud. [onData] and [onLost] are called on a reader thread. */
class UsbPort(
    private val port: UsbSerialPort,
    private val onData: (UsbPort, ByteArray) -> Unit,
    private val onLost: (UsbPort) -> Unit,
) : KeyerPort {

    /** Only once the port is open: it asks the port for its endpoint, which isn't known before then. */
    private var reader: SerialInputOutputManager? = null

    private val listener = object : SerialInputOutputManager.Listener {
        override fun onNewData(data: ByteArray) = onData(this@UsbPort, data)
        override fun onRunError(e: Exception) = onLost(this@UsbPort)
    }

    @Throws(IOException::class)
    fun open(manager: UsbManager, twoStopBits: Boolean) {
        val connection = manager.openDevice(port.device) ?: throw IOException("Android refused access")
        try {
            port.open(connection)
            configure(twoStopBits)
            reader = SerialInputOutputManager(port, listener).also { it.start() }
        } catch (e: Exception) {
            closePort()
            connection.close()
            throw if (e is IOException) e else IOException(e)
        }
    }

    /**
     * Raises DTR and RTS, as macOS does on open, then sets the speed. The order matters: a Mortty v5
     * (RP2040) restarts into its bootloader if it's ever at 1200 baud with DTR off.
     */
    @Throws(IOException::class)
    internal fun configure(twoStopBits: Boolean) {
        // A driver without one of these lines throws, which is harmless.
        try { port.dtr = true } catch (_: UnsupportedOperationException) {}
        try { port.rts = true } catch (_: UnsupportedOperationException) {}
        port.setParameters(
            1200, 8,
            if (twoStopBits) UsbSerialPort.STOPBITS_2 else UsbSerialPort.STOPBITS_1,
            UsbSerialPort.PARITY_NONE,
        )
    }

    override fun write(bytes: ByteArray): Boolean = try {
        port.write(bytes, WRITE_TIMEOUT_MS)
        true
    } catch (_: Exception) {
        false
    }

    override fun close(discardingOutput: Boolean) {
        // The adapter may still be passing key-up and "host close" on at 120 bytes a second.
        if (!discardingOutput) Thread.sleep(DRAIN_MS)
        reader?.stop()
        closePort()
    }

    private fun closePort() {
        // Off 1200 baud first, so that DTR can drop without restarting a Mortty v5.
        try { port.setParameters(9600, 8, UsbSerialPort.STOPBITS_1, UsbSerialPort.PARITY_NONE) } catch (_: Exception) {}
        try { port.close() } catch (_: Exception) {}
    }

    private companion object {
        const val WRITE_TIMEOUT_MS = 250
        const val DRAIN_MS = 100L
    }
}
