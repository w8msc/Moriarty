package com.w8msc.moriarty

import java.text.BreakIterator

/** A serial connection. */
interface KeyerPort {
    /** Writes every byte in bounded time, or returns false. */
    fun write(bytes: ByteArray): Boolean
    fun close(discardingOutput: Boolean)
}

/** Runs [block] later, on the thread the keyer lives on. Returns a function that cancels it. */
fun interface Scheduler {
    fun after(millis: Long, block: () -> Unit): () -> Unit
}

data class KeyerState(
    val isConnected: Boolean = false,
    val isConnecting: Boolean = false,
    val firmwareVersion: Int? = null,
    val isBusy: Boolean = false,
    val isTuning: Boolean = false,
    val sentText: String = "",
    val droppedText: String = "",
    val queuedCount: Int = 0,
    val wpm: Int = 25,
    val radio: Int = 1,
    val error: String? = null,
)

/**
 * Talks to a K1EL WinKeyer or a WinKeyer 2.3 emulator such as the Mortty v5 running K3NG's CW
 * Keyer. A port of WinKeyer.swift; keep the two in step. Every call must come from one thread.
 */
class WinKeyer(private val scheduler: Scheduler, private val onState: (KeyerState) -> Unit = {}) {

    var state = KeyerState()
        private set(value) {
            if (field != value) {
                field = value
                onState(value)
            }
        }

    private var port: KeyerPort? = null
    private val pending = ArrayDeque<Byte>()
    private var inFlight = 0
    private var xoff = false
    private var paddleBreakIn = false
    private var cancelConnectTimeout: (() -> Unit)? = null
    private var cancelTuneTimeout: (() -> Unit)? = null

    // Connecting

    fun connect(newPort: KeyerPort) {
        if (port != null) return newPort.close(discardingOutput = true)
        port = newPort
        state = state.copy(isConnecting = true, firmwareVersion = null, error = null)
        if (!write(ADMIN, HOST_OPEN)) return

        cancelConnectTimeout = scheduler.after(CONNECT_TIMEOUT) {
            if (port === newPort && state.isConnecting) {
                // It may have opened without our hearing the reply; don't leave it in host mode.
                write(ADMIN, HOST_CLOSE)
                teardown()
                fail(
                    "No WinKeyer response. If this is a Mortty, set the rear switch to CW " +
                        "(green LED lit), then unplug and replug the USB cable."
                )
            }
        }
    }

    fun disconnect() {
        if (state.isTuning) tune(false)
        if (state.isConnected) write(ADMIN, HOST_CLOSE)
        teardown()
    }

    /** Stops everything before Android can freeze or kill the app with the key down. */
    fun suspend() {
        // Key-up goes first: the fewer writes that can fail ahead of it, the better.
        if (state.isTuning) tune(false)
        if (state.isConnected) abort()
        disconnect()
    }

    /** The port failed or was unplugged. Ignored unless [lostPort] is the current one. */
    fun onPortLost(lostPort: KeyerPort) {
        if (port === lostPort) connectionLost()
    }

    fun fail(message: String) {
        state = state.copy(error = message)
    }

    fun dismissError() {
        state = state.copy(error = null)
    }

    // Sending

    fun send(text: String) {
        if (!state.isConnected) return
        val dropped = LinkedHashSet<String>()
        // Go by whole characters, so an accented letter is reported, not partly sent.
        for (character in characters(text)) {
            val plain = when {
                character.all(Char::isWhitespace) -> " "
                else -> PLAIN_EQUIVALENTS[character] ?: character.uppercase()
            }
            if (plain.all { it in SENDABLE }) plain.forEach { pending.addLast(it.code.toByte()) }
            else dropped.add(character)
        }
        state = state.copy(droppedText = dropped.joinToString(""))
        pump()
        publishQueue()
    }

    /** Stops sending right away and throws away everything queued. */
    fun abort() {
        pending.clear()
        inFlight = 0
        paddleBreakIn = false  // a way out if the end of a break-in is missed
        publishQueue()
        write(CLEAR_BUFFER)
        if (state.isTuning) tune(false)
    }

    /** Holds the key down for tuning. Releases automatically after 10 seconds. */
    fun tune(on: Boolean) {
        if (!state.isConnected) return
        // Until a key-up has been written, assume the key may be down; connectionLost() warns.
        if (on) state = state.copy(isTuning = true)
        if (!write(KEY_IMMEDIATE, if (on) 1 else 0)) return
        state = state.copy(isTuning = on)

        cancelTuneTimeout?.invoke()
        cancelTuneTimeout = if (on) scheduler.after(TUNE_LIMIT) { if (state.isTuning) tune(false) } else null
    }

    fun setWpm(wpm: Int) {
        state = state.copy(wpm = wpm.coerceIn(5, 60))
        if (state.isConnected) sendSpeed()
    }

    fun setRadio(radio: Int) {
        if (radio == state.radio) return
        // Never move a live key line from one transmitter to the other.
        if (state.isConnected && (state.isTuning || state.isBusy || queued > 0)) abort()
        state = state.copy(radio = radio)
        if (state.isConnected) sendPinConfig()
    }

    fun clearSentText() {
        state = state.copy(sentText = "")
    }

    // Receiving

