#!/bin/bash
# Builds a release for players, ready to unpack, add a ROM and play: the game,
# an empty rom/ folder, the readmes and the notices.
#   bash tools/package_release.sh VERSION      (e.g. 0.1.0)
# On Windows (MinGW, Git Bash): dist/cv3-pc-port-VERSION-windows-x64.zip,
# with SDL2.dll. On Linux: dist/cv3-pc-port-VERSION-linux-x64.tar.gz (the
# system's SDL2: libsdl2-2.0-0, on every desktop). Always the plain build
# (no reference code), from scratch in build/release, without debug info.
# Build Linux releases on an older distribution (Ubuntu 22.04, e.g. in WSL):
# the binary then needs only glibc 2.34 (24.04's headers and GCC 13 ask for
# 2.38), so it runs on Ubuntu 22.04+, Debian 12+, Fedora 36+ and SteamOS.
set -eu
cd "$(dirname "$0")/.."
version=${1:?usage: bash tools/package_release.sh VERSION}
case "$(uname -s)" in
    MINGW* | MSYS* | CYGWIN*) platform=windows make=mingw32-make exe=cv3.exe ;;
    *) platform=linux make=make exe=cv3 ;;
esac
name=cv3-pc-port-$version-$platform-x64
out=dist/$name

bash tools/get_deps.sh
rm -rf build/release "$out" "dist/$name.zip" "dist/$name.tar.gz"
targets=build/release/$exe
[ $platform = windows ] && targets="$targets build/release/SDL2.dll"
$make -j8 REFERENCE=0 BUILD=build/release CXXFLAGS_EXTRA="-DCV3_VERSION=\\\"$version\\\"" $targets

mkdir -p "$out/rom" "$out/famicom-ost"
strip -o "$out/$exe" "build/release/$exe"
[ $platform = windows ] && cp build/release/SDL2.dll "$out/"
cp release/README.txt "$out/README.txt"
cp release/famicom-ost.txt "$out/famicom-ost/README.txt"
cp rom/README.txt "$out/rom/README.txt"
cp LICENSE THIRD_PARTY.md "$out/"

# Nothing of a ROM or music may be in a release.
if find "$out" -type f \( -iname '*.nes' -o -iname '*.mp3' \) | grep -q .; then
    echo "a ROM or music file is in $out: not packaged" >&2
    exit 1
fi
if [ $platform = windows ]; then
    powershell.exe -NoProfile -Command "Compress-Archive -Path '$out' -DestinationPath 'dist/$name.zip'"
    echo "dist/$name.zip"
else
    tar -C dist -czf "dist/$name.tar.gz" "$name"
    echo "dist/$name.tar.gz"
fi
