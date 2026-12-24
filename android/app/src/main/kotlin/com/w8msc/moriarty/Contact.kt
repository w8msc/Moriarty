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
        if (Macro.NUMBER in macro.message) numberSent = settings.qsoNumber
    }

    fun qso(time: Instant) = Qso(
        station, name, time, settings.band, rstSent, rstReceived, numberSent, exchange, settings.myCall, settings.grid,
    )

    /** Call once it's safely in the log. */
    fun logged() {
        if (numberSent == settings.qsoNumber) settings.updateQsoNumber(settings.qsoNumber + 1)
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
