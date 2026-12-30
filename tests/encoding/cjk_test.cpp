// The multi-byte encodings against the WHATWG Encoding Standard: its
// labels, its index files in data/encodings, and the error rules of each
// decoder (which bytes are read again after an error).
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/encoding/encoding.hpp"
#include "core/encoding/utf8.hpp"
#include "encoding/data_files.hpp"

namespace enc = telnetica::encoding;

namespace {

  const enc::EncodingInfo &info(std::string_view id) {
    const auto *found = enc::findEncoding(id);
    REQUIRE(found);
    return *found;
  }

  std::string decode(std::string_view id, std::string_view bytes) {
    auto        d = enc::makeDecoder(info(id));
    std::string out;
    d->decode(bytes, out);
    d->flush(out);
    return out;
  }

  // One byte per decode call.
  std::string decodeByteByByte(std::string_view id, std::string_view bytes) {
    auto        d = enc::makeDecoder(info(id));
    std::string out;
    for (const char c : bytes)
      d->decode(std::string_view(&c, 1), out);
    d->flush(out);
    return out;
  }

  std::string encode(std::string_view id, std::string_view utf8) {
    std::string out;
    enc::makeEncoder(info(id))->encode(utf8, out);
    return out;
  }

  std::string u8(char32_t cp) {
    std::string out;
    telnetica::utf8::append(out, cp);
    return out;
  }

  const std::string fffd = "\xEF\xBF\xBD";

  // Pointer and code point, as an index file lists them.
  std::vector<std::pair<std::uint32_t, char32_t>>
  readIndex(const std::string &file) {
    std::ifstream in(encoding_test::dataDir() + file);
    REQUIRE(in);
    std::vector<std::pair<std::uint32_t, char32_t>> out;
    std::string                                     line;
    while (std::getline(in, line)) {
      unsigned pointer = 0, cp = 0;
      if (line.empty() || line[0] == '#' ||
          std::sscanf(line.c_str(), " %u 0x%x", &pointer, &cp) != 2)
        continue;
      out.emplace_back(pointer, static_cast<char32_t>(cp));
    }
    REQUIRE(out.size() > 60);
    return out;
  }

  std::string twoBytes(std::uint32_t a, std::uint32_t b) {
    return {static_cast<char>(a), static_cast<char>(b)};
  }

  const char *const multiByte[] = {
      "gbk", "gb18030", "big5", "shift_jis", "euc-jp", "iso-2022-jp", "euc-kr"};

}  // namespace

TEST_CASE("the multi-byte encodings answer to the WHATWG labels and common "
          "names") {
  const std::pair<const char *, const char *> labels[] = {
      {"chinese", "gbk"},
      {"csgb2312", "gbk"},
      {"csiso58gb231280", "gbk"},
      {"gb2312", "gbk"},
      {"GB2312", "gbk"},
      {"gb_2312", "gbk"},
      {"gb_2312-80", "gbk"},
      {"gbk", "gbk"},
      {"iso-ir-58", "gbk"},
      {"x-gbk", "gbk"},
      {"EUC-CN", "gbk"},
      {"CP936", "gbk"},
      {"GB18030", "gb18030"},
      {"big5", "big5"},
      {"Big5-HKSCS", "big5"},
      {"cn-big5", "big5"},
      {"csbig5", "big5"},
      {"x-x-big5", "big5"},
      {"cseucpkdfmtjapanese", "euc-jp"},
      {"EUC-JP", "euc-jp"},
      {"x-euc-jp", "euc-jp"},
      {"csiso2022jp", "iso-2022-jp"},
      {"ISO-2022-JP", "iso-2022-jp"},
      {"csshiftjis", "shift_jis"},
      {"ms932", "shift_jis"},
      {"ms_kanji", "shift_jis"},
      {"shift-jis", "shift_jis"},
      {"Shift_JIS", "shift_jis"},
      {"SJIS", "shift_jis"},
      {"windows-31j", "shift_jis"},
      {"x-sjis", "shift_jis"},
      {"CP932", "shift_jis"},
      {"cseuckr", "euc-kr"},
      {"csksc56011987", "euc-kr"},
      {"EUC-KR", "euc-kr"},
      {"iso-ir-149", "euc-kr"},
      {"korean", "euc-kr"},
      {"ks_c_5601-1987", "euc-kr"},
      {"ks_c_5601-1989", "euc-kr"},
      {"ksc5601", "euc-kr"},
      {"ksc_5601", "euc-kr"},
      {"windows-949", "euc-kr"},
      {"CP949", "euc-kr"},
  };
  for (const auto &[label, id] : labels) {
    CAPTURE(label);
    const auto *found = enc::findEncoding(label);
    REQUIRE(found);
    CHECK(found->id == id);
    CHECK(found->table == nullptr);
  }
}

