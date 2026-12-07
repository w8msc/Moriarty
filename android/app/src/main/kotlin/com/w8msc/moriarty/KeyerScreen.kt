package com.w8msc.moriarty

import android.content.res.Configuration
import android.os.SystemClock
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/** The main screen or Settings. One activity, so opening Settings doesn't interrupt sending. */
@Composable
fun MoriartyScreen(controller: KeyerController, state: KeyerState, exit: () -> Unit) {
    var showSettings by rememberSaveable { mutableStateOf(false) }
    val draft = rememberSaveable(stateSaver = TextFieldValue.Saver) { mutableStateOf(TextFieldValue()) }
    val guard = remember { TapGuard() }
    SideEffect { guard.update(state.isSending, SystemClock.uptimeMillis()) }

    Surface(Modifier.fillMaxSize()) {
        if (showSettings) {
            BackHandler { showSettings = false }
            SettingsScreen(controller, state) { showSettings = false }
        } else {
            KeyerScreen(controller, state, draft, guard, { showSettings = true }, exit)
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
private fun KeyerScreen(
    controller: KeyerController,
    state: KeyerState,
    draftState: MutableState<TextFieldValue>,
    guard: TapGuard,
    openSettings: () -> Unit,
    exit: () -> Unit,
) {
    val colors = MaterialTheme.colorScheme
    var draft by draftState
    val landscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE
    val setDraft = { text: String -> draft = TextFieldValue(text, TextRange(text.length)) }
    val submit = { text: String ->
        if (state.isConnected && text.isNotBlank()) {
            controller.post { it.send("$text ") }
            setDraft("")
        }
    }

    Column(
        Modifier.safeDrawingPadding()
            // In landscape it doesn't all fit, so the whole screen scrolls.
            .then(if (landscape) Modifier.verticalScroll(rememberScrollState()) else Modifier)
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        TopBar(controller, state, openSettings, exit)
        Controls(controller, state)

        val scroll = rememberScrollState()
        LaunchedEffect(state.sentText, scroll.maxValue) { scroll.scrollTo(scroll.maxValue) }
        SelectionContainer(
            (if (landscape) Modifier.height(110.dp) else Modifier.weight(1f))
                .fillMaxWidth().background(colors.surfaceVariant).verticalScroll(scroll)
        ) {
            Text(
                state.sentText.ifEmpty { "Sent CW appears here." },
                Modifier.padding(10.dp),
                color = colors.onSurfaceVariant, fontFamily = FontFamily.Monospace, fontSize = 20.sp,
            )
        }
        TextButton(
            { controller.post { it.clearSentText() } }, Modifier.align(Alignment.End),
            enabled = state.sentText.isNotEmpty(),
        ) { Text("Clear") }
        if (state.droppedText.isNotEmpty()) {
            Text(
                "Not sent (no Morse equivalent): ${state.droppedText}",
                Modifier.semantics { liveRegion = LiveRegionMode.Polite },
                color = colors.error,
            )
        }
        MacroButtons(controller.settings, state.isConnected) { index, macro ->
            val text = joinText(
                draft.text, macro.expand(controller.settings.myCall, controller.settings.grid),
            )
            if (!macro.sends) setDraft(text)
            else if (guard.macro(index, SystemClock.uptimeMillis())) submit(text)
        }
        OutlinedTextField(
            draft, { draft = it }, Modifier.fillMaxWidth(), singleLine = true,
            label = { Text("Text to send") },
            keyboardOptions = KeyboardOptions(
                capitalization = KeyboardCapitalization.Characters,
                autoCorrectEnabled = false,  // it would rewrite call signs
                imeAction = ImeAction.Send,
            ),
            keyboardActions = KeyboardActions(onSend = { submit(draft.text) }),
        )
        SendButton(state, canSend = state.isConnected && draft.text.isNotBlank()) {
            when (guard.tap(SystemClock.uptimeMillis())) {
                TapGuard.Action.SEND -> submit(draft.text)
                TapGuard.Action.STOP -> controller.post { if (it.state.isConnected) it.abort() }
                TapGuard.Action.IGNORE -> {}
            }
        }
    }
}

@Composable
private fun TopBar(controller: KeyerController, state: KeyerState, openSettings: () -> Unit, exit: () -> Unit) {
    val devices by controller.devices.collectAsState()
    val selected = controller.selected(devices)
    val idle = !state.isConnected && !state.isConnecting
    val status = when {
        !idle || selected != null -> statusText(state)
        controller.settings.keyer != null && devices.isNotEmpty() -> "Saved keyer not found"
        else -> "No keyer found"
    }
    val dot = when {
        state.isBusy -> Color(0xFFEF8C00)
        state.isConnected -> Color(0xFF2E9E44)
        else -> Color.Gray
    }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Box(Modifier.size(10.dp).background(dot, CircleShape))
        Text(status, Modifier.weight(1f))
        Button(
            { if (state.isConnected) controller.post { it.disconnect() } else controller.connect() },
            enabled = state.isConnected || (idle && selected != null),
        ) { Text(if (state.isConnected) "Disconnect" else "Connect") }
        MainMenu(openSettings, exit)
    }
}

@Composable
private fun MainMenu(openSettings: () -> Unit, exit: () -> Unit) {
    var open by remember { mutableStateOf(false) }
    var showAbout by rememberSaveable { mutableStateOf(false) }
    Box {
        IconButton({ open = true }, Modifier.semantics { contentDescription = "Menu" }) {
            Text("⋮", fontSize = 24.sp)
        }
        DropdownMenu(open, { open = false }) {
            DropdownMenuItem({ Text("Settings") }, { open = false; openSettings() })
            DropdownMenuItem({ Text("About") }, { open = false; showAbout = true })
            HorizontalDivider()
            DropdownMenuItem({ Text("Exit") }, { open = false; exit() })
        }
    }
    if (showAbout) {
        val context = LocalContext.current
        val version = remember { context.packageManager.getPackageInfo(context.packageName, 0).versionName }
        AlertDialog(
            onDismissRequest = { showAbout = false },
            confirmButton = { TextButton({ showAbout = false }) { Text("OK") } },
            title = { Text("Moriarty") },
            text = {
                Text(
                    "Version $version\n\nSends Morse code through a K1EL WinKeyer or a compatible " +
                        "keyer, such as the Mortty.\n\nUses usb-serial-for-android (MIT License)."
                )
            },
        )
    }
}

private fun statusText(state: KeyerState): String {
    if (state.isConnecting) return "Connecting…"
    if (!state.isConnected) return "Not connected"
    val version = state.firmwareVersion?.let { "WinKeyer ${it / 10}.${it % 10}" } ?: "WinKeyer"
    return if (state.isBusy) "$version, sending" else version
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
}

/** Two rows of five. Filled buttons transmit at once; outlined ones only fill the text box. */
@Composable
private fun MacroButtons(settings: AppSettings, connected: Boolean, onTap: (Int, Macro) -> Unit) {
    settings.macros.withIndex().chunked(5).forEach { row ->
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            row.forEach { (index, macro) ->
                val ready = !macro.isEmpty && macro.missing(settings.myCall, settings.grid) == null
                val modifier = Modifier.weight(1f)
                val padding = PaddingValues(2.dp)
                val label = @Composable {
                    Text(if (macro.isEmpty) "" else macro.label, maxLines = 1, fontSize = 13.sp, softWrap = false)
                }
                if (macro.sends) Button(
                    { onTap(index, macro) }, modifier, enabled = ready && connected, contentPadding = padding,
                ) { label() }
                else OutlinedButton(
                    { onTap(index, macro) }, modifier, enabled = ready, contentPadding = padding,
                ) { label() }
            }
        }
    }
}

/** Send, or while sending, Stop with the progress behind it. */
@Composable
private fun SendButton(state: KeyerState, canSend: Boolean, onTap: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    val (back, front) = when {
        state.isSending -> colors.errorContainer to colors.onErrorContainer
        canSend -> colors.primary to colors.onPrimary
        else -> colors.onSurface.copy(alpha = 0.12f) to colors.onSurface.copy(alpha = 0.38f)
    }
    val fill = colors.error.copy(alpha = 0.35f)
    Row(
        Modifier.fillMaxWidth().height(56.dp).clip(CircleShape).background(back)
            .drawBehind { drawRect(fill, size = Size(size.width * state.progress, size.height)) }
            .clickable(enabled = state.isSending || canSend, role = Role.Button, onClick = onTap)
            .padding(horizontal = 24.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.Center,
    ) {
        Text(if (state.isSending) "Stop" else "Send", color = front, fontSize = 18.sp)
        if (state.isSending) {
            Spacer(Modifier.weight(1f))
            Text("${state.queuedCount} left", color = front)
        }
    }
}
