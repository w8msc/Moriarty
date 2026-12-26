# Installing Moriarty on Linux

It hasn't been used on Linux with a real keyer yet.

## Download

Get the AppImage for your computer from the [latest release](https://github.com/w8msc/Moriarty/releases/latest). It includes Qt.

| File | For |
| --- | --- |
| `Moriarty-0.1-linux-x86_64.AppImage` | Intel and AMD computers: Ubuntu 22.04, Debian 12, or anything newer |
| `Moriarty-0.1-linux-aarch64.AppImage` | 64-bit ARM, such as a Raspberry Pi: Ubuntu 24.04, Debian 13, or anything newer |

Make it executable, then run it:

```sh
chmod +x Moriarty-0.1-linux-*.AppImage
./Moriarty-0.1-linux-x86_64.AppImage    # or the aarch64 one
```

If it complains about FUSE, add `--appimage-extract-and-run` to the second command.

Then go to [Allow access to the keyer](#3-allow-access-to-the-keyer). To build the app yourself instead, follow steps 1
and 2. That needs **Qt 6.8 or later**.

## 1. Get the tools

On Debian 13, or another Debian-based system with Qt 6.8 or later:

```sh
sudo apt install cmake g++ qt6-base-dev qt6-serialport-dev
```

Check which Qt your system offers first with `apt policy qt6-base-dev`. Some are too old: Ubuntu 24.04 has 6.4.
On other systems, install CMake, a C++20 compiler, and the Qt 6 base and serial port development packages.

## 2. Build and install

From the folder that holds this repository:

```sh
cd desktop
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build
```

That puts `moriarty` in `/usr/local/bin` and adds it to the applications menu. To try it without installing, run
`./build/moriarty`.

To check the build first, run `ctest --test-dir build`. No keyer is needed.

## 3. Allow access to the keyer

Linux only lets certain users open serial ports. Add yourself to the group, then **log out and back in**:

```sh
sudo usermod -aG dialout $USER    # on Arch, use uucp in place of dialout
```

## 4. Connect the keyer

1. Plug the keyer in. Use a cable that carries data; some only charge.
2. In Moriarty, open **Settings** (Ctrl+,) and choose the keyer's port, usually `ttyACM0` or `ttyUSB0`. Enter your
   call there too.
3. Keep **Stop bits** at 1 for a Mortty. A K1EL WinKeyer uses 2.
4. Click **Connect** (Ctrl+K).

Contacts are logged in your Documents folder, unless you choose another folder in Settings.

## Updating

Quit Moriarty and replace the AppImage with the new one. If you build it yourself, get the new source and run the build
and install commands again. Your settings and log are kept.

## Removing it

Delete the AppImage. If you built it yourself, run this from `desktop`, with the `build` folder from the installation still there:

```sh
xargs sudo rm < build/install_manifest.txt
```

Your log stays where it was.

## If something goes wrong

- **Permission denied:** check that `groups` lists `dialout` (or `uucp`). If not, log out and back in.
- **The keyer isn't listed:** try another cable. `sudo dmesg | tail` shows whether Linux noticed the keyer.
- **It won't connect:** close any other program that uses the keyer. Only one can have the port at a time.
