package com.w8msc.moriarty

import java.text.BreakIterator
import kotlin.math.abs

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
    /** The paddle is in use, or was until a moment ago: the keyer reports when it's finished. */
    val isPaddling: Boolean = false,
    /** The speed the keyer's knob is set to, whether or not it's used. Null until it reports. */
    val knobWpm: Int? = null,
    val sentText: String = "",
    val droppedText: String = "",
    val queuedCount: Int = 0,
    /** Text from this app is being sent; paddle sending doesn't count. */
    val isSending: Boolean = false,
    /** How much of it has been sent, 0 to 1, by approximate Morse length. */
    val progress: Float = 0f,
    val wpm: Int = 25,
    val radio: Int = 1,
    val error: String? = null,
)

/**
 * Talks to a K1EL WinKeyer or a WinKeyer 2.3 emulator such as the Mortty v5 running K3NG's CW
 * Keyer. Ported to the desktop app's WinKeyer.cpp; keep the two in step. Every call must come from one thread.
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
    private val inFlight = ArrayDeque<Byte>()
    /** Total length of the text being sent, in dits. Zero when none is. */
    private var batchLength = 0
    private var xoff = false
    private var paddleBreakIn = false
    private var knobLowest = 5
    private var knobHighest = 40
    private var knobInterval = 2
    private var knobEnabled = true
    private var cancelConnectTimeout: (() -> Unit)? = null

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

    /**
     * Stops sending, releases the key, returns the keyer to standalone mode and closes the port.
     * Also used when leaving the app, before Android can freeze or kill it.
     */
    fun disconnect() {
        if (state.isConnected) {
            abort()  // otherwise the keyer would finish the text in its buffer
            write(ADMIN, HOST_CLOSE)
        }
        teardown()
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
        val (plain, dropped) = encode(text)
        for (character in plain) {
            pending.addLast(character.code.toByte())
            batchLength += MORSE_LENGTH.getValue(character)
        }
        state = state.copy(droppedText = dropped.joinToString(""))
        pump()
        publishQueue()
    }

    /** Stops sending right away and throws away everything queued. */
    fun abort() {
        clearQueue()
        setPaddling(false)  // a way out if the end of a break-in is missed
        publishQueue()
        if (write(CLEAR_BUFFER)) write(KEY_IMMEDIATE, 0)
    }

    fun setWpm(wpm: Int) {
        state = state.copy(wpm = wpm.coerceIn(5, 60))
        if (state.isConnected) sendSpeed()
    }

    /**
     * The speeds at the two ends of the keyer's speed knob, in WPM. K1EL only documents 32 steps,
     * so a genuine WinKeyer may not reach the top of a wider range.
     */
    fun setKnobRange(lowest: Int, highest: Int) {
        if (lowest == knobLowest && highest == knobHighest) return
        knobLowest = lowest
        knobHighest = highest
        if (state.isConnected) sendKnobRange()  // the keyer answers with the knob's new speed
    }

    /** How far apart the knob's speeds are, in WPM. Used from the next time it's turned. */
    fun setKnobInterval(interval: Int) {
        knobInterval = interval
    }

    /** Whether the knob sets the speed. Turning it on uses the knob's current position. */
    fun setKnobEnabled(enabled: Boolean) {
        if (enabled == knobEnabled) return
        knobEnabled = enabled
        val knob = state.knobWpm
        if (enabled && knob != null && knob != state.wpm) setWpm(knob)
    }

    fun setRadio(radio: Int) {
        if (radio == state.radio) return
        // Never move a live key line from one transmitter to the other.
        if (state.isConnected && (state.isBusy || queued > 0)) abort()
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
                0x80 -> handleSpeedPot(byte)
                else -> handleEcho(byte)
            }
        }
        publishQueue()
    }

    // Private

    private val queued get() = pending.size + inFlight.size

    private fun publishQueue() {
        if (queued == 0 && !state.isBusy) batchLength = 0
        val left = (pending + inFlight).sumOf { MORSE_LENGTH.getValue(it.toInt().toChar()) }
        state = state.copy(
            queuedCount = queued, isSending = batchLength > 0,
            progress = if (batchLength > 0) 1f - left.toFloat() / batchLength else 0f,
        )
    }

    private fun clearQueue() {
        pending.clear()
        inFlight.clear()
        batchLength = 0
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
        sendKnobRange()
        sendPinConfig()
        write(REQUEST_STATUS)
    }

    private fun sendKnobRange() {
        state = state.copy(knobWpm = null)
        write(SETUP_SPEED_POT, knobLowest, knobHighest - knobLowest, 0)
    }

    private fun setPaddling(paddling: Boolean) {
        paddleBreakIn = paddling
        state = state.copy(isPaddling = paddling)
    }

    private fun sendSpeed() {
        write(SET_SPEED, state.wpm)
    }

    private fun sendPinConfig() {
        // PTT + sidetone + key output. The output bits match the desktop app and K3NG, and Radio 1
        // was confirmed on a Mortty v5. K1EL's datasheet has the two swapped.
        write(PIN_CONFIG, 0x01 or 0x02 or (if (state.radio == 1) 0x04 else 0x08))
    }

    private fun pump() {
        if (!state.isConnected) return
        // During a break-in the keyer ignores text, so hold it here until it ends.
        while (!xoff && !paddleBreakIn && inFlight.size < MAX_IN_FLIGHT && pending.isNotEmpty()) {
            if (!write(pending.first().toInt())) return
            inFlight.addLast(pending.removeFirst())
        }
    }

    private fun handleStatus(byte: Int) {
        xoff = byte and 0x01 != 0
        val breakIn = byte and 0x02 != 0
        val busy = byte and 0x04 != 0
        // Only when it starts: status repeats, and text typed since then is kept.
        if (breakIn && !paddleBreakIn) clearQueue()
        setPaddling(breakIn)
        if (!busy) inFlight.clear()  // when the keyer goes idle, nothing is left inside it
        state = state.copy(isBusy = busy)
        pump()
    }

    /**
     * The speed knob was turned. The keyer only reports it; the speed is ours to set. It moves to
     * multiples of the interval, plus the ends of its range, so that it isn't too sensitive.
     */
    private fun handleSpeedPot(byte: Int) {
        val last = state.knobWpm
        // Turned all the way, a knob can stop 1 short of the end of its range, so that counts as the end.
        val margin = if (knobInterval > 1) 1 else 0
        fun toEnd(wpm: Int) = when {
            wpm <= knobLowest + margin -> knobLowest
            wpm >= knobHighest - margin -> knobHighest
            else -> wpm
        }
        val exact = toEnd(knobLowest + (byte and 0x3F))
        val atEnd = exact == knobLowest || exact == knobHighest
        val wpm = if (atEnd) exact else toEnd((exact + knobInterval / 2) / knobInterval * knobInterval)
        if (wpm == last) return  // keep a speed set in the app until the knob really moves
        if (last != null && !atEnd) {
            // Turn a little past halfway to the next speed, so it can't flicker between two.
            val needed = minOf(knobInterval, knobInterval / 2 + 2, abs(wpm - last))
            if (abs(exact - last) < needed) return
        }
        state = state.copy(knobWpm = wpm)
        if (knobEnabled && wpm != state.wpm) setWpm(wpm)
    }

    private fun handleEcho(byte: Int) {
        val text = state.sentText + byte.toChar()
        state = state.copy(sentText = if (text.length > SENT_LIMIT) text.takeLast(SENT_KEPT) else text)
        inFlight.removeFirstOrNull()
        pump()
    }

    private fun connectionLost() {
        val message = "Lost contact with the keyer. Check the USB cable, then connect again."
        teardown(discardingOutput = true)
        fail(message)
    }

    private fun teardown(discardingOutput: Boolean = false) {
        cancelConnectTimeout?.invoke()
        cancelConnectTimeout = null
        val old = port
        port = null
        xoff = false
        setPaddling(false)
        clearQueue()
        state = state.copy(
            knobWpm = null,
            isConnected = false, isConnecting = false, isBusy = false, queuedCount = 0,
            isSending = false, progress = 0f,
        )
        old?.close(discardingOutput)
    }

    companion object {
        const val SENT_LIMIT = 4000
        const val SENT_KEPT = 3000
        const val CONNECT_TIMEOUT = 2_000L
        private const val MAX_IN_FLIGHT = 8

        private const val ADMIN = 0x00
        private const val HOST_OPEN = 0x02
        private const val HOST_CLOSE = 0x03
        private const val SET_SPEED = 0x02
        private const val SETUP_SPEED_POT = 0x05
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

        /** Roughly how long each character takes, in dits, including the gap after it. */
        private val MORSE_LENGTH: Map<Char, Int> = (
            "A.- B-... C-.-. D-.. E. F..-. G--. H.... I.. J.--- K-.- L.-.. M-- N-. O--- P.--. " +
                "Q--.- R.-. S... T- U..- V...- W.-- X-..- Y-.-- Z--.. 0----- 1.---- 2..--- " +
                "3...-- 4....- 5..... 6-.... 7--... 8---.. 9----. ..-.-.- /-..-. ?..--.. =-...- " +
                "+.-.-. --....- ,--..-- '.----. \".-..-. (-.--. )-.--.- :---... ;-.-.-. @.--.-."
            ).split(" ").associate { entry ->
                entry[0] to entry.drop(1).map { if (it == '-') 4 else 2 }.sum() + 2
            } + (' ' to 4)

        /** What will be sent for [text], and the characters that can't be. */
        fun encode(text: String): Pair<String, Set<String>> {
            val sent = StringBuilder()
            val dropped = LinkedHashSet<String>()
            // Go by whole characters, so an accented letter is reported, not partly sent.
            for (character in characters(text)) {
                val plain = when {
                    character.all(Char::isWhitespace) -> " "
                    else -> PLAIN_EQUIVALENTS[character] ?: character.uppercase()
                }
                if (plain.all { it in SENDABLE }) sent.append(plain) else dropped.add(character)
            }
            return sent.toString() to dropped
        }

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
