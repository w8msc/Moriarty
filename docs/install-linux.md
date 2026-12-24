# Installing Moriarty on Linux

There's no ready-made package yet, so you build the app from source. It needs **Qt 6.8 or later**.

An earlier version was built and tested on Debian 13. It hasn't been used on Linux with a real keyer yet.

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

Quit Moriarty, get the new source, then run the build and install commands again. Your settings and log are kept.

## Removing it

From `desktop`, with the `build` folder from the installation still there:

```sh
xargs sudo rm < build/install_manifest.txt
```

Your log stays where it was.

## If something goes wrong

- **Permission denied:** check that `groups` lists `dialout` (or `uucp`). If not, log out and back in.
- **The keyer isn't listed:** try another cable. `sudo dmesg | tail` shows whether Linux noticed the keyer.
- **It won't connect:** close any other program that uses the keyer. Only one can have the port at a time.
