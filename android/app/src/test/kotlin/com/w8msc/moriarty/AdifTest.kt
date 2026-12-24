package com.w8msc.moriarty

import java.time.Instant
import org.junit.Assert.*
import org.junit.Test

/** The same expectations as the desktop app's AdifTest. */
class AdifTest {
    private val time = Instant.parse("2026-12-23T20:05:09Z")

    @Test fun writesAllFields() = assertEquals(
        "<CALL:7>K1ABC/P <QSO_DATE:8>20261223 <TIME_ON:6>200509 <BAND:3>20m <MODE:2>CW " +
            "<RST_SENT:3>599 <RST_RCVD:3>579 <NAME:3>Bob <STX:1>7 <SRX:2>12 " +
            "<STATION_CALLSIGN:4>W1AW <MY_GRIDSQUARE:4>FN31 <EOR>\n",
        adifRecord(Qso("K1ABC/P", "Bob", time, "20m", "599", "579", 7, "012", "W1AW", "FN31")),
    )

    @Test fun leavesOutBlankFields() = assertEquals(
        "<CALL:5>K1ABC <QSO_DATE:8>20261223 <TIME_ON:6>200509 <MODE:2>CW <EOR>\n",
        adifRecord(Qso("K1ABC", time = time)),
    )

    @Test fun keepsToAsciiWithRightLengths() {
        val record = adifRecord(Qso("K1ABC", "José ☺", time, exchangeReceived = "4A MI"))
        assertTrue(record, "<NAME:4>Jose " in record)
        assertTrue(record, "<SRX_STRING:5>4A MI " in record)
    }

    @Test fun checksFileNames() {
        assertEquals("contest.adi", logFileName(" contest "))
        assertEquals("a.ADI", logFileName("a.ADI"))
        assertEquals("a.adif", logFileName("a.adif"))
        for (bad in listOf("", " ", "a/b", "..", "a:b", "a\\b")) assertNull(bad, logFileName(bad))
    }
}
