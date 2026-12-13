#include <doctest/doctest.h>

#include <string>

#include "core/encoding/encoding.hpp"
#include "core/encoding/utf8.hpp"

namespace enc = telnetica::encoding;

namespace {
  const std::string R = "\xEF\xBF\xBD";

  std::string decodeAll(std::string_view in) {
    auto        d = enc::makeDecoder(*enc::findEncoding("utf-8"));
    std::string out;
    d->decode(in, out);
    d->flush(out);
    return out;
  }
}  // namespace

TEST_CASE("valid UTF-8 passes through unchanged") {
  const std::string s = "Espa\xC3\xB1ol, \xD0\xA0\xD1\x83\xD1\x81, "
                        "\xE6\x97\xA5\xE6\x9C\xAC, \xF0\x9F\x98\x80";
  CHECK(decodeAll(s) == s);
}

TEST_CASE("invalid UTF-8 becomes U+FFFD per maximal subpart (WHATWG)") {
  CHECK(decodeAll("\xC0\x80") == R + R);
  CHECK(decodeAll("\xE0\x80\x80") == R + R + R);
  CHECK(decodeAll("\xED\xA0\x80") == R + R + R);
  CHECK(decodeAll("\xF4\x90\x80\x80") == R + R + R + R);
  CHECK(decodeAll("\xE2\x82" "A") == R + "A");
  CHECK(decodeAll("\xFF") == R);
  CHECK(decodeAll("ok\xE2\x82") == "ok" + R);
}

TEST_CASE("UTF-8 split at any byte decodes the same") {
  const std::string s = "\xC3\x91" "and\xC3\xBA \xD0\xA1\xD1\x8A "
                        "\xE6\x97\xA5 \xF0\x9F\x98\x80 \xE2\x82" "A end";
  const auto expected = decodeAll(s);
  for (std::size_t cut = 0; cut <= s.size(); ++cut) {
    auto        d = enc::makeDecoder(*enc::findEncoding("utf-8"));
    std::string out;
    d->decode(s.substr(0, cut), out);
    d->decode(s.substr(cut), out);
    d->flush(out);
    CAPTURE(cut);
    CHECK(out == expected);
  }
}

TEST_CASE("utf8::next reads code points and survives garbage") {
  const std::string s = "a\xC3\xB1\xF0\x9F\x98\x80\xFF";
  std::size_t       pos = 0;
  CHECK(telnetica::utf8::next(s, pos) == U'a');
  CHECK(telnetica::utf8::next(s, pos) == U'ñ');
  CHECK(telnetica::utf8::next(s, pos) == U'\U0001F600');
  CHECK(telnetica::utf8::next(s, pos) == U'\uFFFD');
  CHECK(pos == s.size());
}