TEST_CASE("text in each multi-byte encoding decodes") {
  CHECK(decode("gbk", "\xD6\xD0\xCE\xC4") == "中文");
  CHECK(decode("gb18030", "\xD6\xD0\xCE\xC4") == "中文");
  CHECK(decode("gbk", "a\x80z") == "a€z");
  CHECK(decode("gb18030", "\xA2\xE3") == "€");
  CHECK(decode("gb18030", "\x90\x30\x81\x30") == u8(0x10000));
  CHECK(decode("gb18030", "\x81\x30\x81\x30") == u8(0x80));
  CHECK(decode("gb18030", "\x81\x35\xF4\x37") == u8(0xE7C7));
  CHECK(decode("gb18030", "\xA3\xA0") == u8(0x3000));
  CHECK(decode("big5", "\xA4\xA4\xA4\xE5") == "中文");
  CHECK(decode("big5", "\x87\x45") == u8(0x27267));         // HKSCS, plane 2
  CHECK(decode("big5", "\x88\x62") == "\xC3\x8A\xCC\x84");  // Ê + macron
  CHECK(decode("big5", "\x88\x64") == "\xC3\x8A\xCC\x8C");  // Ê + caron
  CHECK(decode("big5", "\x88\xA3") == "\xC3\xAA\xCC\x84");  // ê + macron
  CHECK(decode("big5", "\x88\xA5") == "\xC3\xAA\xCC\x8C");  // ê + caron
  CHECK(decode("shift_jis", "\x93\xFA\x96\x7B") == "日本");
  CHECK(decode("shift_jis", "\xB1\x80") == "ｱ\xC2\x80");
  CHECK(decode("shift_jis", "\xF0\x40") == u8(0xE000));  // user-defined
  CHECK(decode("shift_jis", "\xF9\xFC") == u8(0xE757));
  CHECK(decode("euc-jp", "\xC6\xFC\xCB\xDC") == "日本");
  CHECK(decode("euc-jp", "\x8E\xB1") == "ｱ");
  CHECK(decode("euc-jp", "\x8F\xA2\xAF") == "˘");  // JIS X 0212
  CHECK(decode("iso-2022-jp", "a\x1B$BF|K\\\x1B(Bb") == "a日本b");
  CHECK(decode("iso-2022-jp", "\x1B(J\\~\x1B(B\\~") == "¥‾\\~");
  CHECK(decode("iso-2022-jp", "\x1B(I1") == "ｱ");
  CHECK(decode("euc-kr", "\xC7\xD1\xB1\xB9") == "한국");
  CHECK(decode("euc-kr", "\x81\x41") == u8(0xAC02));  // Unified Hangul Code
}

TEST_CASE("decoding errors become U+FFFD and an ASCII byte after them is "
          "read again") {
  // A lead byte, then ASCII.
  for (const auto *id : {"gbk", "big5", "shift_jis", "euc-kr"}) {
    CAPTURE(id);
    CHECK(decode(id, "\x81 a") == fffd + " a");
  }
  CHECK(decode("euc-jp", "\xA1 a") == fffd + " a");
  // Bytes that never start a sequence.
  CHECK(decode("gbk", "\xFF") == fffd);
  CHECK(decode("big5", "\x80\xFF") == fffd + fffd);
  CHECK(decode("shift_jis", "\xA0\xFD") == fffd + fffd);
  CHECK(decode("euc-kr", "\x80\xFF") == fffd + fffd);
  CHECK(decode("euc-jp", "\x80\xFF") == fffd + fffd);
  // A pair the index leaves empty, not ASCII: nothing is read again.
  CHECK(decode("euc-kr", "\xC9\xA1z") == fffd + "z");
  CHECK(decode("big5", "\xA3\xE2z") == fffd + "z");
  // gb18030: after a failed four-byte sequence, the second, third and
  // fourth bytes are read again; after a failed third byte, the second and
  // third.
  CHECK(decode("gb18030", "\x81\x30\x81 ") == fffd + "0" + fffd + " ");
  CHECK(decode("gb18030", "\x81\x30 ") == fffd + "0 ");
  CHECK(decode("gb18030", "\x81\x30\x81\x30\x81\x30") == u8(0x80) + fffd);
  // Four-byte pointers past the ranges.
  CHECK(decode("gb18030", "\x84\x31\xA5\x30") == fffd);
  CHECK(decode("gb18030", "\xE3\x32\x9A\x36") == fffd);
  CHECK(decode("gb18030", "\xE3\x32\x9A\x35") == u8(0x10FFFF));
  // EUC-JP: 0x8E needs a half-width katakana; 0x8F two more bytes.
  CHECK(decode("euc-jp", "\x8E\x41") == fffd + "A");
  CHECK(decode("euc-jp", "\x8F\xA1\x41") == fffd + "A");
  CHECK(decode("euc-jp", "\x8F\x41") == fffd + "A");
  // Truncated at the end of the stream.
  CHECK(decode("gb18030", "a\x81\x30\x81") == "a" + fffd);
  CHECK(decode("big5", "a\xA4") == "a" + fffd);
  CHECK(decode("euc-jp", "a\x8F\xA2") == "a" + fffd);
}

