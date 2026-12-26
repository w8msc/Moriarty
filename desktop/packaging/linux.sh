#!/bin/bash
# Makes an AppImage for this machine's processor type. Runs inside the image that Dockerfile describes:
#   docker run --rm --platform linux/amd64 -v REPO:/src:ro -v QT:/qt:ro -v TOOLS:/tools:ro -v OUT:/out \
#       IMAGE /src/desktop/packaging/linux.sh
# /qt is Qt's own build (aqt install-qt linux desktop 6.10.3 linux_gcc_64 -m qtserialport).
# /tools holds linuxdeploy, linuxdeploy-plugin-qt (AppImages) and the AppImage type2-runtime.
set -euo pipefail
arch=$(uname -m)
version=$(sed -n 's/^project(Moriarty VERSION \([0-9.]*\).*/\1/p' /src/desktop/CMakeLists.txt)
work=/tmp/work; mkdir -p $work/bin; cd $work

cmake -S /src/desktop -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/qt -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build --parallel 5
ctest --test-dir build --parallel 5 --output-on-failure
DESTDIR=$work/AppDir cmake --install build

# Unpack the tools directly: AppImages can't start under emulation.
unpack() {
    local offset; offset=$(python3 - "$1" <<'P'
import struct, sys
h = open(sys.argv[1], 'rb').read(64)
print(struct.unpack_from('<Q', h, 40)[0] + struct.unpack_from('<H', h, 58)[0] * struct.unpack_from('<H', h, 60)[0])
P
)
    unsquashfs -q -n -o "$offset" -d "$2" "$1" >/dev/null
}
unpack /tools/linuxdeploy-$arch.AppImage ld
unpack /tools/linuxdeploy-plugin-qt-$arch.AppImage ldqt
printf '#!/bin/sh\nexec %s/ldqt/AppRun "$@"\n' $work > bin/linuxdeploy-plugin-qt; chmod +x bin/linuxdeploy-plugin-qt
export PATH=$work/bin:/qt/bin:$PATH QMAKE=/qt/bin/qmake LD_LIBRARY_PATH=/qt/lib NO_STRIP=1
export EXTRA_PLATFORM_PLUGINS="libqwayland.so;libqoffscreen.so"
# The Qt plugin leaves out what a window needs under Wayland.
wayland=()
for plugin in wayland-shell-integration/libxdg-shell.so wayland-decoration-client/libbradient.so \
        wayland-graphics-integration-client/libqt-plugin-wayland-egl.so; do
    install -D /qt/plugins/$plugin AppDir/usr/plugins/$plugin
    wayland+=(--deploy-deps-only AppDir/usr/plugins/$plugin)
done
ld/AppRun --appdir AppDir "${wayland[@]}" --plugin qt -d AppDir/usr/share/applications/com.w8msc.moriarty.desktop \
    -i AppDir/usr/share/icons/hicolor/256x256/apps/com.w8msc.moriarty.png
# Every desktop has its own D-Bus library; a bundled one needs system libraries that may be missing.
rm -f AppDir/usr/lib/lib{dbus-1,systemd,gcrypt,lz4,cap}.so.*
mkdir -p AppDir/usr/share/doc/moriarty
cp /src/LICENSE /src/THIRD_PARTY_NOTICES.md /src/desktop/packaging/licenses/* AppDir/usr/share/doc/moriarty/

mksquashfs AppDir app.squashfs -root-owned -noappend -comp zstd -quiet -no-progress
cat /tools/runtime-$arch app.squashfs > /out/Moriarty-$version-linux-$arch.AppImage
chmod +x /out/Moriarty-$version-linux-$arch.AppImage
