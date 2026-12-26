#!/bin/bash
# Makes a .deb from the AppImage that linux.sh made, so both hold the same files. Qt is included, because
# older Debian and Ubuntu versions don't have a new enough one. Runs inside the same image as linux.sh:
#   deb.sh APPIMAGE OUT_DIR
set -euo pipefail
appimage=$1 out=$2
version=$(basename "$appimage" | cut -d- -f2)
arch=$(dpkg --print-architecture)
work=$(mktemp -d); chmod 755 "$work"; root=$work/root
offset=$(python3 - "$appimage" <<'P'
import struct, sys
h = open(sys.argv[1], 'rb').read(64)
print(struct.unpack_from('<Q', h, 40)[0] + struct.unpack_from('<H', h, 58)[0] * struct.unpack_from('<H', h, 60)[0])
P
)
unsquashfs -q -n -o "$offset" -d "$work/app" "$appimage" >/dev/null

mkdir -p "$root/usr/lib/moriarty" "$root/usr/bin" "$root/usr/share/doc" "$root/DEBIAN"
cp -a "$work/app/usr/"{bin,lib,plugins} "$root/usr/lib/moriarty/"
[ ! -d "$work/app/usr/translations" ] || cp -a "$work/app/usr/translations" "$root/usr/lib/moriarty/"
ln -s ../lib/moriarty/bin/moriarty "$root/usr/bin/moriarty"
cp -a "$work/app/usr/share/"{applications,icons} "$root/usr/share/"
cp -a "$work/app/usr/share/doc/moriarty" "$root/usr/share/doc/"
cat "$root/usr/share/doc/moriarty/"{LICENSE,THIRD_PARTY_NOTICES.md} > "$root/usr/share/doc/moriarty/copyright"
chmod -R u=rwX,go=rX "$root"

# Qt's ARM build needs a newer C library than its Intel/AMD one.
libc=$(find "$root" -type f \( -name '*.so*' -o -name moriarty \) -exec strings {} + | grep -oE '^GLIBC_2\.[0-9]+' |
    sort -uV | tail -1)
cat > "$root/DEBIAN/control" <<C
Package: moriarty
Version: $version
Architecture: $arch
Maintainer: Mike Case, W8MSC <w8msc.radio@gmail.com>
Installed-Size: $(du -sk "$root/usr" | cut -f1)
Depends: libc6 (>= ${libc#GLIBC_}), libstdc++6, zlib1g, libdbus-1-3, libegl1, libfontconfig1, libfreetype6, libgl1, libopengl0, libharfbuzz0b, libice6, libsm6, libwayland-client0, libx11-6, libx11-xcb1, libxcb1
Section: hamradio
Priority: optional
Homepage: https://github.com/w8msc/Moriarty
Description: Send Morse code through a WinKeyer-compatible keyer
 Moriarty sends typed text and macros as Morse code (CW) through a keyer such
 as a Mortty, and logs contacts to an ADIF file.
C
dpkg-deb --root-owner-group -Zxz --build "$root" "$out/moriarty_${version}_$arch.deb"
