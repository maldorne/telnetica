#!/bin/sh
# Downloads the public data the encoding tables are generated from.
# The files are committed; run this from the repository root only to update
# them, then rebuild and run the tests.
set -eu

dir=data/encodings
whatwg=https://encoding.spec.whatwg.org
unicode=https://www.unicode.org/Public
get() { curl -fsSL -A "telnetica-data-fetch" "$1" -o "$2"; }

for name in ibm866 iso-8859-2 iso-8859-3 iso-8859-4 iso-8859-5 iso-8859-6 \
    iso-8859-7 iso-8859-8 iso-8859-10 iso-8859-13 iso-8859-14 iso-8859-15 \
    iso-8859-16 koi8-r koi8-u macintosh windows-874 windows-1250 \
    windows-1251 windows-1252 windows-1253 windows-1254 windows-1255 \
    windows-1256 windows-1257 windows-1258 x-mac-cyrillic \
    gb18030 gb18030-ranges big5 euc-kr jis0208 jis0212 iso-2022-jp-katakana; do
  get "$whatwg/index-$name.txt" "$dir/index-$name.txt"
done

for n in 1 9 11; do
  get "$unicode/MAPPINGS/ISO8859/8859-$n.TXT" "$dir/8859-$n.txt"
done

for n in 437 737 850 869; do
  get "$unicode/MAPPINGS/VENDORS/MICSFT/PC/CP$n.TXT" "$dir/cp$n.txt"
done

get "$unicode/17.0.0/ucd/EastAsianWidth.txt" "$dir/east-asian-width.txt"
get "$unicode/17.0.0/ucd/UnicodeData.txt" "$dir/unicode-data.txt"
get "https://www.unicode.org/license.txt" "$dir/license-unicode.txt"
