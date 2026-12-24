package com.w8msc.moriarty

import android.content.Intent
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

private val PLAIN_TYPING = KeyboardOptions(
    capitalization = KeyboardCapitalization.Characters, autoCorrectEnabled = false,
)

private val TAGS = listOf(
    Macro.MYCALL to "My call", Macro.STATION to "Station", Macro.NUMBER to "QSO number", Macro.NAME to "",
    Macro.GRID to "", Macro.LOG to "", Macro.TX to "",
)

/** What a macro would send, with stand-ins for the station and name on the main screen. */
private fun previewValues(settings: AppSettings) =
    MacroValues(settings.myCall, settings.grid, settings.qsoNumber, "[station]", "[name]")

@Composable
fun SettingsScreen(controller: KeyerController, state: KeyerState, close: () -> Unit) {
    val settings = controller.settings
    var editing by rememberSaveable { mutableStateOf<Int?>(null) }

    Column(
        Modifier.safeDrawingPadding().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            IconButton(close, Modifier.semantics { contentDescription = "Back" }) { Text("←", fontSize = 24.sp) }
            Text("Settings", style = MaterialTheme.typography.titleLarge)
        }

        Heading("My station")
        CheckedField("My call", settings.myCall, "Not saved: use letters, digits and /", settings::updateCall)
        CheckedField("Grid square (optional)", settings.grid,
            "Not saved: use 4 or 6 characters, like EN82 or EN82AB", settings::updateGrid)

        Heading("Keyer")
        KeyerSettings(controller, idle = !state.isConnected && !state.isConnecting)

        Heading("Keyer's speed knob")
        val range = settings.knobRange
        Stepper("Minimum", "${range.first} WPM", range.first > 5, range.first < range.last - 1) {
            settings.updateKnobRange(range.first + it..range.last)
            controller.applyKnob()
        }
        Stepper("Maximum", "${range.last} WPM", range.last > range.first + 1, range.last < 60) {
            settings.updateKnobRange(range.first..range.last + it)
            controller.applyKnob()
        }
        Stepper("Interval", "${settings.knobInterval} WPM", settings.knobInterval > 1, settings.knobInterval < 5) {
            settings.updateKnobInterval(settings.knobInterval + it)
            controller.applyKnob()
        }

        Heading("Log")
        LogSettings(settings)

        Heading("Appearance")
        Choices(Appearance.entries.map { it to it.label }, settings.appearance, enabled = true,
            settings::updateAppearance)

        Heading("Macros")
        settings.macros.forEachIndexed { index, macro ->
            Row(
                Modifier.fillMaxWidth().clickable(role = Role.Button) { editing = index }.padding(vertical = 8.dp),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                Text("${index + 1}", Modifier.width(24.dp))
                Text(if (macro.isEmpty) "" else macro.label, Modifier.width(64.dp))
                Column(Modifier.weight(1f)) {
                    Text(if (macro.isEmpty) "(empty)" else macro.message)
                    macro.missing(previewValues(settings))?.let {
                        Text(it, color = MaterialTheme.colorScheme.error)
                    }
                }
                Text("›")
            }
        }
    }
    editing?.let { index -> MacroEditor(settings, index) { editing = null } }
}

/** A value with − and + beside it. [change] is given -1 or 1. */
@Composable
private fun Stepper(label: String, value: String, canLower: Boolean, canRaise: Boolean, change: (Int) -> Unit) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(label, Modifier.weight(1f))
        TextButton({ change(-1) }, Modifier.semantics { contentDescription = "Lower $label" }, enabled = canLower) {
            Text("−", fontSize = 22.sp)
        }
        Text(value, Modifier.widthIn(min = 64.dp), textAlign = TextAlign.Center)
        TextButton({ change(1) }, Modifier.semantics { contentDescription = "Raise $label" }, enabled = canRaise) {
            Text("+", fontSize = 22.sp)
        }
    }
}

@Composable
private fun Heading(text: String) {
    Text(text, Modifier.padding(top = 12.dp), color = MaterialTheme.colorScheme.primary,
        style = MaterialTheme.typography.titleMedium)
}

@Composable
private fun CheckedField(
    label: String, saved: String, problem: String, save: (String) -> Boolean, typing: KeyboardOptions = PLAIN_TYPING,
) {
    var text by rememberSaveable { mutableStateOf(saved) }
    var valid by rememberSaveable { mutableStateOf(true) }
    OutlinedTextField(
        text, { text = it; valid = save(it) }, Modifier.fillMaxWidth(), singleLine = true, isError = !valid,
        label = { Text(label) }, supportingText = if (valid) null else ({ Text(problem) }),
        keyboardOptions = typing,
    )
}

