#!/bin/bash
# Builds a release for players: a zip with the game, SDL2.dll, an empty rom/
# folder and the notices, ready to unzip, add a ROM and play.
#   bash tools/package_release.sh VERSION      (e.g. 0.1.0)
# -> dist/cv3-pc-port-VERSION-windows-x64.zip. Always the plain build (no
# reference code), from scratch in build/release, without debug info.
set -eu
cd "$(dirname "$0")/.."
version=${1:?usage: bash tools/package_release.sh VERSION}
name=cv3-pc-port-$version-windows-x64
out=dist/$name

[ -d third_party/SDL2-2.30.9 ] || bash tools/get_deps.sh
rm -rf build/release "$out" "dist/$name.zip"
mingw32-make -j8 REFERENCE=0 BUILD=build/release \
    CXXFLAGS_EXTRA="-DCV3_VERSION=\\\"$version\\\"" build/release/cv3.exe build/release/SDL2.dll

mkdir -p "$out/rom" "$out/famicom-ost"
strip -o "$out/cv3.exe" build/release/cv3.exe
cp build/release/SDL2.dll "$out/"
cp release/README.txt "$out/README.txt"
cp release/famicom-ost.txt "$out/famicom-ost/README.txt"
cp rom/README.txt "$out/rom/README.txt"
cp LICENSE THIRD_PARTY.md "$out/"

# Nothing of a ROM or music may be in a release.
if find "$out" -type f \( -iname '*.nes' -o -iname '*.mp3' \) | grep -q .; then
    echo "a ROM or music file is in $out: not packaged" >&2
    exit 1
fi
powershell.exe -NoProfile -Command "Compress-Archive -Path '$out' -DestinationPath 'dist/$name.zip'"
echo "dist/$name.zip"
