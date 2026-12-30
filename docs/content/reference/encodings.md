---
title: Encodings
section: Reference
nav_order: 0
---
Telnetica decodes the text a MUD sends, and encodes the commands you type, with one character encoding per connection. Each saved MUD has its own encoding, chosen in the Encoding field of the connection form. The default encoding in the General settings, UTF-8 unless you change it, is what the form shows when there is neither a saved MUD nor a previous connection to fill it in from. Bytes that are not valid in the chosen encoding are shown as `�` (U+FFFD), and characters you type that the encoding cannot represent are sent as `?`. In settings and MUD files, an encoding can be written by its name or by any of the other accepted names below.

<!-- generated:encodings -->

The single-byte tables come from the [WHATWG Encoding Standard](https://encoding.spec.whatwg.org/), except the DOS code pages and a few ISO 8859 parts that the standard does not define, which come from the Unicode Consortium's mapping files.

## Chinese, Japanese and Korean

The multi-byte encodings follow the WHATWG Encoding Standard too, its tables and its rules for invalid bytes, as web browsers do. A character split between two packets from the MUD is put together again. Their characters take two columns of the output, as in a terminal; half-width katakana take one.

- **GBK** is the one to choose for MUDs that say GB2312: GBK contains it. **GB18030** contains GBK and can also encode every Unicode character.
- **Big5** includes the Hong Kong Supplementary Character Set (HKSCS) when decoding; what you type is encoded without the HKSCS extensions, as browsers do.
- **Shift_JIS** is Microsoft's code page 932, with the NEC and IBM extensions. **EUC-JP** has the same characters, and decodes JIS X 0212 as well but does not encode it.
- **ISO-2022-JP** switches between ASCII and Japanese with escape sequences; each command you send ends back in ASCII.
- **EUC-KR** is Microsoft's code page 949 (Unified Hangul Code), so every Hangul syllable can be written.