    fun onData(from: KeyerPort, bytes: ByteArray) {
        for (signed in bytes) {
            if (port !== from) return  // stale data, or a write failed partway through
            val byte = signed.toInt() and 0xFF

            if (state.isConnecting) {
                // The first byte after "host open" is the firmware version (23 is WinKeyer 2.3).
                if (byte !in VERSIONS) continue
                cancelConnectTimeout?.invoke()
                cancelConnectTimeout = null
                state = state.copy(isConnecting = false, isConnected = true, firmwareVersion = byte)
                configure()
                continue
            }
            when (byte and 0xC0) {
                0xC0 -> handleStatus(byte)
                0x80 -> {}  // speed pot reading; not used yet
                else -> handleEcho(byte)
            }
        }
        publishQueue()
    }

    // Private

    private val queued get() = pending.size + inFlight

    private fun publishQueue() {
        state = state.copy(queuedCount = queued)
    }

    private fun write(vararg values: Int): Boolean {
        val current = port ?: return false
        if (current.write(ByteArray(values.size) { values[it].toByte() })) return true
        connectionLost()
        return false
    }

    private fun configure() {
        write(SET_MODE, SERIAL_ECHO)
        sendSpeed()
        sendPinConfig()
        write(REQUEST_STATUS)
    }

    private fun sendSpeed() {
        write(SET_SPEED, state.wpm)
    }

    private fun sendPinConfig() {
        // PTT + sidetone + key output. The output bits match the Mac app and K3NG; the mapping
        // to jacks is unconfirmed on hardware, and K1EL's datasheet has the two swapped.
        write(PIN_CONFIG, 0x01 or 0x02 or (if (state.radio == 1) 0x04 else 0x08))
    }

    private fun pump() {
        if (!state.isConnected) return
        // During a break-in the keyer ignores text, so hold it here until it ends.
        while (!xoff && !paddleBreakIn && inFlight < MAX_IN_FLIGHT && pending.isNotEmpty()) {
            if (!write(pending.first().toInt())) return
            pending.removeFirst()
            inFlight += 1
        }
    }

    private fun handleStatus(byte: Int) {
        xoff = byte and 0x01 != 0
        val breakIn = byte and 0x02 != 0
        val busy = byte and 0x04 != 0
        // Only when it starts: status repeats, and text typed since then is kept.
        if (breakIn && !paddleBreakIn) {
            pending.clear()
            inFlight = 0
        }
        paddleBreakIn = breakIn
        if (!busy) inFlight = 0  // when the keyer goes idle, nothing is left inside it
        state = state.copy(isBusy = busy)
        pump()
    }

    private fun handleEcho(byte: Int) {
        val text = state.sentText + byte.toChar()
        state = state.copy(sentText = if (text.length > SENT_LIMIT) text.takeLast(SENT_KEPT) else text)
        if (inFlight > 0) inFlight -= 1
        pump()
    }

    private fun connectionLost() {
        val message = if (state.isTuning) KEYED_WARNING
            else "Lost contact with the keyer. Check the USB cable, then connect again."
        teardown(discardingOutput = true)
        fail(message)
    }

    private fun teardown(discardingOutput: Boolean = false) {
        cancelConnectTimeout?.invoke()
        cancelConnectTimeout = null
        cancelTuneTimeout?.invoke()
        cancelTuneTimeout = null
        val old = port
        port = null
        xoff = false
        paddleBreakIn = false
        pending.clear()
        inFlight = 0
        state = state.copy(
            isConnected = false, isConnecting = false, isBusy = false, isTuning = false, queuedCount = 0,
        )
        old?.close(discardingOutput)
    }

    companion object {
        const val KEYED_WARNING = "Lost contact with the keyer while tuning. YOUR TRANSMITTER MAY " +
            "STILL BE KEYED: check it now, and unplug the keyer if needed."
        const val SENT_LIMIT = 4000
        const val SENT_KEPT = 3000
        const val CONNECT_TIMEOUT = 2_000L
        const val TUNE_LIMIT = 10_000L
        private const val MAX_IN_FLIGHT = 8

        private const val ADMIN = 0x00
        private const val HOST_OPEN = 0x02
        private const val HOST_CLOSE = 0x03
        private const val SET_SPEED = 0x02
        private const val PIN_CONFIG = 0x09
        private const val CLEAR_BUFFER = 0x0A
        private const val KEY_IMMEDIATE = 0x0B
        private const val SET_MODE = 0x0E
        private const val REQUEST_STATUS = 0x15
        /** Iambic B with serial echo. Paddle echo stays off: it would be counted against inFlight. */
        private const val SERIAL_ECHO = 0x04
        private val VERSIONS = 10..31

        private const val SENDABLE = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ./?=+-,'\"():;@"
        private val PLAIN_EQUIVALENTS = mapOf(
            "‘" to "'", "’" to "'", "“" to "\"", "”" to "\"",
            "‐" to "-", "‑" to "-", "‒" to "-", "–" to "-",
            "—" to "-", "−" to "-", "…" to "...",
        )

        private fun characters(text: String) = sequence {
            val breaks = BreakIterator.getCharacterInstance()
            breaks.setText(text)
            var start = breaks.first()
            var end = breaks.next()
            while (end != BreakIterator.DONE) {
                yield(text.substring(start, end))
                start = end
                end = breaks.next()
            }
        }
    }
}
