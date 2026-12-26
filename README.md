<img src="desktop/icons/moriarty.png" width="128" alt="Moriarty's icon, a cartoon of a Mortty keyer">

# Moriarty

Moriarty sends Morse code (CW) from your computer or phone. Plug in a WinKeyer-compatible keyer, such as a
[Mortty](https://www.mortty.net/), type a message or tap a macro, and the keyer sends it through your radio with
clean timing. It also fills in the other station's call and name, counts contest numbers, and logs your contacts.

Moriarty is for licensed amateur radio operators. Transmit only as your license and your country's rules allow. You are
responsible for every transmission.

## Screenshots

**Desktop** (shown on a Mac)

<img src="docs/images/desktop.png" width="640" alt="The desktop app: status lights, speed and radio at the top, then the sent text, contact boxes, macro buttons, and Stop with its progress bar">

**Android phone and tablet**

<img src="docs/images/phone.png" width="250" alt="The Android app on a phone, with the same controls in one column"> <img src="docs/images/tablet.png" width="560" alt="The Android app on a tablet held sideways, with the contact on the left and the macros and Stop on the right">

The contact is made up, and the keyer is simulated.

## What it does

**Sending**

- Type text and press **Send**. The button becomes **Stop**, with a progress bar, while the keyer sends.
- **Stop** ends keying at once and throws away what hasn't been sent.
- Set the speed from 5 to 60 WPM in the app, or turn the keyer's own knob. Switch between Radio 1 and Radio 2.
- **Use knob** follows or ignores the knob. Its range and step size are in Settings (usually 5 to 40 WPM in steps of 2).
- Lights show sending, paddle use, and text waiting to be sent.
- Disconnecting, quitting, or leaving the Android app clears the keyer and releases the key.

**Macros**

Ten buttons that you can edit. The tags are the ones N1MM Logger+ uses, except that `{TX}` works differently. A macro
ending in `{TX}` sends at once, along with anything in the text box. Any other macro is only added to the text box. (In
N1MM every key sends, and `{TX}` turns on the transmitter.)

| Tag | Does |
| --- | --- |
| `*` or `{MYCALL}` | Sends your call, from Settings |
| `!` or `{CALL}` | Sends the call in the **Station** box |
| `#` | Sends the next QSO number, such as 001 |
| `{NAME}` | Sends the name in the **Name** box |
| `{GRID}` | Sends your grid square, from Settings |
| `{LOG}` | Logs the contact after sending, like the **Log** button |

For example, `! 5NN #{TX}` sends a contest exchange, and `TU *{LOG}{TX}` finishes and logs the contact. A macro is
greyed out until the boxes it uses are filled in. The number goes up by 1 when you log a contact it was sent to.

**Logging**

**Log** saves the contact to an ADIF file that other logging programs can import, with the time in UTC, band, signal
reports, exchange and any number sent. Choose the band yourself; Moriarty can't read it from the radio. The log is
`moriarty.adi` in your Documents folder unless you change the name or folder in Settings. **Clear** empties the boxes
without logging.

**Cut numbers** in the menu lists the letters used in place of digits, such as T for 0 and N for 9.

**Only in the desktop app**

- Each message on its own line in the sent text
- Right-click a macro button to edit it

## What you need

- A keyer that speaks the WinKeyer 2 protocol: Mortty, K3NG or K1EL WinKeyer.
- A USB cable that carries data, not just power. A phone also has to be able to power the keyer (USB OTG).
- A radio, connected to the keyer. **Try it into a dummy load first.**

## Install

Download the app from the [latest release](https://github.com/w8msc/Moriarty/releases/latest). Each guide covers installing it, and building it yourself.

| System | Guide |
| --- | --- |
| Mac | [Installing on a Mac](docs/install-mac.md) |
| Linux | [Installing on Linux](docs/install-linux.md) |
| Android 8.0 or later | [Installing on Android](docs/install-android.md) |

## Shortcuts (desktop app)

| Key | Action |
| --- | --- |
| Ctrl+K (⌘K on the Mac) | Connect / Disconnect |
| Ctrl+, (⌘, on the Mac) | Settings |
| Ctrl+Q (⌘Q on the Mac) | Exit |
| F1-F10 | Macros |
| Ctrl+L (⌘L on the Mac) | Log the contact |
| Alt+↑ / Alt+↓ | Speed up / down |
| Esc | Stop |

## Status

The desktop app on a Mac and the Android app on a Pixel 9a have both been used with a Mortty v5. The
Linux downloads pass the tests and open on Debian, but haven't been used with a real keyer. On Android, the newest parts (logging,
Station and Name, QSO numbers, lights and knob settings) have only been tested with a simulated keyer. K1EL and K3NG
keyers haven't been tried.

## Building and testing

The installation guides cover building. These run the tests; none of them needs a keyer.

| App | Commands |
| --- | --- |
| Desktop (Qt 6.8 or later, C++) | `cd desktop`, build, then `ctest --test-dir build` |
| Android (Jetpack Compose) | `cd android`, then `./gradlew testDebugUnitTest lintDebug` |

The tests use simulated keyers, which don't behave exactly like real firmware.

## Layout

| Path | Contents |
| --- | --- |
| `android/app/src/main/kotlin/com/w8msc/moriarty/` | Android app |
| `android/app/src/test/` | Android tests, including Robolectric |
| `docs/` | Installation guides |
| `desktop/src/` | Desktop app; `WinKeyer.cpp` and `Macros.cpp` are ports of the Android ones |
| `desktop/tests/` | Desktop tests, including a pseudo-terminal fake keyer |

The keyer, macro and logging code exists in both apps and must be changed in both together: `WinKeyer.cpp` and
`WinKeyer.kt`, `Macros.cpp` and `Macros.kt`, and `Adif.cpp` and `Adif.kt`.

## Known issues

- Radio 1 / Radio 2 follow K3NG's port mapping, which is the reverse of the K1EL WinKeyer 2 datasheet.
  Radio 1 was confirmed on a Mortty v5. On a K1EL keyer they may key the opposite jacks.
- K1EL documents only 32 steps for the speed knob, so on a K1EL keyer it may not reach the top of a wider range,
  such as the usual 5-40 WPM.
- If the app crashes or is killed while sending, the keyer may finish sending its buffered text.
- A Mortty v5 (RP2040) may restart into its bootloader if the port is at 1200 baud while DTR is off, as the standard
  Arduino code for that chip does. Both apps avoid this when connecting and closing.
- Contacts can't be viewed, edited or checked for duplicates in the app. Open the log in a logging program for that.
- Mortty v4 (Arduino Nano) on Android: it may reset on connect and miss the start-up command.

## References

- [K1EL WinKeyer 2 datasheet](https://www.k1elsystems.com/files/WK2_Datasheet_v23.pdf)
- [K3NG CW keyer](https://github.com/k3ng/k3ng_cw_keyer)
- [Mortty](https://www.mortty.net/)
- [usb-serial-for-android](https://github.com/mik3y/usb-serial-for-android)

## Contact

Mike Case, W8MSC: w8msc.radio@gmail.com

## License

Moriarty is released under the MIT License, Copyright (c) 2026 Mike Case; see [LICENSE](LICENSE). The libraries it uses
have their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Moriarty is an independent project. It isn't affiliated with or endorsed by the makers of Mortty, K1EL WinKeyer, K3NG
or N1MM Logger+. Those names belong to their owners.
