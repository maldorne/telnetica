#include <doctest/doctest.h>

#include <set>
#include <string>

#include "core/encoding/encoding.hpp"

namespace enc = telnetica::encoding;

TEST_CASE("encodings are found by id or alias, ignoring case") {
  REQUIRE(enc::findEncoding("ISO-8859-1"));
  CHECK(enc::findEncoding("ISO-8859-1")->id == "iso-8859-1");
  CHECK(enc::findEncoding("latin1")->id == "iso-8859-1");
  CHECK(enc::findEncoding("CP1251")->id == "windows-1251");
  CHECK(enc::findEncoding("utf8")->id == "utf-8");
  CHECK(enc::findEncoding("klingon") == nullptr);
  CHECK(enc::findEncoding("") == nullptr);
}

TEST_CASE("the registry is well formed") {
  CHECK(enc::encodings().size() == 36);
  CHECK(enc::encodings()[0].id == "utf-8");
  std::set<std::string> names;
  for (const auto &info : enc::encodings()) {
    CAPTURE(info.id);
    CHECK_FALSE(info.displayName.empty());
    CHECK(names.insert(std::string(info.id)).second);
    std::size_t start = 0;
    const auto  aliases = info.aliases;
    while (start <= aliases.size() && !aliases.empty()) {
      const auto comma = aliases.find(',', start);
      const auto alias = aliases.substr(
          start, comma == std::string_view::npos ? std::string_view::npos
                                                 : comma - start);
      CHECK(names.insert(std::string(alias)).second);
      if (comma == std::string_view::npos)
        break;
      start = comma + 1;
    }
    if (info.kind == enc::Kind::SingleByte)
      CHECK(info.table != nullptr);
  }
}
