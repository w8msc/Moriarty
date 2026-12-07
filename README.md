# Moriarty

Send Morse code from typed text through a WinKeyer-compatible keyer (K1EL WinKeyer, K3NG, Mortty).
There are two apps that do the same job:

- **Mac** (SwiftUI, macOS 14 or later), named MacKeyer in the code.
- **Android** (Jetpack Compose, Android 8.0 / API 26 or later), connects to the keyer over USB OTG.

> **Status:** neither app has been used with a real keyer yet. Tests run against software fakes that
> do not emulate keyer firmware. Try it into a dummy load first.

## Features

- Connect to a keyer at 1200 baud, 8N1 (two stop bits optional).
- Type text and press **Send**; the button becomes **Stop** with a progress bar while the keyer sends.
  Return adds more text while sending. Stop (or Esc on the Mac) ends keying at once and discards
  unsent text.
- Speed control (5-60 WPM) and Radio 1 / Radio 2 selection.
- Ten macros in two rows of five, edited in Settings:
  - `<MYCALL>` and `<GRID>` are filled in from Settings; a macro that needs an empty field is disabled.
  - A macro ending in `<TX>` sends the text box plus the macro at once. Otherwise it fills the text box.
  - Labels are up to 6 characters.
- The keyer (port on the Mac, USB device on Android) is chosen in Settings and remembered.
- On quit, disconnect, or leaving the Android app, the keyer's buffer is cleared, the key is released,
  and the keyer is returned to standalone mode.

### Mac shortcuts

| Key | Action |
| --- | --- |
| ⌘K | Connect / Disconnect |
| ⌘, | Settings |
| F1-F10 | Macros |
| ⌥↑ / ⌥↓ | Speed up / down |
| Esc | Stop |

## Building

### Mac

There is no Xcode project. Build and run from the repository root:

```sh
swiftc -parse-as-library -o MacKeyer \
  AppSettings.swift ContentView.swift MacKeyerApp.swift SerialPort.swift SettingsView.swift WinKeyer.swift
./MacKeyer
```

Run the tests (no hardware needed):

```sh
swift test
```

### Android

Needs JDK 17 or later and the Android SDK.

```sh
cd android
./gradlew testDebugUnitTest lintDebug assembleDebug
```

The APK is written to `android/app/build/outputs/apk/debug/`. Install it with
`adb install -r app/build/outputs/apk/debug/app-debug.apk`.

Since the keyer uses the phone's USB port, use wireless debugging to see logs while it's connected.

## Layout

| Path | Contents |
| --- | --- |
| `WinKeyer.swift` | WinKeyer protocol and send queue (Mac) |
| `SerialPort.swift` | Serial port access (Mac) |
| `AppSettings.swift` | Saved settings and macros (Mac) |
| `MacKeyerApp.swift`, `ContentView.swift`, `SettingsView.swift` | Mac interface |
| `Tests/MacKeyerCoreTests/` | Mac tests, using a pseudo-terminal fake keyer |
| `android/app/src/main/kotlin/com/w8msc/moriarty/` | Android app; `WinKeyer.kt` is a port of `WinKeyer.swift` |
| `android/app/src/test/` | Android tests, including Robolectric |

`WinKeyer.kt` and `WinKeyer.swift`, and `Macros.kt` and `AppSettings.swift`, share logic; change them together.

## Known issues

- Radio 1 / Radio 2 follow K3NG's port mapping, which is the reverse of the K1EL WinKeyer 2 datasheet.
  On a K1EL keyer they may key the opposite jacks.
- If the app crashes or is killed while sending, the keyer may finish sending its buffered text.
- Mortty v5 (RP2040) on Android: the connection order may reboot it into its bootloader. Don't connect
  a v5 with the current Android build.
- Mortty v4 (Arduino Nano) on Android: it may reset on connect and miss the start-up command.

## References

- [K1EL WinKeyer 2 datasheet](https://www.k1elsystems.com/files/WK2_Datasheet_v23.pdf)
- [K3NG CW keyer](https://github.com/k3ng/k3ng_cw_keyer)
- [Mortty](https://www.mortty.net/)
- [usb-serial-for-android](https://github.com/mik3y/usb-serial-for-android)
