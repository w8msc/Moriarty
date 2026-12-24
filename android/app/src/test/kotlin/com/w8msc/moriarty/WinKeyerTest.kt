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

    @Test fun configuresWithSerialEchoOnly() {
        keyer.connect(port)
        port.expect(0, 2)
        reply(23)
        port.expect(0x0E, 0x04, 0x02, 25, 0x05, 5, 35, 0, 0x09, 0x07, 0x15)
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
        port.expect(0x0A, 0x0B, 0, 0x5A)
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

    @Test fun radioChangeWhileSendingClearsFirst() {
        connected()
        keyer.send("ABCDEFGHIJKL")
        keyer.setRadio(2)
        assertEquals(listOf(0x0A, 0x0B, 0, 0x09, 0x0B), port.received.takeLast(5))
        assertEquals(0, keyer.state.queuedCount)
    }

    @Test fun speedIsLimited() {
        connected()
        keyer.setWpm(99)
        keyer.setWpm(1)
        port.expect(2, 60, 2, 5)
    }

    @Test fun speedKnobSetsTheSpeed() {
        connected()
        reply(0x80)  // fully down
        assertEquals(5, keyer.state.wpm)
        reply(0xA3)  // fully up
        assertEquals(40, keyer.state.wpm)
        reply(0xA3)  // no change, nothing to send
        reply(0xBF)  // out of range
        assertEquals(40, keyer.state.wpm)
        port.expect(2, 5, 2, 40)
        assertEquals("", keyer.state.sentText)
        keyer.setWpm(55)  // the app can still go past the knob
        assertEquals(55, keyer.state.wpm)
    }

    @Test fun knobMovesByTheInterval() {
        class Case(val interval: Int, val lowest: Int, val highest: Int, val up: List<Int>)
        connected()
        for (case in listOf(
            Case(1, 5, 10, (5..10).toList()),
            Case(2, 5, 40, listOf(5) + (8..40 step 2)),  // 1 from an end counts as the end
            Case(3, 5, 20, listOf(5, 9, 12, 15, 18, 20)),
            Case(4, 5, 22, listOf(5, 8, 12, 16, 20, 22)),
            Case(5, 5, 40, (5..40 step 5).toList()),
            Case(5, 12, 33, listOf(12, 15, 20, 25, 30, 33)),
        )) {
            keyer.setKnobInterval(case.interval)
            keyer.setKnobRange(case.lowest, case.highest)
            val speeds = mutableListOf<Int>()
            for (exact in (case.lowest..case.highest) + (case.lowest..case.highest).reversed()) {
                reply(0x80 or (exact - case.lowest))
                if (speeds.lastOrNull() != keyer.state.wpm) speeds += keyer.state.wpm
            }
            assertEquals(case.up + case.up.reversed().drop(1), speeds)
        }
    }

    @Test fun knobIgnoresSmallMoves() {
        connected()  // the interval is 2 unless set
        fun turnTo(vararg speeds: Int) = speeds.forEach { reply(0x80 or (it - 5)) }
        turnTo(20, 21, 20, 19, 20, 21)
        assertEquals(20, keyer.state.wpm)
        keyer.setWpm(33)
        turnTo(19)  // a nudge doesn't undo a speed set in the app
        assertEquals(33, keyer.state.wpm)
        turnTo(22)
        assertEquals(22, keyer.state.wpm)
        keyer.setKnobInterval(5)
        turnTo(20, 22, 23, 22, 23, 18, 17)  // near the halfway points
        assertEquals(20, keyer.state.wpm)
    }

    @Test fun knobReachesItsEndsWhenItStopsShort() {
        connected()
        keyer.setKnobRange(10, 40)
        for ((offset, wpm) in listOf(10 to 20, 1 to 10, 2 to 12, 29 to 40)) {
            reply(0x80 or offset)
            assertEquals(wpm, keyer.state.wpm)
        }
        keyer.setKnobInterval(1)  // every speed counts
        reply(0x81)
        assertEquals(11, keyer.state.wpm)
    }

    @Test fun knobRangeCanChange() {
        keyer.setKnobRange(15, 30)
        port.expect()  // not connected yet
        keyer.connect(port)
        reply(23)
        assertEquals(listOf(0x05, 15, 15, 0), port.received.subList(6, 10))
        port.received.clear()
        keyer.setKnobRange(15, 30)  // no change
        port.expect()
        keyer.setKnobRange(20, 50)
        port.expect(0x05, 20, 30, 0)
        reply(0x8A)
        assertEquals(30, keyer.state.wpm)
    }

    @Test fun knobCanBeTurnedOff() {
        connected()
        assertNull(keyer.state.knobWpm)
        reply(0x80 or 15)
        assertEquals(20, keyer.state.wpm)
        keyer.setKnobEnabled(false)
        reply(0x80 or 25)
        assertEquals(20, keyer.state.wpm)
        assertEquals(30, keyer.state.knobWpm)  // still shown
        keyer.setWpm(33)
        assertEquals(33, keyer.state.wpm)
        keyer.setKnobEnabled(true)  // goes to where the knob is now
        assertEquals(30, keyer.state.wpm)
        keyer.disconnect()
        assertNull(keyer.state.knobWpm)
    }

    @Test fun reportsThePaddle() {
        connected()
        assertFalse(keyer.state.isPaddling)
        reply(0xC2)
        assertTrue(keyer.state.isPaddling)
        reply(0xC6)
        assertTrue(keyer.state.isPaddling && keyer.state.isBusy)
        reply(0xC0)
        assertFalse(keyer.state.isPaddling || keyer.state.isBusy)
        reply(0xC2)
        keyer.abort()
        assertFalse(keyer.state.isPaddling)
        reply(0xC2)
        keyer.disconnect()
        assertFalse(keyer.state.isPaddling)
    }

    @Test fun failedSendDisconnects() {
        connected()
        port.working = false
        keyer.send("TEST")
        assertFalse(keyer.state.isConnected || keyer.state.isSending)
        assertNotNull(keyer.state.error)
        assertEquals(0, keyer.state.queuedCount)
    }

    @Test fun disconnectWhileSendingClearsTheKeyer() {
        connected()
        keyer.send("CQ")
        port.received.clear()
        keyer.disconnect()
        port.expect(0x0A, 0x0B, 0, 0, 3)
        assertTrue(port.closed && !keyer.state.isSending)
    }

    @Test fun idleDisconnectSendsTheSame() {
        connected()
        keyer.disconnect()
        port.expect(0x0A, 0x0B, 0, 0, 3)
        assertNull(keyer.state.error)
    }

    @Test fun progressFollowsEchoes() {
        connected()
        assertFalse(keyer.state.isSending)
        keyer.send("E0")  // 4 and 22 dits
        assertTrue(keyer.state.isSending)
        assertEquals(0f, keyer.state.progress, 0.001f)
        reply('E'.code)
        assertEquals(4f / 26, keyer.state.progress, 0.001f)
        keyer.send("0")
        assertEquals(4f / 48, keyer.state.progress, 0.001f)
        reply('0'.code, '0'.code)
        assertFalse(keyer.state.isSending)
        assertEquals(0f, keyer.state.progress, 0f)
    }

    @Test fun staysSendingUntilTheLastCharacterIsKeyed() {
        connected()
        keyer.send("E")
        reply(0xC4)
        reply('E'.code)
        assertTrue(keyer.state.isSending)
        assertEquals(1f, keyer.state.progress, 0f)
        reply(0xC0)
        assertFalse(keyer.state.isSending)
    }

    @Test fun paddleAloneIsNotSending() {
        connected()
        reply(0xC6)
        assertTrue(keyer.state.isBusy && !keyer.state.isSending)
    }

    @Test fun stopAndBreakInEndSending() {
        connected()
        reply(0xC4)
        keyer.send("CQ")
        keyer.abort()
        assertFalse(keyer.state.isSending)
        keyer.send("CQ")
        reply(0xC6)
        assertFalse(keyer.state.isSending)
    }

    @Test fun everySendableCharacterHasALength() {
        connected()
        keyer.send("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ./?=+-,'\"():;@")
        assertEquals("", keyer.state.droppedText)
        assertEquals(51, keyer.state.queuedCount)
    }
}
