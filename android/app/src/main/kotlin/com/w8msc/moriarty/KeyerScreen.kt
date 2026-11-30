package com.w8msc.moriarty

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

@Composable
fun KeyerScreen(controller: KeyerController, state: KeyerState) {
    val colors = MaterialTheme.colorScheme
    Surface(Modifier.fillMaxSize()) {
        Column(
            Modifier.safeDrawingPadding().padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            ConnectionBar(controller, state)
            Controls(controller, state)

            val scroll = rememberScrollState()
            LaunchedEffect(state.sentText, scroll.maxValue) { scroll.scrollTo(scroll.maxValue) }
            SelectionContainer(
                Modifier.weight(1f).fillMaxWidth().background(colors.surfaceVariant).verticalScroll(scroll)
            ) {
                Text(
                    state.sentText.ifEmpty { "Sent CW appears here." },
                    Modifier.padding(10.dp),
                    color = colors.onSurfaceVariant, fontFamily = FontFamily.Monospace, fontSize = 20.sp,
                )
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("${state.queuedCount} waiting", Modifier.weight(1f))
                TextButton({ controller.post { it.clearSentText() } }, enabled = state.sentText.isNotEmpty()) {
                    Text("Clear")
                }
            }
            if (state.droppedText.isNotEmpty()) {
                Text(
                    "Not sent (no Morse equivalent): ${state.droppedText}",
                    Modifier.semantics { liveRegion = LiveRegionMode.Polite },
                    color = colors.error,
                )
            }
            InputRow(controller, state.isConnected)
        }
    }
    state.error?.let { message ->
        AlertDialog(
            onDismissRequest = {},
            confirmButton = { TextButton({ controller.post { it.dismissError() } }) { Text("OK") } },
            title = { Text("Keyer problem") },
            text = { Text(message) },
        )
    }
}

@Composable
private fun ConnectionBar(controller: KeyerController, state: KeyerState) {
    val devices by controller.devices.collectAsState()
    var selectedName by rememberSaveable { mutableStateOf<String?>(null) }
    var twoStopBits by rememberSaveable { mutableStateOf(false) }
    var menuOpen by remember { mutableStateOf(false) }
    val selected = devices.firstOrNull { it.deviceName == selectedName } ?: devices.firstOrNull()
    val idle = !state.isConnected && !state.isConnecting

    Row(verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.weight(1f)) {
            OutlinedButton({ menuOpen = true }, enabled = idle && devices.isNotEmpty()) {
                Text(selected?.run { productName ?: deviceName } ?: "No keyer found", maxLines = 1)
            }
            DropdownMenu(menuOpen, { menuOpen = false }) {
                devices.forEach { device ->
                    DropdownMenuItem(
                        { Text(device.productName ?: device.deviceName) },
                        { selectedName = device.deviceName; menuOpen = false },
                    )
                }
            }
        }
        Button(
            {
                if (state.isConnected) controller.post { it.disconnect() }
                else selected?.let { controller.connect(it.deviceName, twoStopBits) }
            },
            enabled = state.isConnected || (idle && selected != null),
        ) { Text(if (state.isConnected) "Disconnect" else "Connect") }
    }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(statusText(state), Modifier.weight(1f),
            color = if (state.isTuning) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurface)
        Text("2 stop bits (K1EL)")
        Checkbox(
            twoStopBits, { twoStopBits = it }, enabled = idle,
            modifier = Modifier.semantics { contentDescription = "2 stop bits, for a genuine K1EL WinKeyer" },
        )
    }
}

private fun statusText(state: KeyerState): String {
    if (state.isConnecting) return "Connecting…"
    if (!state.isConnected) return "Not connected"
    val version = state.firmwareVersion?.let { "WinKeyer ${it / 10}.${it % 10}" } ?: "WinKeyer"
    return when {
        state.isTuning -> "$version, KEY DOWN"
        state.isBusy -> "$version, sending"
        else -> version
    }
}

@Composable
private fun Controls(controller: KeyerController, state: KeyerState) {
    val on = state.isConnected
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        TextButton({ controller.post { it.setWpm(it.state.wpm - 1) } }, enabled = on,
            modifier = Modifier.semantics { contentDescription = "Slower" }) { Text("−", fontSize = 22.sp) }
        Text("${state.wpm} WPM")
        TextButton({ controller.post { it.setWpm(it.state.wpm + 1) } }, enabled = on,
            modifier = Modifier.semantics { contentDescription = "Faster" }) { Text("+", fontSize = 22.sp) }
        Spacer(Modifier.weight(1f))
        Text("Radio")
        for (radio in 1..2) {
            FilterChip(state.radio == radio, { controller.post { it.setRadio(radio) } }, { Text("$radio") },
                enabled = on, modifier = Modifier.semantics { contentDescription = "Radio $radio" })
        }
    }
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Button(
            { controller.post { it.tune(!it.state.isTuning) } }, Modifier.weight(1f), enabled = on,
            colors = if (state.isTuning) ButtonDefaults.buttonColors(MaterialTheme.colorScheme.error)
                else ButtonDefaults.filledTonalButtonColors(),
        ) { Text(if (state.isTuning) "Key up" else "Tune") }
        Button({ controller.post { it.abort() } }, Modifier.weight(1f), enabled = on) { Text("Stop sending") }
    }
}

@Composable
private fun InputRow(controller: KeyerController, enabled: Boolean) {
    var draft by rememberSaveable { mutableStateOf("") }
    val submit = {
        if (enabled && draft.isNotEmpty()) {
            val text = "$draft "
            controller.post { it.send(text) }
            draft = ""
        }
    }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        OutlinedTextField(
            draft, { draft = it }, Modifier.weight(1f), enabled = enabled, singleLine = true,
            label = { Text("Text to send") },
            keyboardOptions = KeyboardOptions(
                capitalization = KeyboardCapitalization.Characters,
                autoCorrectEnabled = false,  // it would rewrite call signs
                imeAction = ImeAction.Send,
            ),
            keyboardActions = KeyboardActions(onSend = { submit() }),
        )
        Button(submit, enabled = enabled && draft.isNotEmpty()) { Text("Send") }
    }
}
