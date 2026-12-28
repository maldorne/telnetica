#!/bin/sh
# Builds the macOS disk image for a release and adds it to the GitHub
# release of that tag (a draft, made by the release workflow or here):
#   tools/release-macos.sh v0.1.0
# Run on a Mac with Apple Silicon, from a clean checkout of the tag.
# The app is signed ad hoc, as every build is: until it is signed with a
# Developer ID and notarized, macOS asks the user to allow it on first open.
set -eu
tag=${1:?usage: tools/release-macos.sh vX.Y.Z}
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

version=$(sed -n 's/^set_version("\(.*\)")$/\1/p' xmake.lua)
[ "v$version" = "$tag" ] || { echo "release-macos: $tag does not match version $version in xmake.lua" >&2; exit 1; }
[ "$(git rev-parse HEAD)" = "$(git rev-parse "$tag^{commit}")" ] || { echo "release-macos: HEAD is not $tag" >&2; exit 1; }
[ -z "$(git status --porcelain --untracked-files=no)" ] || { echo "release-macos: the checkout has changes" >&2; exit 1; }

# A configuration of its own, so the everyday one (debug) is left alone.
export XMAKE_CONFIGDIR="$root/build/release-config"
xmake f -m release -y >/dev/null
xmake build -y telnetica telnetica-tests
xmake run telnetica-tests

bin=$root/build/macosx/arm64/release
name=telnetica-$tag-macos-arm64
stage=$root/build/dmg-stage
dmg=$root/build/$name.dmg
rm -rf "$stage" "$dmg"
mkdir -p "$stage"
cp -R "$bin/Telnetica.app" "$stage/"
ln -s /Applications "$stage/Applications"
cp license.md third-party-notices.md "$stage/"
# diskutil image (macOS 26 and later) replaces hdiutil create. Its progress
# is noise: its output is shown only when it fails.
if ! out=$(diskutil image create from --format UDZO --volumeName "Telnetica $tag" "$stage" "$dmg" 2>&1); then
  echo "$out" >&2
  exit 1
fi
rm -rf "$stage"

if gh release view "$tag" >/dev/null 2>&1; then
  gh release upload "$tag" "$dmg" --clobber
else
  gh release create "$tag" "$dmg" --draft --verify-tag --title "Telnetica $tag" --generate-notes
fi
echo "release-macos: $dmg added to the $tag release"