TEST_CASE("ISO-2022-JP decoding errors follow its escape rules") {
  // Two escapes with nothing between them.
  CHECK(decode("iso-2022-jp", "\x1B(B\x1B(Ja") == fffd + "a");
  CHECK(decode("iso-2022-jp", "\x1B(Bx\x1B(Ja") == "xa");
  // An unknown escape: its bytes are read again in the current state.
  CHECK(decode("iso-2022-jp", "\x1Bx") == fffd + "x");
  CHECK(decode("iso-2022-jp", "\x1B$A") == fffd + "$A");
  CHECK(decode("iso-2022-jp", "a\x1B$") == "a" + fffd + "$");
  CHECK(decode("iso-2022-jp", "a\x1B") == "a" + fffd);
  // Shift codes and bytes past ASCII.
  CHECK(decode("iso-2022-jp", "\x0E\x0F\x80") == fffd + fffd + fffd);
  // Half a character at the end, or before an escape.
  CHECK(decode("iso-2022-jp", "\x1B$BF") == fffd);
  CHECK(decode("iso-2022-jp", "\x1B$BF\x1B(Ba") == fffd + "a");
  // Katakana state: only 0x21 to 0x5F.
  CHECK(decode("iso-2022-jp", "\x1B(I\x60") == fffd);
}

TEST_CASE("a sequence split across reads decodes as if it arrived whole") {
  const std::pair<const char *, std::string_view> samples[] = {
      {"gbk", "a\xD6\xD0\xCE\xC4\x81 \xFF\x80"},
      {"gb18030", "\x90\x30\x81\x30\x81\x30\x81 \x81\x30 \x84\x31\xA5\x30z"},
      {"big5", "\xA4\xA4\x88\x62\x87\x45\x81 \xA3\xE2z\xA3\xE1"},
      {"shift_jis", "\x93\xFA\xB1\x80\xF0\x40\x81 \xA0"},
      {"euc-jp", "\xC6\xFC\x8E\xB1\x8F\xA2\xAF\x8F\xA1\x41\x8E\x41"},
      {"iso-2022-jp",
       "a\x1B$BF|K\\\x1B(Bb\x1B(J\\\x1B(I1\x1B(B\x1B(Jx\x1B$A\x1B$BF\x1B(B"},
      {"euc-kr", "\xC7\xD1\xB1\xB9\x81\x41\xC9\xA1\x81 "},
  };
  for (const auto &[id, bytes] : samples) {
    CAPTURE(id);
    const std::string whole = decode(id, bytes);
    CHECK(decodeByteByByte(id, bytes) == whole);
    for (std::size_t cut = 1; cut < bytes.size(); ++cut) {
      auto        d = enc::makeDecoder(info(id));
      std::string out;
      d->decode(bytes.substr(0, cut), out);
      d->decode(bytes.substr(cut), out);
      d->flush(out);
      CAPTURE(cut);
      CHECK(out == whole);
    }
  }
}

