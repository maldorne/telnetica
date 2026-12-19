---
title: Encodings
section: Reference
nav_order: 0
---
Telnetica decodes the text a MUD sends, and encodes the commands you type, with one character encoding per connection. Each saved MUD has its own encoding, chosen in the Encoding field of the connection form. The default encoding in the General settings, UTF-8 unless you change it, is what the form shows when there is neither a saved MUD nor a previous connection to fill it in from. Bytes that are not valid in the chosen encoding are shown as `�` (U+FFFD), and characters you type that the encoding cannot represent are sent as `?`. In settings and MUD files, an encoding can be written by its name or by any of the other accepted names below.

<!-- generated:encodings -->

The single-byte tables come from the [WHATWG Encoding Standard](https://encoding.spec.whatwg.org/), except the DOS code pages and a few ISO 8859 parts that the standard does not define, which come from the Unicode Consortium's mapping files.
