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
xmake build -P docs/tool -y telnetica-docs
xmake run -P docs/tool telnetica-docs --in "$stage" --out "$out" \
  --base-url "$base" --template "$root/docs/templates/layout.html" \
  --static "$root/docs/static" --check
