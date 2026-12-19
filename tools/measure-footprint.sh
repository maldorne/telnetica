#!/bin/sh
# Measures start time and idle footprint of a releasedbg build (macOS):
#   xmake f -m releasedbg && xmake build telnetica telnetica-testmud
#   tools/measure-footprint.sh
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
bin=$root/build/macosx/arm64/releasedbg
bundle=$bin/Telnetica.app  # opened with `open -g`: never takes the focus
port=${TELNETICA_DEMO_PORT:-4000}
cfg=$(mktemp -d)
"$bin/telnetica-testmud" "$port" >/dev/null 2>&1 &
mud=$!
trap 'kill $mud 2>/dev/null; wait $mud 2>/dev/null || true; rm -rf "$cfg"' EXIT
sleep 1

echo "## Start (10 launches, process start to first paint, as the app reports it)"
for i in 1 2 3 4 5 6 7 8 9 10; do
  rm -f "$cfg/paint.txt"  # open --stdout appends
  open -g -n -W --stdout "$cfg/paint.txt" "$bundle" --args --config-dir "$cfg" --exit-after-paint
  cat "$cfg/paint.txt"
done

echo "## Idle with 10 000 lines"
open -g -n "$bundle" --args --config-dir "$cfg" --demo-scene flood --demo-port "$port"
sleep 30
# This run's instance only, found by its configuration folder.
pid=$(pgrep -n -f -- "--config-dir $cfg")
ps -o rss= -p "$pid" | awk '{printf "resident: %.1f MB\n", $1 / 1024}'
footprint -p "$pid" 2>/dev/null | grep -i "phys_footprint:" || true
top -l 4 -s 5 -pid "$pid" -stats cpu | tail -1 | awk '{print "cpu: " $1 "%"}'
kill "$pid"
