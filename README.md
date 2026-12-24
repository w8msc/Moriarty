# Moriarty

Send Morse code from typed text through a WinKeyer-compatible keyer (K1EL WinKeyer, K3NG, Mortty).
The apps that do the same job:

- **Desktop** (Qt 6.8 or later, C++), for Linux and the Mac, in `desktop/`.
- **Android** (Jetpack Compose, Android 8.0 / API 26 or later), connects to the keyer over USB OTG.
- **Mac** (SwiftUI, macOS 14 or later), in the top folder. The desktop app is meant to replace it.

> **Status:** the desktop app's keyer code has been tried on a Mortty v5 from a Mac, with no radio
> connected: connecting, sending, Stop, Disconnect and Radio 1/2. The Mac (SwiftUI) and Android apps
> have not been used with a real keyer. The automated tests use software fakes that do not emulate
> keyer firmware. Try it into a dummy load first.

## Features

- Connect to a keyer at 1200 baud, 8N1 (two stop bits optional).
- Type text and press **Send**; the button becomes **Stop** with a progress bar while the keyer sends.
  Return adds more text while sending. Stop (or Esc on the Mac) ends keying at once and discards
  unsent text.
- Speed control (5-60 WPM), which also follows the keyer's speed knob (5-40 WPM in steps of 2; the
  desktop app can change the range and steps in Settings, or ignore the knob), and Radio 1 / Radio 2 selection.
- Ten macros in two rows of five, edited in Settings (in the desktop app, also by right-clicking a macro button):
  - `<MYCALL>` and `<GRID>` are filled in from Settings; a macro that needs an empty field is disabled.
  - A macro ending in `<TX>` sends the text box plus the macro at once. Otherwise it fills the text box.
  - Labels are up to 6 characters.
- Station and Name boxes (desktop app) for the other operator. `<STA>` and `<NAM>` in a macro send them.
- Log (desktop app): **Log** (Ctrl+L, ⌘L on the Mac) adds the contact to an ADIF file, with the time in UTC, band, reports,
  and the QSO number if one was sent, then moves on to the next number. The file name and folder are in Settings; the
  usual one is `moriarty.adi` in Documents. **Clear** empties the boxes without logging.
- **Help > Cut Numbers…** (desktop app) lists the letters used in place of digits, such as T for 0 and N for 9.
- The desktop app shows each message sent on its own line. **Clear Text** empties the box.
- Status lights (desktop app): sending, paddle in use, and text waiting to be keyed. The speed the knob is set to is
  shown beside **Use knob**.
- Contest QSO numbers (desktop app): the main window shows the next number, starting at 001.
  `#` in a macro sends it, and `<NEXT>` in a macro that ends in `<TX>` adds 1 after sending. For example, `5NN #<TX>` for the
  exchange and `TU <NEXT><TX>` to finish the QSO. Type a number or use the arrows to correct it.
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

### Desktop shortcuts

| Key | Action |
| --- | --- |
| Ctrl+K (⌘K on the Mac) | Connect / Disconnect |
| Ctrl+, (⌘, on the Mac) | Settings |
| Ctrl+Q (⌘Q on the Mac) | Exit |
| F1-F10 | Macros |
| Alt+↑ / Alt+↓ | Speed up / down |
| Esc | Stop |

## Building

### Desktop (Linux and Mac)

Needs CMake, a C++20 compiler and Qt 6.8 or later with the Serial Port module.

- Debian 13 (tested; it has Qt 6.8) and other Debian-based systems with Qt 6.8 or later:
  `sudo apt install cmake g++ qt6-base-dev qt6-serialport-dev`. Check your release's Qt version first;
  older ones, such as Ubuntu 24.04, have Qt 6.4.
- Mac: `brew install cmake qt`

```sh
cd desktop
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release   # on a Mac, add -DCMAKE_PREFIX_PATH=$(brew --prefix qt)
cmake --build build
cd build && ctest                                # tests, no hardware needed
```

Run it with `./build/moriarty` on Linux, or `open build/Moriarty.app` on a Mac. On Linux,
`sudo cmake --install build` also adds it to the applications menu.

On Linux you need permission to use the keyer's port: add yourself to the `dialout` group
(`uucp` on Arch) with `sudo usermod -aG dialout $USER`, then log out and back in. Keyers show up as
`/dev/ttyACM0` or `/dev/ttyUSB0`.

### Mac (SwiftUI)

There is no Xcode project. Build and run from the repository root:

```sh
swiftc -parse-as-library -o Moriarty \
  AppSettings.swift ContentView.swift MoriartyApp.swift SerialPort.swift SettingsView.swift WinKeyer.swift
./Moriarty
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
| `MoriartyApp.swift`, `ContentView.swift`, `SettingsView.swift` | Mac interface |
| `Tests/MoriartyCoreTests/` | Mac tests, using a pseudo-terminal fake keyer |
| `android/app/src/main/kotlin/com/w8msc/moriarty/` | Android app; `WinKeyer.kt` is a port of `WinKeyer.swift` |
| `android/app/src/test/` | Android tests, including Robolectric |
| `desktop/src/` | Desktop app; `WinKeyer.cpp` and `Macros.cpp` are ports of the Android `WinKeyer.kt` and `Macros.kt` |
| `desktop/tests/` | Desktop tests, including a pseudo-terminal fake keyer |

The keyer and macro logic exists in each app and must be changed in all of them together: `WinKeyer.cpp`,
`WinKeyer.kt` and `WinKeyer.swift`; `Macros.cpp`, `Macros.kt` and `AppSettings.swift`.

## Known issues

- Radio 1 / Radio 2 follow K3NG's port mapping, which is the reverse of the K1EL WinKeyer 2 datasheet.
  Radio 1 was confirmed on a Mortty v5. On a K1EL keyer they may key the opposite jacks.
- K1EL documents only 32 steps for the speed knob, so on a K1EL keyer it may not reach the top of a wider range,
  such as the usual 5-40 WPM.
- If the app crashes or is killed while sending, the keyer may finish sending its buffered text.
- The desktop app switches the port away from 1200 baud before closing it, so that a Mortty v5 isn't
  rebooted into its bootloader when DTR drops. Whether the Mortty needs this is unconfirmed, and the
  Mac (SwiftUI) app doesn't do it.
- Mortty v5 (RP2040) on Android: the connection order may reboot it into its bootloader. Don't connect
  a v5 with the current Android build.
- Mortty v4 (Arduino Nano) on Android: it may reset on connect and miss the start-up command.

## References

- [K1EL WinKeyer 2 datasheet](https://www.k1elsystems.com/files/WK2_Datasheet_v23.pdf)
- [K3NG CW keyer](https://github.com/k3ng/k3ng_cw_keyer)
- [Mortty](https://www.mortty.net/)
- [usb-serial-for-android](https://github.com/mik3y/usb-serial-for-android)