TEST_CASE("every index entry decodes from the bytes the standard gives it") {
  for (const auto &[pointer, cp] : readIndex("index-gb18030.txt")) {
    const auto bytes =
        twoBytes(pointer / 190 + 0x81,
                 pointer % 190 + (pointer % 190 < 0x3F ? 0x40 : 0x41));
    CAPTURE(pointer);
    CHECK(decode("gb18030", bytes) == u8(cp));
    CHECK(decode("gbk", bytes) == u8(cp));
  }
  for (const auto &[pointer, cp] : readIndex("index-big5.txt")) {
    if (pointer == 1133 || pointer == 1135 || pointer == 1164 ||
        pointer == 1166)
      continue;
    const auto bytes =
        twoBytes(pointer / 157 + 0x81,
                 pointer % 157 + (pointer % 157 < 0x3F ? 0x40 : 0x62));
    CAPTURE(pointer);
    CHECK(decode("big5", bytes) == u8(cp));
  }
  for (const auto &[pointer, cp] : readIndex("index-euc-kr.txt")) {
    CAPTURE(pointer);
    CHECK(decode("euc-kr", twoBytes(pointer / 190 + 0x81,
                                    pointer % 190 + 0x41)) == u8(cp));
  }
  for (const auto &[pointer, cp] : readIndex("index-jis0208.txt")) {
    CAPTURE(pointer);
    const std::uint32_t lead = pointer / 188, trail = pointer % 188;
    const std::string   sjis = twoBytes(lead + (lead < 0x1F ? 0x81 : 0xC1),
                                        trail + (trail < 0x3F ? 0x40 : 0x41));
    // Shift_JIS reads the user-defined area before the index.
    if (pointer < 8836 || pointer > 10715)
      CHECK(decode("shift_jis", sjis) == u8(cp));
    if (pointer < 94 * 94) {
      CHECK(decode("euc-jp", twoBytes(pointer / 94 + 0xA1,
                                      pointer % 94 + 0xA1)) == u8(cp));
      CHECK(decode("iso-2022-jp", "\x1B$B" + twoBytes(pointer / 94 + 0x21,
                                                      pointer % 94 + 0x21)) ==
            u8(cp));
    }
  }
  for (const auto &[pointer, cp] : readIndex("index-jis0212.txt")) {
    CAPTURE(pointer);
    CHECK(decode("euc-jp", "\x8F" + twoBytes(pointer / 94 + 0xA1,
                                             pointer % 94 + 0xA1)) == u8(cp));
  }
}

TEST_CASE("every gb18030 range decodes and encodes at its ends") {
  const auto ranges    = readIndex("index-gb18030-ranges.txt");
  auto       fourBytes = [](std::uint32_t p) {
    std::string b;
    b.push_back(static_cast<char>(p / 12600 + 0x81));
    b.push_back(static_cast<char>(p % 12600 / 1260 + 0x30));
    b.push_back(static_cast<char>(p % 1260 / 10 + 0x81));
    b.push_back(static_cast<char>(p % 10 + 0x30));
    return b;
  };
  for (std::size_t i = 0; i < ranges.size(); ++i) {
    const auto [pointer, cp] = ranges[i];
    CAPTURE(pointer);
    if (pointer == 7457)
      continue;  // U+E7C7, handled apart
    CHECK(decode("gb18030", fourBytes(pointer)) == u8(cp));
    CHECK(encode("gb18030", u8(cp)) == fourBytes(pointer));
    if (i + 1 < ranges.size()) {
      // The last BMP range ends where four-byte pointers stop, at 39419.
      const auto lastPointer =
          pointer < 189000
              ? std::min<std::uint32_t>(ranges[i + 1].first - 1, 39419)
              : ranges[i + 1].first - 1;
      const auto lastCp = cp + (lastPointer - pointer);
      CHECK(decode("gb18030", fourBytes(lastPointer)) == u8(lastCp));
      if (lastCp != 0xE5E5)
        CHECK(encode("gb18030", u8(lastCp)) == fourBytes(lastPointer));
    }
  }
}

TEST_CASE("every character a decoder gives encodes back to bytes that decode "
          "to it") {
  for (const std::string_view id : multiByte) {
    CAPTURE(id);
    const bool iso     = id == "iso-2022-jp";
    auto       encoder = enc::makeEncoder(info(id));
    int        checked = 0;
    for (std::uint32_t lead = 0x80; lead <= 0xFF; ++lead)
      for (std::uint32_t trail = 0x21; trail <= 0xFE; ++trail) {
        if (iso && (lead < 0xA1 || trail < 0xA1))
          continue;
        // ISO-2022-JP: the same JIS X 0208 rows, in 7 bits.
        const std::string bytes =
            iso ? "\x1B$B" + twoBytes(lead - 0x80, trail - 0x80)
                : twoBytes(lead, trail);
        auto        decoder = enc::makeDecoder(info(id));
        std::string text;
        decoder->decode(bytes, text);
        decoder->flush(text);
        std::size_t    pos = 0;
        const char32_t cp  = telnetica::utf8::next(text, pos);
        if (text.empty() || pos != text.size() || cp == 0xFFFD || cp < 0x80)
          continue;
        std::string back;
        encoder->encode(text, back);
        CAPTURE(lead);
        CAPTURE(trail);
        if (back == "?") {
          // Big5's encoder leaves the HKSCS extensions out, and Shift_JIS's
          // the user-defined area.
          if (id == "big5")
            CHECK(lead < 0xA1);
          else
            CHECK((id == "shift_jis" && cp >= 0xE000 && cp <= 0xE757));
          continue;
        }
        auto        second = enc::makeDecoder(info(id));
        std::string again;
        second->decode(back, again);
        second->flush(again);
        CHECK(again == text);
        ++checked;
      }
    CHECK(checked > 6000);
  }
}

