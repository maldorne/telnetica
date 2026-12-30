#include <doctest/doctest.h>

#include <string>

#include "core/encoding/encoding.hpp"
#include "core/encoding/utf8.hpp"
#include "encoding/data_files.hpp"

namespace enc = telnetica::encoding;
using namespace encoding_test;

TEST_CASE("every single-byte encoding decodes as its public data file says") {
  for (const auto &entry : readManifest()) {
    if (entry.file == "-")
      continue;
    CAPTURE(entry.id);
    const auto *info = enc::findEncoding(entry.id);
    REQUIRE(info);
    if (info->kind != enc::Kind::SingleByte)
      continue;  // multi-byte: cjk_test.cpp
    const auto mapping = readMapping(entry.file);
    REQUIRE(mapping.size() >= 64);
    auto decoder = enc::makeDecoder(*info);
    for (int b = 0x80; b <= 0xFF; ++b) {
      std::string out;
      decoder->decode(std::string(1, static_cast<char>(b)), out);
      const auto  it = mapping.find(b);
      std::string expected;
      telnetica::utf8::append(expected,
                              it == mapping.end() ? U'\uFFFD' : it->second);
      CAPTURE(b);
      CHECK(out == expected);
    }
    std::string ascii;
    for (int b = 0; b < 0x80; ++b)
      ascii.push_back(static_cast<char>(b));
    std::string out;
    decoder->decode(ascii, out);
    CHECK(out == ascii);
  }
}

TEST_CASE("every defined byte survives a round trip") {
  for (const auto &info : enc::encodings()) {
    if (info.kind != enc::Kind::SingleByte && info.kind != enc::Kind::Ascii)
      continue;
    auto decoder = enc::makeDecoder(info);
    auto encoder = enc::makeEncoder(info);
    for (int b = 0; b <= 0xFF; ++b) {
      std::string text;
      decoder->decode(std::string(1, static_cast<char>(b)), text);
      if (text == "\xEF\xBF\xBD")
        continue;
      std::string back;
      encoder->encode(text, back);
      CAPTURE(info.id);
      CAPTURE(b);
      CHECK(back == std::string(1, static_cast<char>(b)));
    }
  }
}

TEST_CASE("encoders write the target encoding and replace what they cannot") {
  std::string out;
  enc::makeEncoder(*enc::findEncoding("iso-8859-1"))
      ->encode("\xC3\x91" "and\xC3\xBA \xE6\x97\xA5\xE6\x9C\xAC", out);
  CHECK(out == "\xD1" "and\xFA ??");

  out.clear();
  enc::makeEncoder(*enc::findEncoding("koi8-r"))
      ->encode("\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82", out);
  CHECK(out == "\xF0\xD2\xC9\xD7\xC5\xD4");

  out.clear();
  enc::makeEncoder(*enc::findEncoding("ascii"))->encode("a\xC3\xB1", out);
  CHECK(out == "a?");
}

TEST_CASE("ASCII rejects the upper half") {
  std::string out;
  enc::makeDecoder(*enc::findEncoding("ascii"))->decode("a\x80", out);
  CHECK(out == "a\xEF\xBF\xBD");
}
