#!/bin/bash
# Downloads the build's dependencies into third_party/:
#   - on Windows, SDL2 2.30.9's MinGW development package (zlib license;
#     Linux uses the system's: apt install libsdl2-dev, dnf install SDL2-devel),
#   - dr_mp3.h from mackron/dr_libs (public domain / MIT-0), the MP3
#     decoder for the Famicom music option.
#   bash tools/get_deps.sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p third_party/dr_libs

windows=0
case "$(uname -s)" in MINGW* | MSYS* | CYGWIN*) windows=1 ;; esac
if [ $windows = 1 ] && [ ! -d third_party/SDL2-2.30.9 ]; then
    curl -fL -o third_party/sdl2.tar.gz \
        https://github.com/libsdl-org/SDL/releases/download/release-2.30.9/SDL2-devel-2.30.9-mingw.tar.gz
    tar -xzf third_party/sdl2.tar.gz -C third_party
    rm third_party/sdl2.tar.gz
fi

if [ ! -f third_party/dr_libs/dr_mp3.h ]; then
    curl -fL -o third_party/dr_libs/dr_mp3.h \
        https://raw.githubusercontent.com/mackron/dr_libs/master/dr_mp3.h
fi
echo "third_party/ is ready"
