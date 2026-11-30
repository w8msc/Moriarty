package com.w8msc.moriarty

import org.junit.Assert.*
import org.junit.Test

/** Ported from WinKeyerTests.swift, with a fake clock instead of real waiting. */
class WinKeyerTest {
    private class FakePort : KeyerPort {
        val received = mutableListOf<Int>()
        var working = true
        var closed = false
        override fun write(bytes: ByteArray): Boolean {
            if (working) bytes.forEach { received += it.toInt() and 0xFF }
            return working
        }
        override fun close(discardingOutput: Boolean) { closed = true }
        fun expect(vararg bytes: Int) { assertEquals(bytes.toList(), received); received.clear() }
        fun expect(text: String) { assertEquals(text, String(received.map { it.toChar() }.toCharArray())); received.clear() }
    }

    private class Clock : Scheduler {
        private class Timer(val at: Long, val block: () -> Unit)
        private val timers = mutableListOf<Timer>()
        private var now = 0L
        override fun after(millis: Long, block: () -> Unit): () -> Unit {
            val timer = Timer(now + millis, block)
            timers += timer
            return { timers -= timer }
        }
        fun advance(millis: Long) {
            now += millis
            timers.filter { it.at <= now }.forEach { if (timers.remove(it)) it.block() }
        }
    }

    private val clock = Clock()
    private val keyer = WinKeyer(clock)
    private val port = FakePort()

    private fun reply(vararg bytes: Int) =
        keyer.onData(port, ByteArray(bytes.size) { bytes[it].toByte() })

    private fun connected() {
        keyer.connect(port)
        reply(23)
        port.received.clear()
    }

    private val warned get() = keyer.state.error == WinKeyer.KEYED_WARNING

    @Test fun configuresWithSerialEchoOnly() {
        keyer.connect(port)
        port.expect(0, 2)
        reply(23)
        port.expect(0x0E, 0x04, 0x02, 25, 0x09, 0x07, 0x15)
        assertEquals(23, keyer.state.firmwareVersion)
    }

    @Test fun strayBytesDoNotConnect() {
        keyer.connect(port)
        reply(0xC0, 0x90, 0x41, 0x00, 0xFF)
        assertFalse(keyer.state.isConnected)
        reply(23)
        assertTrue(keyer.state.isConnected)
    }

    @Test fun timeoutReportsErrorAndSendsHostClose() {
        keyer.connect(port)
        clock.advance(WinKeyer.CONNECT_TIMEOUT)
        port.expect(0, 2, 0, 3)
        assertTrue(port.closed && !keyer.state.isConnecting)
        assertTrue(keyer.state.error!!.contains("No WinKeyer"))
    }

    @Test fun oldConnectTimeoutLeavesRetryAlone() {
        keyer.connect(port)
        clock.advance(1200)
        keyer.disconnect()
        keyer.connect(FakePort())
        clock.advance(1200)
        assertTrue(keyer.state.isConnecting)
        assertNull(keyer.state.error)
    }

    @Test fun stalePortIsIgnored() {
        keyer.connect(port)
        keyer.disconnect()
        val second = FakePort()
        keyer.connect(second)
        reply(23)
        keyer.onPortLost(port)
        assertTrue(keyer.state.isConnecting && !second.closed)
    }

    @Test fun secondConnectIsRefused() {
        connected()
        val second = FakePort()
        keyer.connect(second)
        assertTrue(second.closed && keyer.state.isConnected && !port.closed)
    }

    @Test fun sendsInWindowsPacedByEcho() {
        connected()
        keyer.send("CQ CQ DE TEST")
        assertEquals(8, port.received.size)
        assertEquals(13, keyer.state.queuedCount)
        var echoed = 0
        while (echoed < port.received.size) reply(port.received[echoed++])
        assertEquals("CQ CQ DE TEST", keyer.state.sentText)
        assertEquals(0, keyer.state.queuedCount)
    }

    @Test fun xoffHoldsText() {
        connected()
        reply(0xC5)
        keyer.send("X")
        port.expect()
        reply(0xC4)
        port.expect("X")
    }

    @Test fun breakInHoldsTextUntilItEnds() {
        connected()
        keyer.send("ABCDEFGHIJKL")
        reply(0xC2)
        assertEquals(0, keyer.state.queuedCount)
        port.received.clear()
        keyer.send("XY")
        reply(0xC6)
        port.expect()
        assertEquals(2, keyer.state.queuedCount)
        reply(0xC0)
        port.expect("XY")
    }

