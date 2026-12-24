package com.w8msc.moriarty

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import java.time.Instant

/** The contact being made: what's in its boxes, and the QSO number sent. Use it from the main thread. */
class Contact(private val settings: AppSettings) {
    var station by mutableStateOf("")
        private set
    var name by mutableStateOf("")
    var rstSent by mutableStateOf(USUAL_RST)
        private set
    var rstReceived by mutableStateOf(USUAL_RST)
        private set
    var exchange by mutableStateOf("")

    /** The QSO number last sent to this station, if any. */
    private var numberSent: Int? = null

    /** Logging has already moved on to the next number, so <NEXT> mustn't as well. */
    private var countedByLog = false

    val isBlank get() = station.isEmpty() && name.isEmpty() && exchange.isEmpty() &&
        rstSent == USUAL_RST && rstReceived == USUAL_RST

    val values get() = MacroValues(settings.myCall, settings.grid, settings.qsoNumber, station, name.trim())

    fun updateStation(text: String) {
        station = text.uppercase().filter { it in 'A'..'Z' || it in '0'..'9' || it == '/' }.take(20)
    }

    fun updateRstSent(text: String) { rstSent = rst(text) }
    fun updateRstReceived(text: String) { rstReceived = rst(text) }
    private fun rst(text: String) = text.filter { it in '1'..'9' }.take(3)

    /** Call after a macro has been sent, or has filled the text box. */
    fun used(macro: Macro) {
        val hasNumber = Macro.NUMBER in macro.message
        if (hasNumber) numberSent = settings.qsoNumber
        if (!macro.sends) return
        if (hasNumber) countedByLog = false
        if (macro.countsQso) {
            if (!countedByLog) settings.updateQsoNumber(settings.qsoNumber + 1)
            countedByLog = false
        }
    }

    fun qso(time: Instant) = Qso(
        station, name, time, settings.band, rstSent, rstReceived, numberSent, exchange, settings.myCall, settings.grid,
    )

    /** Call once it's safely in the log. */
    fun logged() {
        // A macro with <NEXT> may have moved on already.
        if (numberSent == settings.qsoNumber) {
            settings.updateQsoNumber(settings.qsoNumber + 1)
            countedByLog = true
        }
        clear()
    }

    fun clear() {
        station = ""
        name = ""
        exchange = ""
        rstSent = USUAL_RST
        rstReceived = USUAL_RST
        numberSent = null
    }

    private companion object {
        const val USUAL_RST = "599"
    }
}
