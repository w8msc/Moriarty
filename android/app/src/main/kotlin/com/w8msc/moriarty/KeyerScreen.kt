package com.w8msc.moriarty

import android.content.res.Configuration
import android.os.SystemClock
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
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
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.Dp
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
    controller.logProblem?.let { message ->
        AlertDialog(
            onDismissRequest = {},
            confirmButton = { TextButton({ controller.logProblem = null }) { Text("OK") } },
            title = { Text("Not logged") },
            text = { Text(message) },
        )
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
    val screen = LocalConfiguration.current
    val landscape = screen.orientation == Configuration.ORIENTATION_LANDSCAPE
    val sideBySide = landscape && screen.screenWidthDp >= 600
    val setDraft = { text: String -> draft = TextFieldValue(text, TextRange(text.length)) }
    val submit = { text: String ->
        if (state.isConnected && text.isNotBlank()) {
            controller.post { it.send("$text ") }
            setDraft("")
        }
    }

    val controls: @Composable ColumnScope.() -> Unit = {
        Controls(controller, state)
        Lights(controller, state)
    }
    // The sent text and the contact. [fill] gives the text whatever height is left over.
    val contactPart: @Composable ColumnScope.(Boolean) -> Unit = { fill ->
        val scroll = rememberScrollState()
        LaunchedEffect(state.sentText, scroll.maxValue) { scroll.scrollTo(scroll.maxValue) }
        SelectionContainer(
            (if (fill) Modifier.weight(1f) else Modifier.height(110.dp))
                .fillMaxWidth().background(colors.surfaceVariant).verticalScroll(scroll)
        ) {
            Text(
                state.sentText.ifEmpty { "Sent CW appears here." },
                Modifier.padding(10.dp),
                color = colors.onSurfaceVariant, fontFamily = FontFamily.Monospace, fontSize = 20.sp,
            )
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            QsoNumber(controller.settings)
            Spacer(Modifier.weight(1f))
            TextButton({ controller.post { it.clearSentText() } }, enabled = state.sentText.isNotEmpty()) {
                Text("Clear Text")
            }
        }
        ContactBoxes(controller)
    }
    val macros: @Composable ColumnScope.(Dp) -> Unit = { height ->
        if (state.droppedText.isNotEmpty()) {
            Text(
                "Not sent (no Morse equivalent): ${state.droppedText}",
                Modifier.semantics { liveRegion = LiveRegionMode.Polite },
                color = colors.error,
            )
        }
        val contact = controller.contact
        MacroButtons(controller.settings, contact.values, state.isConnected, height) { index, macro ->
            val text = joinText(draft.text, macro.expand(contact.values))
            if (!macro.sends) {
                setDraft(text)
                contact.used(macro)
            } else if (guard.macro(index, SystemClock.uptimeMillis()) && state.isConnected && text.isNotBlank()) {
                submit(text)
                contact.used(macro)
                if (macro.logs) controller.log()
            }
        }
    }
    val input: @Composable ColumnScope.() -> Unit = {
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

    val spacing = Arrangement.spacedBy(8.dp)
    val whole = Modifier.safeDrawingPadding().padding(16.dp)
    if (sideBySide) {
        // Stop and the text box stay in reach on the right, even with the keyboard up.
        Row(whole, horizontalArrangement = Arrangement.spacedBy(24.dp)) {
            FillOrScroll(Modifier.weight(1f).fillMaxHeight(), enough = 420.dp) { fill ->
                TopBar(controller, state, openSettings, exit)
                contactPart(fill)
            }
            Column(Modifier.weight(1f).fillMaxHeight(), verticalArrangement = spacing) {
                FillOrScroll(Modifier.weight(1f), enough = 340.dp) { roomy ->
                    controls()
                    if (roomy) Spacer(Modifier.weight(1f))
                    macros(if (roomy) 64.dp else ButtonDefaults.MinHeight)
                }
                input()
            }
        }
    } else if (landscape) {
        // A small window: it doesn't all fit, so the whole screen scrolls.
        Column(whole.verticalScroll(rememberScrollState()), verticalArrangement = spacing) {
            TopBar(controller, state, openSettings, exit)
            controls()
            contactPart(false)
            macros(ButtonDefaults.MinHeight)
            input()
        }
    } else {
        // The macros, text box and Stop stay in reach, even with the keyboard up.
        Column(whole, verticalArrangement = spacing) {
            FillOrScroll(Modifier.weight(1f), enough = 500.dp) { fill ->
                TopBar(controller, state, openSettings, exit)
                controls()
                contactPart(fill)
            }
            macros(ButtonDefaults.MinHeight)
            input()
        }
    }
}

/** A column that scrolls unless its height is [enough]. [content] is told whether it is. */
@Composable
private fun FillOrScroll(modifier: Modifier, enough: Dp, content: @Composable ColumnScope.(Boolean) -> Unit) {
    BoxWithConstraints(modifier) {
        val fill = maxHeight >= enough
        val scroll = rememberScrollState()
        Column(
            if (fill) Modifier.fillMaxSize() else Modifier.fillMaxWidth().verticalScroll(scroll),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) { content(fill) }
    }
}

/** The next number to send, for contests. Tap it to change it. */
@Composable
private fun QsoNumber(settings: AppSettings) {
    var editing by rememberSaveable { mutableStateOf(false) }
    TextButton({ editing = true }) { Text("Next QSO ${qsoNumberText(settings.qsoNumber)}") }
    if (!editing) return
    var text by rememberSaveable { mutableStateOf(settings.qsoNumber.toString()) }
    val number = text.toIntOrNull()?.takeIf { it in 1..AppSettings.MAX_QSO }
    AlertDialog(
        onDismissRequest = { editing = false },
        title = { Text("Next QSO number") },
        text = {
            OutlinedTextField(
                text, { new -> text = new.filter { it in '0'..'9' }.take(5) }, singleLine = true,
                label = { Text("Number") }, isError = number == null,
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
            )
        },
        confirmButton = {
            TextButton({ settings.updateQsoNumber(number!!); editing = false }, enabled = number != null) { Text("Save") }
        },
        dismissButton = { TextButton({ editing = false }) { Text("Cancel") } },
    )
}

/** The other station, and the rest of what's logged. */
@Composable
private fun ContactBoxes(controller: KeyerController) {
    val contact = controller.contact
    val settings = controller.settings
    val gap = Arrangement.spacedBy(8.dp)
    val capitals = KeyboardOptions(
        capitalization = KeyboardCapitalization.Characters, autoCorrectEnabled = false, imeAction = ImeAction.Next,
    )
    val digits = KeyboardOptions(keyboardType = KeyboardType.Number, imeAction = ImeAction.Next)

    Row(horizontalArrangement = gap) {
        OutlinedTextField(contact.station, contact::updateStation, Modifier.weight(1f), singleLine = true,
            label = { Text("Station") }, keyboardOptions = capitals)
        OutlinedTextField(contact.name, { contact.name = it.take(30) }, Modifier.weight(1f), singleLine = true,
            label = { Text("Name") },
            keyboardOptions = capitals.copy(capitalization = KeyboardCapitalization.Words))
    }
    Row(horizontalArrangement = gap) {
        OutlinedTextField(contact.rstSent, contact::updateRstSent, Modifier.weight(1f), singleLine = true,
            label = { Text("RST sent", maxLines = 1) }, keyboardOptions = digits)
        OutlinedTextField(contact.rstReceived, contact::updateRstReceived, Modifier.weight(1f), singleLine = true,
            label = { Text("RST rcvd", maxLines = 1) }, keyboardOptions = digits)
        OutlinedTextField(contact.exchange, { contact.exchange = it.take(30) }, Modifier.weight(1.3f),
            singleLine = true, label = { Text("Exch rcvd", maxLines = 1) }, keyboardOptions = capitals)
    }
    Row(horizontalArrangement = gap, verticalAlignment = Alignment.CenterVertically) {
        var choosing by remember { mutableStateOf(false) }
        Box {
            OutlinedButton({ choosing = true }) { Text(settings.band.ifEmpty { "Band" }) }
            DropdownMenu(choosing, { choosing = false }) {
                for (band in ADIF_BANDS) DropdownMenuItem({ Text(band) }, { settings.updateBand(band); choosing = false })
            }
        }
        Text(
            controller.logNote ?: "", Modifier.weight(1f).semantics { liveRegion = LiveRegionMode.Polite },
            fontSize = 12.sp, maxLines = 2,
        )
        TextButton(contact::clear, enabled = !contact.isBlank && !controller.isLogging) { Text("Clear") }
        Button(controller::log, enabled = contact.station.isNotEmpty() && !controller.isLogging) { Text("Log") }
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
    var showCutNumbers by rememberSaveable { mutableStateOf(false) }
    Box {
        IconButton({ open = true }, Modifier.semantics { contentDescription = "Menu" }) {
            Text("⋮", fontSize = 24.sp)
        }
        DropdownMenu(open, { open = false }) {
            DropdownMenuItem({ Text("Settings") }, { open = false; openSettings() })
            DropdownMenuItem({ Text("Cut numbers") }, { open = false; showCutNumbers = true })
            DropdownMenuItem({ Text("About") }, { open = false; showAbout = true })
            HorizontalDivider()
            DropdownMenuItem({ Text("Exit") }, { open = false; exit() })
        }
    }
    if (showCutNumbers) CutNumbers { showCutNumbers = false }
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
                        "keyer, such as the Mortty.\n\nCopyright © 2026 Mike Case. MIT License.\n\n" +
                        "Uses usb-serial-for-android (MIT), and AndroidX, Compose and Kotlin (Apache 2.0)."
                )
            },
        )
    }
}

