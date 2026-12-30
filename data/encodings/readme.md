# Encoding data

Public data the encoding tables and character widths are generated from
(`tools/gen-encodings`). Committed exactly as published; refresh with
`tools/fetch-encoding-data.sh`.

| Files | Source | Terms |
|---|---|---|
| `index-*.txt` (single-byte, and the Chinese, Japanese and Korean multi-byte indexes) | WHATWG Encoding Standard, https://encoding.spec.whatwg.org/ | CC BY 4.0 |
| `8859-*.txt` | Unicode mapping tables, https://www.unicode.org/Public/MAPPINGS/ISO8859/ | Unicode terms of use, https://www.unicode.org/copyright.html; license text in [`license-unicode.txt`](license-unicode.txt) |
| `cp*.txt` | Unicode mapping tables, https://www.unicode.org/Public/MAPPINGS/VENDORS/MICSFT/PC/ | Unicode terms of use; license text in [`license-unicode.txt`](license-unicode.txt) |
| `east-asian-width.txt`, `unicode-data.txt` | Unicode Character Database 17.0.0, https://www.unicode.org/Public/17.0.0/ucd/ | Unicode License v3, full text in [`license-unicode.txt`](license-unicode.txt) |

`manifest.txt` is Telnetica's own: the list of supported encodings, their
names and aliases, and which files each one is generated from.
