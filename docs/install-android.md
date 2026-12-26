# Installing Moriarty on Android

It needs Android 8.0 or later, and a phone or tablet that can power USB devices (USB OTG). It isn't in the Play
Store. It has been used on a Pixel 9a with a Mortty v5.

## Download

1. On the phone, download `Moriarty-0.1-android.apk` from the [latest release](https://github.com/w8msc/Moriarty/releases/latest).
2. Open it, and allow your browser or Files app to install apps when Android asks.

If Android reports a conflict, the phone has a copy that you built yourself. See [Updating](#updating).

Then go to [Connect the keyer](#3-connect-the-keyer). To build the app yourself instead, follow steps 1 and 2.

## 1. Build the app

1. Install [Android Studio](https://developer.android.com/studio). It includes the Android SDK and the Java it needs.
2. Open the `android` folder of this repository in Android Studio, and let it finish loading.

Then either press **Run** with the phone connected (see step 2), or build from a terminal, which needs JDK 17 or later:

```sh
cd android
./gradlew assembleDebug
```

If Gradle can't find the SDK, set `ANDROID_HOME` to its folder. On a Mac that's usually `~/Library/Android/sdk`, and
on Linux `~/Android/Sdk`.

The app is written to `android/app/build/outputs/apk/debug/app-debug.apk`.

## 2. Put it on the phone

**With a USB cable:**

1. On the phone, open **Settings > About phone** and tap **Build number** seven times. This turns on Developer options.
2. In **Settings > System > Developer options**, turn on **USB debugging**.
3. Connect the phone to the computer and allow debugging when the phone asks.
4. From the `android` folder, run:

   ```sh
   adb install -r app/build/outputs/apk/debug/app-debug.apk
   ```

   `adb` is in the SDK's `platform-tools` folder.

**Without a cable:** copy `app-debug.apk` to the phone, open it in the Files app, and allow Files to install apps when
Android asks.

## 3. Connect the keyer

1. Plug the keyer into the phone. The phone powers it, so its lights should come on.
2. Open Moriarty. In **⋮ > Settings**, enter your call. Keep **Stop bits** at 1 for a Mortty; a K1EL WinKeyer uses 2.
3. Tap **Connect**, and allow USB access when Android asks.

Leaving the app stops sending and disconnects. It reconnects when you come back.

Contacts are logged in the phone's Documents folder, unless you choose another folder in Settings. You can find the
file with the Files app.

## Updating

Install the new download over the old one. If you build it yourself, build and install it again from the same computer.
Your settings and log are kept. If Android says the app wasn't installed because of a conflict, the two copies came from
different places: a download and your own build, or two computers. You'd have to uninstall the old one
first, which erases your settings but not your log. The new app can't add to a log made by the old one in Documents,
so give it a new file name.

## If something goes wrong

- **The keyer's lights don't come on:** try another cable, or turn the plug over. If that doesn't help, use a USB-C to
  USB-A adapter at the phone's end with an ordinary USB-A cable.
- **The lights come on, but it says "No keyer found":** the cable may only carry power. Try another.
- **It says another app may be using it:** close other apps that use the keyer, then unplug it and plug it back in.
- **Seeing logs while the keyer is plugged in:** the keyer uses the phone's only USB port, so use
  **Developer options > Wireless debugging**.

> A Mortty v4 (Arduino Nano) hasn't been tried. It may restart when the phone connects and miss the start-up command.
