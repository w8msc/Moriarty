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

    private val reader = SerialInputOutputManager(port, object : SerialInputOutputManager.Listener {
        override fun onNewData(data: ByteArray) = onData(this@UsbPort, data)
        override fun onRunError(e: Exception) = onLost(this@UsbPort)
    })

    @Throws(IOException::class)
    fun open(manager: UsbManager, twoStopBits: Boolean) {
        val connection = manager.openDevice(port.device) ?: throw IOException("Android refused access")
        try {
            port.open(connection)
            port.setParameters(
                1200, 8,
                if (twoStopBits) UsbSerialPort.STOPBITS_2 else UsbSerialPort.STOPBITS_1,
                UsbSerialPort.PARITY_NONE,
            )
            // Raise both lines, as macOS does on open. Native USB firmware waits for DTR. A driver
            // without one of these lines throws, which is harmless.
            try { port.dtr = true } catch (_: UnsupportedOperationException) {}
            try { port.rts = true } catch (_: UnsupportedOperationException) {}
        } catch (e: Exception) {
            closePort()
            connection.close()
            throw if (e is IOException) e else IOException(e)
        }
        reader.start()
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
        reader.stop()
        closePort()
    }

    private fun closePort() {
        try { port.close() } catch (_: Exception) {}
    }

    private companion object {
        const val WRITE_TIMEOUT_MS = 250
        const val DRAIN_MS = 100L
    }
}