private fun statusText(state: KeyerState): String {
    if (state.isConnecting) return "Connecting…"
    if (!state.isConnected) return "Not connected"
    return state.firmwareVersion?.let { "WinKeyer ${it / 10}.${it % 10}" } ?: "WinKeyer"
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

/** What the keyer is doing, and whether its knob sets the speed. */
@Composable
private fun Lights(controller: KeyerController, state: KeyerState) {
    val paddle by controller.paddleLight.collectAsState()
    val settings = controller.settings
    FlowRow(
        Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp),
        itemVerticalAlignment = Alignment.CenterVertically,
    ) {
        Light("Sending", Color(0xFFFF9500), state.isBusy, state.isConnected)
        Light("Paddle", Color(0xFF2F80ED), paddle, state.isConnected)
        Light("Text waiting", Color(0xFFE0B000), state.queuedCount > 0, state.isConnected)
        Row(
            Modifier.toggleable(settings.knobEnabled, role = Role.Checkbox) {
                settings.updateKnobEnabled(it)
                controller.applyKnob()
            }.heightIn(min = 40.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Checkbox(settings.knobEnabled, null)
            Text("Use knob" + (state.knobWpm?.let { " ($it)" } ?: ""), Modifier.padding(start = 4.dp), fontSize = 13.sp)
        }
    }
}

@Composable
private fun Light(name: String, color: Color, lit: Boolean, enabled: Boolean) {
    val text = MaterialTheme.colorScheme.onSurface.copy(alpha = if (enabled) 1f else 0.38f)
    Row(
        Modifier.clearAndSetSemantics { contentDescription = "$name ${if (lit) "on" else "off"}" },
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            Modifier.size(12.dp).background(if (lit) color else Color.Transparent, CircleShape)
                .border(1.dp, if (lit) color else text.copy(alpha = 0.38f), CircleShape)
        )
        Text(name, Modifier.padding(start = 4.dp), color = text, fontSize = 13.sp)
    }
}

/** Two rows of five. Filled buttons transmit at once; outlined ones only fill the text box. */
@Composable
private fun MacroButtons(settings: AppSettings, values: MacroValues, connected: Boolean, height: Dp, onTap: (Int, Macro) -> Unit) {
    settings.macros.withIndex().chunked(5).forEach { row ->
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            row.forEach { (index, macro) ->
                val ready = !macro.isEmpty && macro.missing(values) == null
                val modifier = Modifier.weight(1f).height(height)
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
