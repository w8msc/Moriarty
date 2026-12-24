package com.w8msc.moriarty

import java.text.Normalizer
import java.time.Instant
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter

// Pure logic, a port of the desktop app's Adif.cpp; keep the two in step.

/** One contact, always in CW. */
data class Qso(
    val station: String,
    val name: String = "",
    val time: Instant,
    val band: String = "",
    val rstSent: String = "",
    val rstReceived: String = "",
    val numberSent: Int? = null,
    val exchangeReceived: String = "",
    val myCall: String = "",
    val myGrid: String = "",
)

/** The bands offered, with their ADIF names. */
val ADIF_BANDS = listOf(
    "160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m", "4m", "2m", "70cm",
)

/** .adi files are plain ASCII: accents are dropped, and anything else that doesn't fit. */
private fun ascii(text: String) =
    Normalizer.normalize(text, Normalizer.Form.NFKD).filter { it.code in 32..126 }.trim()

private fun field(name: String, text: String): String {
    val value = ascii(text)
    return if (value.isEmpty()) "" else "<$name:${value.length}>$value "
}

private fun utc(time: Instant, pattern: String) =
    DateTimeFormatter.ofPattern(pattern, java.util.Locale.ROOT).withZone(ZoneOffset.UTC).format(time)

fun adifHeader(version: String) = "Moriarty log\n" + field("ADIF_VER", "3.1.4") +
    field("PROGRAMID", "Moriarty") + field("PROGRAMVERSION", version) + "<EOH>\n"

/** The contact as a line of an ADIF (.adi) file. Blank fields are left out. */
fun adifRecord(qso: Qso): String {
    val numberReceived = qso.exchangeReceived.trim().toIntOrNull()?.takeIf { it >= 0 }
    return field("CALL", qso.station) + field("QSO_DATE", utc(qso.time, "yyyyMMdd")) +
        field("TIME_ON", utc(qso.time, "HHmmss")) + field("BAND", qso.band) + field("MODE", "CW") +
        field("RST_SENT", qso.rstSent) + field("RST_RCVD", qso.rstReceived) + field("NAME", qso.name) +
        field("STX", qso.numberSent?.toString() ?: "") +
        (if (numberReceived != null) field("SRX", "$numberReceived")
        else field("SRX_STRING", qso.exchangeReceived)) +
        field("STATION_CALLSIGN", qso.myCall) + field("MY_GRIDSQUARE", qso.myGrid) + "<EOR>\n"
}

/** A usable log file name, with .adi added if needed, or null. */
fun logFileName(text: String): String? {
    val name = text.trim()
    if (name.isEmpty() || name.startsWith('.') || name.any { it in "/\\:*?\"<>|" || it.code < 32 }) return null
    return if (name.endsWith(".adi", true) || name.endsWith(".adif", true)) name else "$name.adi"
}
