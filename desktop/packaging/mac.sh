#!/bin/bash
# Makes a disk image that runs on Intel and Apple silicon Macs.
# Usage: mac.sh QT_DIR WORK_DIR OUT_DIR
# QT_DIR is Qt's own universal build (Homebrew's covers one processor type), for example from:
#   aqt install-qt mac desktop 6.10.3 clang_64 -m qtserialport
set -euo pipefail
desktop=$(cd "$(dirname "$0")/.." && pwd)
qt=$1 work=$2 out=$3
version=$(sed -n 's/^project(Moriarty VERSION \([0-9.]*\).*/\1/p' "$desktop/CMakeLists.txt")

cmake -S "$desktop" -B "$work" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qt" \
    -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build "$work" --parallel 6
ctest --test-dir "$work" --parallel 6 --output-on-failure

stage=$(mktemp -d "$work/dmg.XXXXXX")
chmod 755 "$stage"
app="$stage/Moriarty.app"
ditto "$work/Moriarty.app" "$app"
"$qt/bin/macdeployqt" "$app" -verbose=1
# Plugins the app doesn't use, and the frameworks only they need.
rm -rf "$app/Contents/PlugIns/"{imageformats,iconengines,platforminputcontexts,networkinformation,tls,generic}
while :; do
    removed=no
    for framework in "$app"/Contents/Frameworks/*.framework; do
        name=$(basename "$framework" .framework)
        if ! find "$app/Contents" -type f \( -perm +111 -o -name '*.dylib' \) ! -path "$framework/*" \
                -exec otool -L {} + 2>/dev/null | grep "^[[:space:]].*/$name.framework/" >/dev/null; then
            rm -rf "$framework"; removed=yes
        fi
    done
    [ $removed = yes ] || break
done
licenses="$app/Contents/Resources/licenses"
mkdir -p "$licenses"
cp "$desktop/../LICENSE" "$desktop/../THIRD_PARTY_NOTICES.md" "$desktop/packaging/licenses/"* "$licenses/"
# An ad-hoc signature: enough to run, but not notarized by Apple.
codesign --force --deep -s - "$app"
codesign --verify --deep --strict "$app"
touch "$app"
ln -s /Applications "$stage/Applications"
mkdir -p "$out"
hdiutil create -volname "Moriarty $version" -srcfolder "$stage" -fs HFS+ -format UDZO -ov \
    "$out/Moriarty-$version-mac.dmg"
