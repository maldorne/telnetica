# Fuzz targets

libFuzzer targets for the code that reads what a server sends:

- `fuzz-telnet`: the telnet parser answers the same whether input arrives whole or in two pieces, and the subnegotiation payload parsers (CHARSET, NAWS, TTYPE) take any input.
- `fuzz-mccp`: the MCCP inflater ends a stream the same way, at the same byte, with the same text, whole or in two pieces; anything deflated inflates back to itself.
- `fuzz-utf8`: the UTF-8 decoder gives the same text whole or split, and its output decodes to itself.
- `fuzz-single-byte`: any single-byte encoding decodes and encodes back to one byte per character.
- `fuzz-cjk`: any multi-byte encoding (GBK, gb18030, Big5, Shift_JIS, EUC-JP, ISO-2022-JP, EUC-KR) gives the same text whole or split, valid UTF-8, and text its encoder writes the same way again.
- `fuzz-ansi`: every style run the ANSI parser produces lies inside its line.
- `fuzz-releases`: any answer to the update check reads without a crash; every release kept links under the repository, and the one offered is newer than the one running.

They need LLVM clang (Apple's clang has no libFuzzer) and build no GUI:

```sh
# Linux
xmake f -m debug --toolchain=clang --fuzz=y
# macOS, with Homebrew's LLVM
xmake f -m debug --toolchain=llvm --sdk=$(brew --prefix llvm) --target_minver=15.0 --fuzz=y

xmake build fuzz-telnet
xmake run fuzz-telnet -max_total_time=60 fuzz/corpus/telnet
```

Seeds live in `corpus/<target>/`. Copy them to a scratch folder before a long run: libFuzzer adds every new input it finds to the folder it is given.
