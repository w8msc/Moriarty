package com.w8msc.moriarty

// Pure logic, ported to AppSettings.swift; keep the two in step.

/**
 * A one-touch message. <MYCALL> and <GRID> are filled in when it's tapped. One ending in <TX> is
 * sent at once, along with whatever is in the text box; the rest are only added to the box.
 */
data class Macro(val label: String, val message: String) {
    val isEmpty get() = message.isBlank()
    val sends get() = message.trimEnd().endsWith(TX, ignoreCase = true)

    /** The text to send, without <TX>. */
    fun expand(call: String, grid: String): String {
        val body = if (sends) message.trimEnd().dropLast(TX.length) else message
        return body.replace(MYCALL, call, ignoreCase = true).replace(GRID, grid, ignoreCase = true)
    }

    /** Why it can't be used, or null. */
    fun missing(call: String, grid: String): String? = when {
        message.contains(MYCALL, ignoreCase = true) && call.isEmpty() -> "Needs My call"
        message.contains(GRID, ignoreCase = true) && grid.isEmpty() -> "Needs grid square"
        else -> null
    }

    /** What is wrong with the message, or null. */
    fun problem(): String? {
        val body = if (sends) message.trimEnd().dropLast(TX.length) else message
        if (body.contains(TX, ignoreCase = true)) return "$TX can only be used once, at the end."
        val plain = body.replace(MYCALL, "", ignoreCase = true).replace(GRID, "", ignoreCase = true)
        if ('<' in plain || '>' in plain) return "Use only $MYCALL, $GRID and $TX in < >."
        val dropped = WinKeyer.encode(plain).second
        return if (dropped.isEmpty()) null else "No Morse equivalent: ${dropped.joinToString("")}"
    }

    companion object {
        const val TX = "<TX>"
        const val MYCALL = "<MYCALL>"
        const val GRID = "<GRID>"
        const val MAX_LABEL = 6
    }
}

val STARTER_MACROS = listOf(
    Macro("CQ", "CQ CQ CQ DE <MYCALL> <MYCALL> K<TX>"),
    Macro("CALL", "<MYCALL><TX>"),
    Macro("DE", "DE <MYCALL> K<TX>"),
    Macro("RST", "UR RST 599 599 "),
    Macro("NAME", "NAME "),
    Macro("QTH", "QTH "),
    Macro("GRID", "GRID <GRID> "),
    Macro("AGN", "AGN?<TX>"),
    Macro("TU 73", "TU 73 DE <MYCALL><TX>"),
    Macro("QRZ", "QRZ? DE <MYCALL> K<TX>"),
)

fun isValidCall(text: String) = Regex("[A-Z0-9]+(/[A-Z0-9]+)*").matches(text)

fun isValidGrid(text: String) = Regex("[A-R]{2}[0-9]{2}([A-X]{2})?").matches(text)

/** Adds macro text after what's in the box, with a space between them if there isn't one. */
fun joinText(box: String, addition: String): String =
    if (box.isEmpty() || addition.isEmpty() || box.last().isWhitespace() || addition.first().isWhitespace())
        box + addition
    else "$box $addition"

/** Ignores taps that probably weren't meant for what the button has just become. */
class TapGuard {
    enum class Action { SEND, STOP, IGNORE }

    private var wasSending = false
    private var stoppedAt = LONG_AGO
    private var sentAt = LONG_AGO
    private var macroAt = LONG_AGO
    private var lastMacro = -1

    /** Call whenever the button's meaning may have changed. */
    fun update(isSending: Boolean, now: Long) {
        if (wasSending && !isSending) stoppedAt = now
        wasSending = isSending
    }

    fun tap(now: Long): Action = when {
        now - sentAt < DOUBLE_TAP -> Action.IGNORE
        wasSending -> Action.STOP
        // A tap meant for Stop, just too late, must not transmit the next draft.
        now - stoppedAt < AFTER_STOP -> Action.IGNORE
        else -> { sentAt = now; Action.SEND }
    }

    /** False for a quick repeat of the same macro. */
    fun macro(index: Int, now: Long): Boolean {
        if (index == lastMacro && now - macroAt < AFTER_STOP) return false
        lastMacro = index
        macroAt = now
        return true
    }

    companion object {
        const val AFTER_STOP = 500L
        const val DOUBLE_TAP = 300L
        private const val LONG_AGO = -1_000_000L
    }
}
