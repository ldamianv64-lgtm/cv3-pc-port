#!/bin/bash
# Regression gate: replays every FCEUX trace in traces/ with both checks on:
#   - lockstep: the port vs the interpreter running the original code, every
#     frame (exact with --no-rewrites; with the hand-written C++ active,
#     CPU timing and scratch RAM are not compared, see verify/lockstep.h);
#   - hardware: game RAM vs the trace's RAM snapshots from FCEUX.
# Runs the traces in parallel and fails if any of them fails.
#   bash tools/verify_all.sh [extra cv3 flags, e.g. --no-rewrites]
# CV3_EXE=path runs another build (e.g. a copy, so the next build can link
# while the gate runs); CV3_LOGS=dir puts the logs elsewhere (default
# build/verify), so two gates can run at once.
# (record traces first: tools/record_trace.sh)
set -u
cd "$(dirname "$0")/.."

shopt -s nullglob
traces=(traces/*.txt)
if [ ${#traces[@]} -eq 0 ]; then
    echo "no traces in traces/; record them with tools/record_trace.sh" >&2
    exit 1
fi

logs="${CV3_LOGS:-build/verify}"
mkdir -p "$logs"
pids=()
for t in "${traces[@]}"; do
    name=$(basename "$t" .txt)
    "${CV3_EXE:-./build/cv3.exe}" --headless --lockstep --trace "traces/$name" "$@" > "$logs/$name.log" 2>&1 &
    pids+=($!)
done

status=0
for i in "${!traces[@]}"; do
    name=$(basename "${traces[$i]}" .txt)
    if wait "${pids[$i]}"; then
        echo "PASS $name"
        grep -h '^trace: [0-9]\|^lockstep: all' "$logs/$name.log" | sed 's/^/    /'
    else
        echo "FAIL $name (see $logs/$name.log):"
        grep -v '^  \$\|sound engine a tick' "$logs/$name.log" | head -20 | sed 's/^/    /'
        status=1
    fi
done
exit $status
