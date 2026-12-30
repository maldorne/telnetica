// The generated single-byte tables checked byte by byte, and the
// multi-byte decoders sequence by sequence, against the system's iconv, an
// implementation written from other sources. Unix only: Windows has no
// iconv. CI runs it on glibc (Linux); the owner's Mac on Apple's libiconv.
#if !defined(_WIN32)

#include <doctest/doctest.h>

#include <iconv.h>

#include <cctype>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/encoding/encoding.hpp"
#include "core/encoding/utf8.hpp"

namespace enc = telnetica::encoding;

namespace {
  // Names iconv may know an encoding by; glibc and GNU libiconv differ for
  // a few.
  std::vector<std::string> iconvNames(std::string_view id) {
    if (id == "macintosh")
      return {"MACINTOSH", "MAC"};
    if (id == "x-mac-cyrillic")
      return {"MAC-CYRILLIC", "MACCYRILLIC"};
    if (id.starts_with("ibm"))
      return {"CP" + std::string(id.substr(3)), "IBM" + std::string(id.substr(3))};
    if (id == "windows-874")
      return {"CP874", "WINDOWS-874"};
    std::string upper(id);
    for (char &c : upper)
      c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return {upper};
  }

  iconv_t openIconv(std::string_view id) {
    for (const auto &name : iconvNames(id)) {
      const iconv_t cd = iconv_open("UTF-8", name.c_str());
      if (cd != reinterpret_cast<iconv_t>(-1))
        return cd;
    }
    return reinterpret_cast<iconv_t>(-1);
  }

  // The UTF-8 iconv gives for one byte, or nullopt when it rejects it.
  std::optional<std::string> viaIconv(iconv_t cd, unsigned char byte) {
    char   in[1] = {static_cast<char>(byte)};
    char   out[16];
    char  *inp = in, *outp = out;
    size_t inLeft = 1, outLeft = sizeof out;
    iconv(cd, nullptr, nullptr, nullptr, nullptr);
    if (iconv(cd, &inp, &inLeft, &outp, &outLeft) == static_cast<size_t>(-1))
      return std::nullopt;
    // glibc's CP1255 and CP1258 hold a letter back in case a combining
    // mark follows; flushing writes it out.
    if (iconv(cd, nullptr, nullptr, &outp, &outLeft) == static_cast<size_t>(-1))
      return std::nullopt;
    return std::string(out, outp);
  }

  std::string viaTelnetica(const enc::EncodingInfo &info, unsigned char byte) {
    auto        decoder = enc::makeDecoder(info);
    std::string out;
    decoder->decode(std::string_view(reinterpret_cast<const char *>(&byte), 1), out);
    decoder->flush(out);
    return out;
  }

  bool isC1(std::string_view utf8) {
    if (utf8.empty())
      return false;
    std::size_t    pos = 0;
    const char32_t cp  = telnetica::utf8::next(utf8, pos);
    return pos == utf8.size() && cp >= 0x80 && cp <= 0x9F;
  }

  // Bytes where the published table Telnetica follows (WHATWG, in
  // data/encodings) and the system's iconv disagree, each checked against
  // the data file by hand.
  const std::set<std::pair<std::string_view, int>> knownDifferences = {
      // WHATWG keeps 0x00-0x7F ASCII, DEL included; libiconv's Mac tables
      // leave 0x7F out.
      {"macintosh", 0x7F},
      {"x-mac-cyrillic", 0x7F},
      // glibc keeps Apple's tables from before the 1998 euro update:
      // U+0394 for U+2206 and another code point for the Apple logo
      // (U+F8FF) in Mac Roman, U+00A4 for the euro in Mac Cyrillic.
      {"macintosh", 0xC6},
      {"macintosh", 0xF0},
      {"x-mac-cyrillic", 0xFF},
      // WHATWG KOI8-U (the KOI8-RU letters): U+045E and U+040E; RFC 2319
      // and iconv: box drawing U+255D and U+256C.
      {"koi8-u", 0xAE},
      {"koi8-u", 0xBE},
      // WHATWG: U+05BA; Microsoft's table and iconv leave it undefined.
      {"windows-1255", 0xCA},
      // WHATWG leaves these undefined; iconv follows IBM's CP874 extension
      // (U+0E49-U+0E4C, U+00A2, U+00AC, U+00A6, U+00A0).
      {"windows-874", 0xDB},
      {"windows-874", 0xDC},
      {"windows-874", 0xDD},
      {"windows-874", 0xDE},
      {"windows-874", 0xFC},
      {"windows-874", 0xFD},
      {"windows-874", 0xFE},
      {"windows-874", 0xFF},
  };
}  // namespace

