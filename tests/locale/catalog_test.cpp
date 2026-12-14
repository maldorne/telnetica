#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/config/files.hpp"

namespace fs = std::filesystem;

namespace {

  struct Entry {
    std::string              id;
    std::string              plural;
    std::vector<std::string> strs;
    bool                     fuzzy = false;
  };

  std::string quoted(std::string_view line) {
    const auto a = line.find('"');
    const auto b = line.rfind('"');
    return a == b ? std::string() : std::string(line.substr(a + 1, b - a - 1));
  }

  // The entries of a .po or .pot file, strings kept escaped as written.
  // Obsolete (#~) entries are skipped.
  std::vector<Entry> parsePo(std::string_view text) {
    std::vector<Entry> out;
    Entry              cur;
    bool               have   = false;
    bool               fuzzy  = false;
    std::string       *target = nullptr;
    const auto         flush  = [&] {
      if (have)
        out.push_back(cur);
      cur    = {};
      have   = false;
      target = nullptr;
    };
    std::size_t pos = 0;
    while (pos < text.size()) {
      auto end = text.find('\n', pos);
      if (end == std::string_view::npos)
        end = text.size();
      const std::string_view line = text.substr(pos, end - pos);
      pos                         = end + 1;
      if (line.starts_with("#,") && line.find("fuzzy") != std::string_view::npos) {
        fuzzy = true;
      } else if (line.starts_with("#")) {
        continue;
      } else if (line.starts_with("msgid_plural ")) {
        cur.plural = quoted(line);
        target     = &cur.plural;
      } else if (line.starts_with("msgid ")) {
        flush();
        cur.id    = quoted(line);
        cur.fuzzy = fuzzy;
        fuzzy     = false;
        have      = true;
        target    = &cur.id;
      } else if (line.starts_with("msgstr")) {
        cur.strs.push_back(quoted(line));
        target = &cur.strs.back();
      } else if (line.starts_with("\"") && target) {
        *target += quoted(line);
      }
    }
    flush();
    return out;
  }

  // The printf specifiers of a string as (argument position, specifier
  // without the position), sorted by position. Specifiers without an
  // explicit position ("%s") take 1, 2, 3... in order, so "%s:%u" and
  // "%2$u... %1$s" describe the same arguments.
  std::vector<std::pair<int, std::string>> specs(const std::string &s) {
    std::vector<std::pair<int, std::string>> out;
    int                                      next = 1;
    for (std::size_t i = 0; i < s.size(); ++i) {
      if (s[i] != '%')
        continue;
      if (i + 1 < s.size() && s[i + 1] == '%') {
        ++i;
        continue;
      }
      std::size_t j     = i + 1;
      int         index = 0;
      std::size_t k     = j;
      while (k < s.size() && std::isdigit(static_cast<unsigned char>(s[k])))
        ++k;
      if (k > j && k < s.size() && s[k] == '$') {
        index = std::stoi(s.substr(j, k - j));
        j     = k + 1;
      }
      std::size_t e = j;
      while (e < s.size() && std::string_view("-+ #0123456789.hlLqjzt'").find(s[e]) !=
                                 std::string_view::npos)
        ++e;
      const std::string spec = s.substr(j, e < s.size() ? e - j + 1 : e - j);
      out.emplace_back(index ? index : next, spec);
      ++next;
      i = e;
    }
    std::ranges::stable_sort(out, {}, &std::pair<int, std::string>::first);
    return out;
  }

  // Single '&' (a menu mnemonic); "&&" is a literal ampersand.
  int mnemonics(const std::string &s) {
    int n = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
      if (s[i] != '&')
        continue;
      if (i + 1 < s.size() && s[i + 1] == '&') {
        ++i;
        continue;
      }
      ++n;
    }
    return n;
  }

  std::vector<Entry> read(const char *name) {
    const auto text = telnetica::config::readFile(fs::path(TELNETICA_SOURCE_DIR) / "locale" / name);
    REQUIRE(text);
    return parsePo(*text);
  }

}  // namespace

TEST_CASE("every interface string has a Spanish translation") {
  std::map<std::string, Entry> spanish;
  for (auto &e : read("es.po"))
    spanish[e.id] = e;
  const auto all = read("telnetica.pot");
  CHECK(all.size() > 50);
  for (const auto &e : all) {
    if (e.id.empty())
      continue;  // the header
    CAPTURE(e.id);
    const auto it = spanish.find(e.id);
    REQUIRE(it != spanish.end());
    CHECK_FALSE(it->second.fuzzy);
    REQUIRE_FALSE(it->second.strs.empty());
    CHECK(it->second.plural == e.plural);
    for (std::size_t n = 0; n < it->second.strs.size(); ++n) {
      const auto &str = it->second.strs[n];
      CAPTURE(str);
      CHECK_FALSE(str.empty());
      // The plural forms check against the plural msgid, the rest against
      // the msgid; both carry the same specifiers.
      const auto &source = (n > 0 && !e.plural.empty()) ? e.plural : e.id;
      CHECK(specs(str) == specs(source));
    }
  }
}

TEST_CASE("menu accelerators survive translation") {
  for (const auto &e : read("es.po")) {
    if (e.id.empty())
      continue;
    const auto tab = e.id.find("\\t");
    CAPTURE(e.id);
    for (const auto &str : e.strs) {
      CAPTURE(str);
      if (tab == std::string::npos)
        CHECK(str.find("\\t") == std::string::npos);
      else
        CHECK(str.ends_with(e.id.substr(tab)));
    }
  }
}

TEST_CASE("menu mnemonics survive translation") {
  for (const auto &e : read("es.po")) {
    if (e.id.empty())
      continue;
    CAPTURE(e.id);
    const int expected = mnemonics(e.id);
    for (const auto &str : e.strs) {
      CAPTURE(str);
      CHECK(mnemonics(str) == expected);
      const auto amp = str.find('&');
      if (expected == 1 && amp != std::string::npos)
        CHECK((amp + 1 < str.size() && str[amp + 1] != ' '));
    }
  }
}
