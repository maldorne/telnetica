// The generated single-byte tables checked byte by byte against the
// system's iconv, an implementation written from other sources. Unix only:
// Windows has no iconv.
#if !defined(_WIN32)

#include <doctest/doctest.h>

#include <iconv.h>

#include <cctype>
#include <optional>
#include <set>
#include <string>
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


#endif