TEST_CASE("single-byte tables agree with the system's iconv") {
  int compared = 0;
  for (const auto &info : enc::encodings()) {
    if (info.kind != enc::Kind::SingleByte)
      continue;
    const iconv_t cd = openIconv(info.id);
    if (cd == reinterpret_cast<iconv_t>(-1)) {
      MESSAGE("iconv here does not know " << info.id << "; skipped");
      continue;
    }
    ++compared;
    for (int b = 0; b < 256; ++b) {
      const auto theirs = viaIconv(cd, static_cast<unsigned char>(b));
      const auto ours   = viaTelnetica(info, static_cast<unsigned char>(b));
      if (theirs == ours)
        continue;
      // iconv rejects a byte the table leaves undefined (U+FFFD) or maps
      // to its C1 control, as the WHATWG tables do.
      if (!theirs && (ours == "\xEF\xBF\xBD" || isC1(ours)))
        continue;
      if (knownDifferences.contains({info.id, b}))
        continue;
      CAPTURE(info.id);
      CAPTURE(b);
      CHECK(ours == theirs.value_or("(rejected)"));
    }
    iconv_close(cd);
  }
  // Almost every encoding must have been compared, or the check means
  // nothing.
  CHECK(compared >= 30);
}

namespace {

  // The iconv names closest to each WHATWG multi-byte encoding: WHATWG's
  // EUC-KR is Microsoft's code page 949 and its Shift_JIS code page 932.
  const char *cjkIconvName(std::string_view id) {
    if (id == "gbk")
      return "GBK";
    if (id == "gb18030")
      return "GB18030";
    if (id == "big5")
      return "BIG5-HKSCS";
    if (id == "shift_jis")
      return "CP932";
    if (id == "euc-jp")
      return "EUC-JP";
    if (id == "iso-2022-jp")
      return "ISO-2022-JP";
    return "CP949";  // euc-kr
  }

  std::string bytesOf(std::initializer_list<std::uint32_t> values) {
    std::string out;
    for (const auto v : values)
      out.push_back(static_cast<char>(v));
    return out;
  }

  // Every two-byte sequence, the lone upper-half bytes, and what else the
  // encoding has: EUC-JP's three-byte JIS X 0212, gb18030's four-byte
  // sequences (all of the BMP ones, a sample of the others).
  std::vector<std::string> cjkSamples(std::string_view id) {
    std::vector<std::string> out;
    if (id == "iso-2022-jp") {
      for (std::uint32_t a = 0x21; a <= 0x7E; ++a)
        for (std::uint32_t b = 0x21; b <= 0x7E; ++b)
          out.push_back("\x1B$B" + bytesOf({a, b}) + "\x1B(B");
      return out;
    }
    for (std::uint32_t a = 0x80; a <= 0xFF; ++a) {
      out.push_back(bytesOf({a}));
      for (std::uint32_t b = 0x40; b <= 0xFE; ++b)
        out.push_back(bytesOf({a, b}));
    }
    if (id == "euc-jp")
      for (std::uint32_t a = 0xA1; a <= 0xFE; ++a)
        for (std::uint32_t b = 0xA1; b <= 0xFE; ++b)
          out.push_back(bytesOf({0x8F, a, b}));
    if (id == "gb18030") {
      auto four = [&](std::uint32_t p) {
        out.push_back(bytesOf({p / 12600 + 0x81, p % 12600 / 1260 + 0x30,
                               p % 1260 / 10 + 0x81, p % 10 + 0x30}));
      };
      for (std::uint32_t p = 0; p <= 39419; ++p)
        four(p);
      for (std::uint32_t p = 189000; p <= 1237575; p += 997)
        four(p);
    }
    return out;
  }

  std::optional<std::string> viaIconv(iconv_t cd, const std::string &bytes) {
    std::string in = bytes;
    char        out[64];
    char       *inp = in.data(), *outp = out;
    size_t      inLeft = in.size(), outLeft = sizeof out;
    iconv(cd, nullptr, nullptr, nullptr, nullptr);
    if (iconv(cd, &inp, &inLeft, &outp, &outLeft) == static_cast<size_t>(-1) ||
        iconv(cd, nullptr, nullptr, &outp, &outLeft) == static_cast<size_t>(-1))
      return std::nullopt;
    return std::string(out, outp);
  }

  std::vector<char32_t> codePoints(std::string_view utf8) {
    std::vector<char32_t> out;
    for (std::size_t pos = 0; pos < utf8.size();)
      out.push_back(telnetica::utf8::next(utf8, pos));
    return out;
  }

  bool isPrivateUse(char32_t cp) {
    return cp >= 0xE000 && cp <= 0xF8FF;
  }

