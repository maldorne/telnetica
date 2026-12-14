#!/bin/sh
# Extracts the interface strings (tr, trn) into locale/telnetica.pot and
# merges them into every locale/*.po. Run after changing UI text.
set -eu
cd "$(dirname "$0")/.."
find src/app \( -name '*.cpp' -o -name '*.hpp' -o -name '*.mm' \) | sort | xargs xgettext \
  --from-code=UTF-8 --language=C++ \
  --keyword=tr --keyword=trn:1,2 \
  --add-comments=TRANSLATORS: \
  --package-name=Telnetica --msgid-bugs-address=https://github.com/maldorne/telnetica/issues \
  --sort-by-file --no-wrap \
  -o locale/telnetica.pot
for po in locale/*.po; do
  [ -e "$po" ] || continue
  msgmerge --quiet --update --backup=none --no-fuzzy-matching --no-wrap "$po" locale/telnetica.pot
done
