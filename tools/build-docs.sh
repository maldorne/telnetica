#!/bin/sh
# Builds the documentation site: tools/build-docs.sh [out dir] [base url]
#   out dir   default docs/dist
#   base url  default empty (site at the root); CI passes /telnetica
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$root/docs/dist}
base=${2:-}
stage=$root/build/docs-stage
cd "$root"
xmake build -y telnetica-docs-data
xmake run telnetica-docs-data "$root/docs/content" "$stage" "$root"
# The generator is its own xmake project; it keeps its configuration apart
# so it does not replace the app's (both would live in .xmake/ otherwise).
export XMAKE_CONFIGDIR="$root/build/docs-tool-config"
xmake f -P docs/tool -m release -y >/dev/null
xmake build -P docs/tool -y telnetica-docs
xmake run -P docs/tool telnetica-docs --in "$stage" --out "$out" \
  --base-url "$base" --template "$root/docs/templates/layout.html" \
  --static "$root/docs/static" --check