  // Characters WHATWG and iconv map differently, as (WHATWG, iconv). Each
  // checked against the index file by hand.
  const std::set<std::pair<char32_t, char32_t>> knownCjkPairs = {
      // JIS X 0208 (EUC-JP, ISO-2022-JP): WHATWG follows Microsoft's
      // mapping, iconv the JIS one; Apple's libiconv also U+2014 for the
      // dash, and ASCII for JIS X 0212's tilde.
      {0x2015, 0x2014},
      {0xFF5E, 0x301C},
      {0x2225, 0x2016},
      {0xFF0D, 0x2212},
      {0xFFE0, 0x00A2},
      {0xFFE1, 0x00A3},
      {0xFFE2, 0x00AC},
      {0xFF5E, 0x007E},
      // Big5 symbols where vendors disagree.
      {0x2027, 0x2022},
      {0xFE51, 0xFF64},
      {0x00AF, 0x203E},
      {0xFF5E, 0x223C},
      {0x2295, 0x2641},
      {0x2299, 0x2609},
      {0x2215, 0xFF0F},
      {0xFE68, 0xFF3C},
      {0xFFE5, 0x00A5},
      {0xFFE0, 0x00A2},
      {0xFFE1, 0x00A3},
      // Apple's Big5: Hangzhou numerals, a control picture and the ETEN
      // row C6 as kana.
      {0x5341, 0x3038},
      {0x5345, 0x303A},
      {0x2421, 0x2420},
      {0x5EF4, 0x306B},
      {0x65E0, 0x306F},
      {0x7676, 0x3071},
      {0x96B6, 0x3073},
      {0x3003, 0x307A},
      {0x4EDD, 0x307B},
      // Apple's GB18030 is the 2000 edition: 0xA8 0xBC was U+E7C7 then.
      {0xE7C7, 0x1E3F},
  };

  // Whether iconv may reject a sequence WHATWG decodes to `ours`.
  bool iconvMayReject(std::string_view id, const std::string &bytes,
                      char32_t ours) {
    // User-defined areas and noncharacters.
    if (isPrivateUse(ours) || ours == 0xFFFE || ours == 0xFFFF)
      return true;
    // A lone 0x80: the euro sign in GBK, U+0080 in Shift_JIS.
    if (bytes.size() == 1)
      return true;
    const bool          iso = id == "iso-2022-jp";
    const std::uint32_t lead =
        static_cast<unsigned char>(bytes[iso ? 3 : 0]) | (iso ? 0x80 : 0);
    // NEC row 13 and the IBM extensions, which only WHATWG adds to EUC-JP
    // and ISO-2022-JP.
    if ((iso || id == "euc-jp") && (lead == 0xAD || lead >= 0xF9))
      return true;
    // glibc's GBK predates the characters GB18030 added in GBK's own code
    // space (symbol rows and 0xFE).
    if (id == "gbk" &&
        std::string_view("\xA2\xA3\xA6\xA8\xA9\xFE")
                .find(static_cast<char>(lead)) != std::string_view::npos)
      return true;
    // Apple's GB18030 stops at the BMP.
    if (id == "gb18030" && bytes.size() == 4 && lead >= 0x90)
      return true;
    // glibc's Big5-HKSCS lacks some HKSCS, symbol and ETEN characters;
    // the core of Big5, 0xA4 to 0xF9 without row 0xC6, must agree.
    if (id == "big5" && (lead < 0xA4 || lead == 0xC6 || lead >= 0xFA))
      return true;
    return false;
  }

}  // namespace

TEST_CASE("multi-byte decoders agree with the system's iconv") {
  int encodingsCompared = 0;
  for (const auto &info : enc::encodings()) {
    if (info.kind == enc::Kind::Utf8 || info.kind == enc::Kind::Ascii ||
        info.kind == enc::Kind::SingleByte)
      continue;
    const iconv_t cd = iconv_open("UTF-8", cjkIconvName(info.id));
    if (cd == reinterpret_cast<iconv_t>(-1)) {
      MESSAGE("iconv here does not know " << info.id << "; skipped");
      continue;
    }
    ++encodingsCompared;
    int compared = 0, agreed = 0;
    for (const auto &bytes : cjkSamples(info.id)) {
      auto        decoder = enc::makeDecoder(info);
      std::string text;
      decoder->decode(bytes, text);
      decoder->flush(text);
      // Only what WHATWG decodes to one character: its errors and the
      // bytes it reads again after them are its own rules.
      const auto ours = codePoints(text);
      if (ours.size() != 1 || ours[0] == 0xFFFD || ours[0] < 0x80)
        continue;
      ++compared;
      const auto theirs = viaIconv(cd, bytes);
      if (theirs && *theirs == text) {
        ++agreed;
        continue;
      }
      if (!theirs && iconvMayReject(info.id, bytes, ours[0]))
        continue;
      if (theirs) {
        const auto cps = codePoints(*theirs);
        // Older editions mapped these to Private Use.
        if (cps.size() == 1 &&
            (isPrivateUse(cps[0]) || knownCjkPairs.contains({ours[0], cps[0]})))
          continue;
      }
      CAPTURE(info.id);
      CAPTURE(bytes);
      CHECK(text == theirs.value_or("(rejected)"));
    }
    CAPTURE(info.id);
    CHECK(compared > 7000);
    CHECK(agreed * 100 > compared * 85);
    iconv_close(cd);
  }
  CHECK(encodingsCompared >= 6);
}

#endif
