package com.w8msc.moriarty

import android.content.SharedPreferences
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/** The USB identity of a keyer. Android's device path changes on every replug, so it isn't used. */
data class SavedKeyer(val vendor: Int, val product: Int, val serial: String?, val name: String)

/** Light or dark colors, or whichever the system uses. */
enum class Appearance(val label: String) { SYSTEM("System"), LIGHT("Light"), DARK("Dark") }

/** Everything the user sets, saved as it changes. Use it from the main thread. */
class AppSettings(private val prefs: SharedPreferences) {
    var myCall by mutableStateOf(prefs.getString("myCall", "")!!)
        private set
    var grid by mutableStateOf(prefs.getString("grid", "")!!)
        private set
    var twoStopBits by mutableStateOf(prefs.getBoolean("twoStopBits", false))
        private set
    var keyer by mutableStateOf(
        if (!prefs.contains("keyerVendor")) null
        else SavedKeyer(
            prefs.getInt("keyerVendor", 0), prefs.getInt("keyerProduct", 0),
            prefs.getString("keyerSerial", null), prefs.getString("keyerName", "")!!,
        )
    )
        private set
    var appearance by mutableStateOf(
        Appearance.entries.find { it.name == prefs.getString("appearance", null) } ?: Appearance.SYSTEM
    )
        private set
    /** The next QSO number to send. */
    var qsoNumber by mutableStateOf(prefs.getInt("qsoNumber", 1).coerceIn(1, MAX_QSO))
        private set
    /** The band contacts are logged on. Empty until one is chosen. */
    var band by mutableStateOf(prefs.getString("band", "")!!.takeIf { it in ADIF_BANDS } ?: "")
        private set
    var logName by mutableStateOf(prefs.getString("logName", "moriarty.adi")!!)
        private set
    /** The folder chosen for the log, as Android's address for it, or null for the usual one. */
    var logFolder by mutableStateOf(prefs.getString("logFolder", null))
        private set
    private val savedMacros = mutableStateListOf<Macro>().apply {
        STARTER_MACROS.forEachIndexed { i, starter ->
            add(Macro(
                prefs.getString("macroLabel$i", starter.label)!!,
                prefs.getString("macroMessage$i", starter.message)!!,
            ))
        }
    }
    val macros: List<Macro> get() = savedMacros

    /** Saves a valid or blank call and returns true, or leaves the old one alone. */
    fun updateCall(text: String): Boolean {
        val call = text.trim().uppercase()
        if (call.isNotEmpty() && !isValidCall(call)) return false
        myCall = call
        prefs.edit().putString("myCall", call).apply()
        return true
    }

    fun updateGrid(text: String): Boolean {
        val value = text.trim().uppercase()
        if (value.isNotEmpty() && !isValidGrid(value)) return false
        grid = value
        prefs.edit().putString("grid", value).apply()
        return true
    }

    fun updateStopBits(two: Boolean) {
        twoStopBits = two
        prefs.edit().putBoolean("twoStopBits", two).apply()
    }

    fun updateAppearance(value: Appearance) {
        appearance = value
        prefs.edit().putString("appearance", value.name).apply()
    }

    fun updateQsoNumber(number: Int) {
        qsoNumber = number.coerceIn(1, MAX_QSO)
        prefs.edit().putInt("qsoNumber", qsoNumber).apply()
    }

    fun updateBand(value: String) {
        band = value
        prefs.edit().putString("band", value).apply()
    }

    /** Saves a file name, adding .adi if needed, or leaves the old one alone if it can't be used. */
    fun updateLogName(text: String): Boolean {
        logName = logFileName(text) ?: return false
        prefs.edit().putString("logName", logName).apply()
        return true
    }

    fun updateLogFolder(value: String?) {
        logFolder = value
        prefs.edit().putString("logFolder", value).apply()
    }

    fun updateKeyer(value: SavedKeyer) {
        keyer = value
        prefs.edit().putInt("keyerVendor", value.vendor).putInt("keyerProduct", value.product)
            .putString("keyerSerial", value.serial).putString("keyerName", value.name).apply()
    }

    fun updateMacro(index: Int, macro: Macro) {
        savedMacros[index] = macro
        prefs.edit().putString("macroLabel$index", macro.label)
            .putString("macroMessage$index", macro.message).apply()
    }

    companion object {
        const val MAX_QSO = 99999
    }
}
