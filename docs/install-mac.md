# Installing Moriarty on a Mac

There's no ready-made download yet, so you build the app from source. It takes a few minutes, mostly
downloading Qt. These steps are for the desktop app in `desktop/`.

## 1. Get the tools

1. Install Apple's command line tools, if you don't have them: `xcode-select --install`
2. Install [Homebrew](https://brew.sh), if you don't have it.
3. Install CMake and Qt:

   ```sh
   brew install cmake qt
   ```

## 2. Build and install

From the folder that holds this repository:

```sh
cd desktop
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
ditto build/Moriarty.app /Applications/Moriarty.app
open /Applications/Moriarty.app
```

This copy uses Homebrew's Qt, so keep Qt installed. It isn't meant to be copied to another Mac.

To check the build first, run `ctest --test-dir build`. No keyer is needed.

## 3. Connect the keyer

1. Plug the keyer into the Mac. Use a cable that carries data; some only charge.
2. In Moriarty, open **Settings** (⌘,) and choose the keyer's port, such as `cu.usbmodem1101`. Enter your call there too.
3. Keep **Stop bits** at 1 for a Mortty. A K1EL WinKeyer uses 2.
4. Click **Connect** (⌘K).

The first time you log a contact, macOS may ask to let Moriarty use your Documents folder. That's where the log is
kept, unless you choose another folder in Settings.

## Updating

Quit Moriarty, get the new source, then run the build and `ditto` commands again. Your settings and log are kept.

## Removing it

Move Moriarty from Applications to the Trash. Your log stays where it was.

## If something goes wrong

- **The keyer isn't listed:** try another cable, and push the plug in firmly. `ls /dev/cu.usb*` in Terminal shows
  whether the Mac sees it.
- **It won't connect:** quit any other program that uses the keyer. Only one can have the port at a time.
- **CMake can't find Qt:** check that `brew --prefix qt` prints a folder, delete `build`, and start step 2 again.

## The older SwiftUI app

The app in the top folder is an earlier Mac-only version with fewer features; the desktop app is meant to replace
it. It needs macOS 14 or later. There's no Xcode project. From the top folder:

```sh
swiftc -parse-as-library -o Moriarty \
  AppSettings.swift ContentView.swift MoriartyApp.swift SerialPort.swift SettingsView.swift WinKeyer.swift
./Moriarty
```
