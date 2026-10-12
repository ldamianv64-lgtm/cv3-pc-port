#!/bin/bash
# Records an FCEUX trace of an .fm2 movie for the port's --trace mode.
#   bash tools/record_trace.sh ../_misc/castlevania3_misc.fm2 [out_prefix]
# Writes <out_prefix>.txt and <out_prefix>.ram (default: traces/<movie name>).
# Opens an FCEUX window that closes itself when the movie ends.
set -e
cd "$(dirname "$0")/.."

movie="$(cd "$(dirname "$1")" && pwd -W)/$(basename "$1")"
name="$(basename "$1" .fm2)"
mkdir -p traces
out="${2:-traces/$name}"
rom="$(cd .. && pwd -W)/_castlevania_3.nes"

export CV3_TRACE_OUT="$(cd "$(dirname "$out")" && pwd -W)/$(basename "$out")"
./third_party/fceux/fceux64.exe -playmovie "$movie" -readonly 1 \
    -lua "$(pwd -W)/tools/fceux_trace.lua" "$rom"
wc -l "$out.txt"
