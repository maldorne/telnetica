#!/bin/sh
# Regenerates docs/static/screenshots/<scene>.png from the demo scenes
# (macOS). The screenshots are kept in the repository: run this after a
# change to the interface and commit them. Build the app in releasedbg first:
#   xmake f -m releasedbg && xmake build telnetica telnetica-testmud
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
bin=$root/build/macosx/arm64/releasedbg
bundle=$bin/Telnetica.app  # opened with `open -g`: never takes the focus
out=$root/docs/static/screenshots
port=${TELNETICA_DEMO_PORT:-4000}
mkdir -p "$out"
cfg=$(mktemp -d)
# Its TLS, WebSocket and login listeners on the next ports (the login ones
# on port + 3 and port + 4), which the scenes do not use.
"$bin/telnetica-testmud" "$port" "$((port + 1))" "$((port + 2))" "$((port + 3))" \
  >/dev/null 2>&1 &
mud=$!
trap 'kill $mud 2>/dev/null; wait $mud 2>/dev/null || true; rm -rf "$cfg"' EXIT
sleep 1
# capture <scene> <png name> [theme preset] [contrast: on, off or system]
capture() {
  rm -rf "$cfg" && mkdir -p "$cfg"
  if [ -n "${3:-}" ]; then
    printf '[appearance]\npreset = "%s"\n' "$3" >"$cfg/settings.toml"
  fi
  if [ -n "${4:-}" ]; then
    printf '[accessibility]\ncontrast = "%s"\n' "$4" >>"$cfg/settings.toml"
  fi
  open -g -n -W "$bundle" --args --config-dir "$cfg" --demo-scene "$1" \
    --demo-port "$port" --screenshot "$out/$2.png" \
    -ApplePersistenceIgnoreState YES
  if ! grep -q "demo: saved" "$cfg/telnetica.log"; then
    echo "capture-screenshots: no screenshot for $2" >&2
    cat "$cfg/telnetica.log" >&2
    exit 1
  fi
}
# The agents scenes turn the agents' server on at port + 5.
for scene in connect-form new-connection edit-mud characters theme-editor ansi palette settings password \
  agents agent-settings directory software-update; do
  capture "$scene" "$scene"
done
# The readme's picture: the colour scene in Classic VGA with increased contrast.
capture ansi readme-ansi-classic-vga classic-vga on
# One per built-in theme, for the gallery on the Themes page.
for preset in night paper sepia newsprint classic-vga phosphor; do
  capture theme "theme-$preset" "$preset"
done
