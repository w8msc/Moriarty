package com.w8msc.moriarty

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

private class CutNumber(val digit: String, val morse: String, val cut: String?, val cutMorse: String = "")

private val CUT_NUMBERS = listOf(
    CutNumber("1", ".----", "A", ".-"), CutNumber("2", "..---", "U", "..-"),
    CutNumber("3", "...--", "V", "...-"), CutNumber("4", "....-", null),
    CutNumber("5", ".....", "E", "."), CutNumber("6", "-....", null),
    CutNumber("7", "--...", "B", "-..."), CutNumber("8", "---..", "D", "-.."),
    CutNumber("9", "----.", "N", "-."), CutNumber("0", "-----", "T", "-"),
)

/** The letters sent in place of digits. */
@Composable
fun CutNumbers(close: () -> Unit) = AlertDialog(
    onDismissRequest = close,
    confirmButton = { TextButton(close) { Text("Close") } },
    title = { Text("Cut numbers") },
    text = {
        Column(Modifier.verticalScroll(rememberScrollState()), Arrangement.spacedBy(8.dp)) {
            Text("Short letters sent in place of long digits.")
            for (row in CUT_NUMBERS) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(row.digit, Modifier.width(24.dp), fontSize = 20.sp, fontWeight = FontWeight.Bold)
                    Box(Modifier.weight(1.4f)) { Morse(row.morse) }
                    Text(row.cut ?: "–", Modifier.width(28.dp).semantics { if (row.cut == null) contentDescription = "none" },
                        fontSize = 20.sp, fontWeight = FontWeight.Bold)
                    Box(Modifier.weight(1f)) { Morse(row.cutMorse) }
                }
            }
            Text("T and N are the most common, then A. The rest are rarer.")
            Text("5NN = 599   TT1 = 001   1T = 10   NA = 91")
            Text("Type the letters in a macro to send them, as in 5NN. # always sends full digits.")
        }
    },
)

/** Drawn, since in most fonts dots and dashes are tiny. A dash is as long as three dots. */
@Composable
private fun Morse(marks: String) {
    if (marks.isEmpty()) return
    val color = MaterialTheme.colorScheme.onSurface
    val units = marks.sumOf { if (it == '.') 2 else 4 } - 1
    Canvas(
        Modifier.size(width = (units * 6).dp, height = 7.dp).semantics {
            contentDescription = marks.map { if (it == '.') "dot" else "dash" }.joinToString(" ")
        }
    ) {
        val unit = size.width / units
        var x = 0f
        for (mark in marks) {
            val length = if (mark == '.') unit else unit * 3
            drawRoundRect(color, Offset(x, (size.height - unit) / 2), Size(length, unit), CornerRadius(unit / 2))
            x += length + unit
        }
    }
}