@Composable
private fun KeyerSettings(controller: KeyerController, idle: Boolean) {
    val devices by controller.devices.collectAsState()
    val selected = controller.selected(devices)
    val settings = controller.settings
    var menuOpen by remember { mutableStateOf(false) }

    if (!idle) Text("Disconnect to change these.")
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text("Device", Modifier.weight(1f))
        Box {
            OutlinedButton({ menuOpen = true }, enabled = idle && devices.isNotEmpty()) {
                Text(
                    selected?.run { productName ?: deviceName }
                        ?: settings.keyer?.let { "${it.name} (not found)" } ?: "No keyer found",
                    maxLines = 1,
                )
            }
            DropdownMenu(menuOpen, { menuOpen = false }) {
                devices.forEach { device ->
                    DropdownMenuItem(
                        { Text(device.productName ?: device.deviceName) },
                        { controller.select(device); menuOpen = false },
                    )
                }
            }
        }
    }
    Text("Stop bits")
    Choices(listOf(false to "1 (Mortty)", true to "2 (K1EL WinKeyer)"), settings.twoStopBits, idle,
        settings::updateStopBits)
}

@Composable
private fun LogSettings(settings: AppSettings) {
    val resolver = LocalContext.current.contentResolver
    val chooser = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { folder ->
        if (folder != null) {
            // Without this, the folder could only be used until the app is closed.
            resolver.takePersistableUriPermission(
                folder, Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
            )
            settings.updateLogFolder(folder.toString())
        }
    }
    CheckedField("File name (ADIF)", settings.logName, "Not saved: enter a file name without / \\ : * ? \" < > |",
        settings::updateLogName, KeyboardOptions(autoCorrectEnabled = false))
    Text("Contacts are saved in ${folderLabel(settings.logFolder)}, in ${settings.logName}")
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        OutlinedButton({ chooser.launch(null) }) { Text("Choose folder") }
        if (settings.logFolder != null)
            TextButton({ settings.updateLogFolder(null) }) { Text("Use ${folderLabel(null)}") }
    }
}

/** A group of radio buttons. */
@Composable
private fun <T> Choices(options: List<Pair<T, String>>, chosen: T, enabled: Boolean, choose: (T) -> Unit) {
    for ((value, label) in options) {
        Row(
            Modifier.fillMaxWidth().selectable(
                chosen == value, enabled = enabled, role = Role.RadioButton,
            ) { choose(value) }.padding(vertical = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            RadioButton(chosen == value, null, enabled = enabled)
            Text(label, Modifier.padding(start = 8.dp))
        }
    }
}

@Composable
private fun MacroEditor(settings: AppSettings, index: Int, close: () -> Unit) {
    val old = settings.macros[index]
    var label by rememberSaveable { mutableStateOf(old.label) }
    var message by rememberSaveable(stateSaver = TextFieldValue.Saver) {
        mutableStateOf(TextFieldValue(old.message, TextRange(old.message.length)))
    }
    val macro = Macro(label.trim(), message.text)
    val problem = macro.problem() ?: "Enter a label.".takeIf { !macro.isEmpty && macro.label.isEmpty() }

    fun insert(tag: String) {
        val text = message.text
        // {TX} only works at the end, so that's where it goes.
        val (start, end) = if (tag == Macro.TX) text.length to text.length
            else message.selection.min to message.selection.max
        message = TextFieldValue(text.replaceRange(start, end, tag), TextRange(start + tag.length))
    }

    AlertDialog(
        onDismissRequest = {},  // a stray tap outside shouldn't lose the edit
        title = { Text("Macro ${index + 1}") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), Arrangement.spacedBy(8.dp)) {
                OutlinedTextField(
                    label, { label = it.take(Macro.MAX_LABEL) }, singleLine = true,
                    label = { Text("Label") }, keyboardOptions = PLAIN_TYPING,
                )
                OutlinedTextField(
                    message, { message = it }, label = { Text("Message") }, isError = problem != null,
                    supportingText = problem?.let { { Text(it) } }, keyboardOptions = PLAIN_TYPING,
                )
                Text(
                    "Tap to add. ${Macro.STATION} and ${Macro.NAME} send what's in the Station and Name boxes. " +
                        "${Macro.LOG} logs the contact. ${Macro.TX} sends at once.",
                    fontSize = 13.sp,
                )
                FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    for ((tag, title) in TAGS) {
                        OutlinedButton(
                            { insert(tag) }, Modifier.semantics { contentDescription = "Insert $tag $title".trim() },
                            contentPadding = PaddingValues(8.dp),
                        ) {
                            Text("$tag  $title".trim(), fontSize = 12.sp)
                        }
                    }
                }
                Text(
                    when {
                        macro.isEmpty -> "Empty: the button does nothing."
                        else -> macro.missing(previewValues(settings))
                            ?: ((if (macro.sends) "Sends now: " else "Fills the box: ") +
                                macro.expand(previewValues(settings)).uppercase() +
                                (if (macro.logs) "\nThen logs the contact." else ""))
                    }
                )
            }
        },
        confirmButton = {
            TextButton({ settings.updateMacro(index, macro); close() }, enabled = problem == null) { Text("Save") }
        },
        dismissButton = { TextButton(close) { Text("Cancel") } },
    )
}
