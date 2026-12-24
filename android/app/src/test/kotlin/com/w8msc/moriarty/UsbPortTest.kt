package com.w8msc.moriarty

import com.hoho.android.usbserial.driver.UsbSerialPort
import java.lang.reflect.InvocationHandler
import java.lang.reflect.Proxy
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * A serial port on an RP2040, as in the Mortty v5. Like its firmware (arduino-pico's
 * checkSerialReset), it restarts into the bootloader if it's ever at 1200 baud with DTR off.
 */
private class PicoPort(var baud: Int = 115200, var dtr: Boolean = false, val hasLines: Boolean = true) {
    var rts = false
    var rebooted = false
    var closed = false

    private fun check() {
        if (baud == 1200 && !dtr) rebooted = true
    }

    val port = Proxy.newProxyInstance(
        javaClass.classLoader, arrayOf(UsbSerialPort::class.java),
        InvocationHandler { _, method, args ->
            when (method.name) {
                "setParameters" -> { baud = args[0] as Int; check() }
                "setDTR" -> { if (!hasLines) throw UnsupportedOperationException(); dtr = args[0] as Boolean; check() }
                "setRTS" -> { if (!hasLines) throw UnsupportedOperationException(); rts = args[0] as Boolean; check() }
                "close" -> closed = true
                "toString" -> return@InvocationHandler "PicoPort"
                "hashCode" -> return@InvocationHandler 1
            }
            when (method.returnType) {
                Int::class.javaPrimitiveType -> 0
                Boolean::class.javaPrimitiveType -> false
                else -> null
            }
        },
    ) as UsbSerialPort
}

class UsbPortTest {
    private fun usbPort(pico: PicoPort) = UsbPort(pico.port, { _, _ -> }, {})

    @Test
    fun connectingDoesntRebootAMortty() {
        // Fresh, and left at 1200 baud by an app that was killed.
        for (pico in listOf(PicoPort(), PicoPort(baud = 1200, dtr = true))) {
            usbPort(pico).configure(twoStopBits = false)
            assertFalse(pico.rebooted)
            assertEquals(1200, pico.baud)
            assertTrue(pico.dtr && pico.rts)
        }
    }

    @Test
    fun closingLeavesItSafeForDtrToDrop() {
        for (discarding in listOf(true, false)) {
            val pico = PicoPort()
            val port = usbPort(pico)
            port.configure(twoStopBits = false)
            port.close(discarding)
            assertTrue(pico.closed)
            pico.port.dtr = false // whatever Android does next
            assertFalse(pico.rebooted)
        }
    }

    @Test
    fun worksWithoutControlLines() {
        val pico = PicoPort(hasLines = false)
        usbPort(pico).configure(twoStopBits = true)
        assertEquals(1200, pico.baud)
    }
}
