# Third-party notices

Moriarty is licensed under the MIT License (see [LICENSE](LICENSE)). It uses the following software, which keeps its
own license.

## Desktop app: Qt (LGPL-3.0)

The desktop app uses the Qt toolkit (Qt Core, Gui, Widgets and Serial Port), Copyright (C) The Qt Company Ltd. and
other contributors, under the GNU Lesser General Public License version 3:
https://www.gnu.org/licenses/lgpl-3.0.html

Qt is linked dynamically, so it can be replaced with a compatible build of your own. Its source code is at
https://download.qt.io/ and https://code.qt.io/. **Help > About** shows the version in use.

The Mac and Linux downloads include Qt 6.10.3, unmodified, from https://download.qt.io/. The license texts are in
`desktop/packaging/licenses/`, and in the downloads.

The Linux downloads also include unmodified libraries that Qt needs, from Ubuntu (22.04 for x86_64, 24.04 for aarch64)
and from Qt's own build, among them GLib (LGPL-2.1), ICU (Unicode License), and the XCB, xkbcommon and Wayland libraries
(MIT). Ubuntu's sources and license details are at https://packages.ubuntu.com/. The AppImages start with the
AppImage runtime (MIT):
https://github.com/AppImage/type2-runtime

## Android app: usb-serial-for-android (MIT)

Source: https://github.com/mik3y/usb-serial-for-android

    MIT License

    Copyright (c) 2011-2013 Google Inc.
    Copyright (c) 2013 Mike Wakerly

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.

## Android app: AndroidX, Jetpack Compose and Kotlin (Apache-2.0)

The Android app includes AndroidX and Jetpack Compose libraries, Copyright The Android Open Source Project, and the
Kotlin and kotlinx libraries, Copyright JetBrains s.r.o. and contributors, under the Apache License, Version 2.0:
https://www.apache.org/licenses/LICENSE-2.0

## Building: Gradle wrapper (Apache-2.0)

`android/gradlew`, `android/gradlew.bat` and `android/gradle/wrapper/gradle-wrapper.jar` come from Gradle, Copyright
the original authors, under the Apache License, Version 2.0. They build the Android app and aren't part of it.