    @Test fun stopEndsStuckBreakIn() {
        connected()
        reply(0xC2)
        keyer.abort()
        keyer.send("Z")
        port.expect(0x0A, 0x5A)
    }

    @Test fun typographicCharactersBecomePlain() {
        connected()
        keyer.send("‘’“”–—")
        port.expect("''\"\"--")
        keyer.abort()
        port.received.clear()
        keyer.send("A…\r\nB\tc")
        port.expect("A... B C")
        assertEquals("", keyer.state.droppedText)
    }

    @Test fun reportsDroppedCharactersUntilNextSend() {
        connected()
        keyer.send("a#éb#")
        port.expect("AB")
        assertEquals("#é", keyer.state.droppedText)
        keyer.send("c")
        assertEquals("", keyer.state.droppedText)
    }

    @Test fun sentTextIsBoundedAndKeepsTheNewest() {
        connected()
        repeat(WinKeyer.SENT_LIMIT) { reply('E'.code) }
        assertEquals(WinKeyer.SENT_LIMIT, keyer.state.sentText.length)
        reply('T'.code)
        assertEquals(WinKeyer.SENT_KEPT, keyer.state.sentText.length)
        assertTrue(keyer.state.sentText.endsWith("EET"))
    }

    @Test fun radioChangeWhileTuningKeysUpFirst() {
        connected()
        keyer.tune(true)
        keyer.setRadio(2)
        port.expect(0x0B, 1, 0x0A, 0x0B, 0, 0x09, 0x0B)
        assertFalse(keyer.state.isTuning)
    }

    @Test fun radioChangeWhileSendingClearsFirst() {
        connected()
        keyer.send("ABCDEFGHIJKL")
        keyer.setRadio(2)
        assertEquals(listOf(0x0A, 0x09, 0x0B), port.received.takeLast(3))
        assertEquals(0, keyer.state.queuedCount)
    }

    @Test fun speedIsLimited() {
        connected()
        keyer.setWpm(99)
        keyer.setWpm(1)
        port.expect(2, 60, 2, 5)
    }

    @Test fun oldTuneTimerLeavesNewTuneAlone() {
        connected()
        keyer.tune(true)
        clock.advance(4000)
        keyer.tune(false)
        keyer.tune(true)
        clock.advance(7000)
        assertTrue(keyer.state.isTuning)
        clock.advance(3000)
        port.expect(0x0B, 1, 0x0B, 0, 0x0B, 1, 0x0B, 0)
        assertFalse(keyer.state.isTuning)
    }

    @Test fun failedKeyUpWarns() {
        connected()
        keyer.tune(true)
        port.working = false
        keyer.tune(false)
        assertTrue(warned && port.closed && !keyer.state.isConnected)
    }

    @Test fun failedKeyDownWarns() {
        connected()
        port.working = false
        keyer.tune(true)
        assertTrue(warned)
        assertFalse(keyer.state.isTuning)
    }

    @Test fun failedSendDisconnectsWithoutKeyedWarning() {
        connected()
        port.working = false
        keyer.send("TEST")
        assertFalse(keyer.state.isConnected || warned)
        assertNotNull(keyer.state.error)
        assertEquals(0, keyer.state.queuedCount)
    }

    @Test fun unpluggingWhileTuningWarns() {
        connected()
        keyer.tune(true)
        keyer.onPortLost(port)
        assertTrue(warned)
    }

    @Test fun cleanDisconnectDeliversKeyUpAndHostClose() {
        connected()
        keyer.tune(true)
        keyer.disconnect()
        port.expect(0x0B, 1, 0x0B, 0, 0, 3)
        assertNull(keyer.state.error)
    }

    @Test fun leavingWhileTuningKeysUpBeforeAnythingElse() {
        connected()
        keyer.tune(true)
        keyer.suspend()
        port.expect(0x0B, 1, 0x0B, 0, 0x0A, 0, 3)
        assertTrue(port.closed)
    }

    @Test fun leavingWhileSendingClearsTheKeyer() {
        connected()
        keyer.send("CQ")
        port.received.clear()
        keyer.suspend()
        port.expect(0x0A, 0, 3)
    }

    @Test fun leavingWithADeadPortWarnsIfTuning() {
        connected()
        keyer.tune(true)
        port.working = false
        keyer.suspend()
        assertTrue(warned)
    }
}