TEST_CASE("multi-byte encoders follow the standard's choices") {
  CHECK(encode("gbk", "中文 ok") == "\xD6\xD0\xCE\xC4 ok");
  CHECK(encode("gbk", "€") == "\x80");
  CHECK(encode("gb18030", "€") == "\xA2\xE3");
  CHECK(encode("gbk", u8(0x10000)) == "?");
  CHECK(encode("gb18030", u8(0x10000)) == "\x90\x30\x81\x30");
  CHECK(encode("gb18030", u8(0x1F600)) == "\x94\x39\xFC\x36");
  CHECK(encode("gb18030", u8(0xE7C7)) == "\x81\x35\xF4\x37");
  CHECK(encode("gb18030", u8(0xE5E5)) == "?");
  CHECK(encode("gb18030", u8(0xE78D)) == "\xA6\xD9");  // the 2005 table
  CHECK(encode("gbk", u8(0xE864)) == "\xFE\xA0");
  CHECK(encode("big5", "中文") == "\xA4\xA4\xA4\xE5");
  CHECK(encode("big5", "十卅═") == "\xA4\x51\xA4\xCA\xF9\xF9");  // last pointer
  CHECK(encode("big5", u8(0x27267)) == "?");  // HKSCS: decoded, not encoded
  CHECK(encode("shift_jis", "日本") == "\x93\xFA\x96\x7B");
  CHECK(encode("shift_jis", "¥‾ｱ\xC2\x80") == "\x5C\x7E\xB1\x80");
  CHECK(encode("shift_jis", u8(0x2212)) == "\x81\x7C");
  CHECK(encode("shift_jis", "ⅰ") == "\xFA\x40");  // not the NEC row
  CHECK(encode("shift_jis", u8(0xE000)) == "?");
  CHECK(encode("euc-jp", "日本ｱ¥") == "\xC6\xFC\xCB\xDC\x8E\xB1\x5C");
  CHECK(encode("euc-jp", "ⅰ") == "\xFC\xF1");
  CHECK(encode("euc-jp", "˘") == "?");  // JIS X 0212: decoded, not encoded
  CHECK(encode("euc-kr", "한국") == "\xC7\xD1\xB1\xB9");
  CHECK(encode("euc-kr", u8(0xAC02)) == "\x81\x41");
  for (const auto *id : multiByte) {
    CAPTURE(id);
    CHECK(encode(id, "say hi\x01~") == "say hi\x01~");
    if (std::string_view(id) != "gb18030")  // which has every code point
      CHECK(encode(id, "\xEF\xBF\xBD") == "?");
  }
}

TEST_CASE("ISO-2022-JP encodes with escapes and ends every call in ASCII") {
  CHECK(encode("iso-2022-jp", "a¥b日本c") == "a\x1B(J\\b\x1B$BF|K\\\x1B(Bc");
  CHECK(encode("iso-2022-jp", "日本") == "\x1B$BF|K\\\x1B(B");
  CHECK(encode("iso-2022-jp", "ｱ") == "\x1B$B%\"\x1B(B");  // full-width
  CHECK(encode("iso-2022-jp", "¥") == "\x1B(J\\\x1B(B");
  CHECK(encode("iso-2022-jp", "¥\\") == "\x1B(J\\\x1B(B\\");
  // What it cannot represent becomes '?', in ASCII.
  CHECK(encode("iso-2022-jp", "日😀") == "\x1B$BF|\x1B(B?");
  CHECK(encode("iso-2022-jp", "a\x1B"
                              "b") == "a?b");
  CHECK(encode("iso-2022-jp", "¥\x0E") == "\x1B(J\\?\x1B(B");
  CHECK(decode("iso-2022-jp", encode("iso-2022-jp", "a¥b日本ｱc‾")) ==
        "a¥b日本アc‾");
}

TEST_CASE("characters of the multi-byte encodings take the columns a "
          "terminal gives them") {
  CHECK(enc::charWidth(U'中') == 2);
  CHECK(enc::charWidth(U'한') == 2);
  CHECK(enc::charWidth(U'ア') == 2);
  CHECK(enc::charWidth(U'ｱ') == 1);  // half-width katakana
  CHECK(enc::charWidth(U'\U00027267') == 2);
  CHECK(enc::charWidth(U'\u3000') == 2);
}
