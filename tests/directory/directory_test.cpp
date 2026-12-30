#include <doctest/doctest.h>

#include <string>

#include "core/config/files.hpp"
#include "core/directory/directory.hpp"
#include "core/net/transport_kind.hpp"

using namespace telnetica;
using namespace telnetica::directory;

namespace {

  std::string fixture(const char *name) {
    const auto text = config::readFile(std::string(TELNETICA_SOURCE_DIR) +
                                       "/tests/data/directory/" + name);
    REQUIRE(text);
    return *text;
  }

  bool hasProblem(const Directory &d, std::size_t index,
                  std::string_view words) {
    for (const auto &p : d.problems)
      if (p.index == index && p.message.find(words) != std::string::npos)
        return true;
    return false;
  }

}  // namespace

TEST_CASE("a valid directory is read whole and sorted by name") {
  const auto d = parse(fixture("valid.json"));
  REQUIRE(d);
  CHECK(d->problems.empty());
  REQUIRE(d->muds.size() == 3);
  CHECK(d->muds[0].name == "Ashen Keep");
  CHECK(d->muds[1].name == "Minimal");
  CHECK(d->muds[2].name == "Valle de Niebla");

  const Entry &ashen = d->muds[0];
  CHECK(ashen.host == "ashen.example.net");
  CHECK(ashen.port == 4000);
  CHECK(ashen.tlsPort == 4443);
  CHECK(ashen.wssUrl == "wss://ashen.example.net/ws");
  CHECK(ashen.language == "en-GB");
  CHECK(ashen.encoding.empty());
  CHECK(ashen.tags == std::vector<std::string>{"horror", "pk"});

  const Entry &niebla = d->muds[2];
  CHECK(niebla.encoding == "iso-8859-1");
  CHECK(niebla.website == "https://niebla.example.org/");
  CHECK(niebla.description == "Un MUD de fantasía en español.");

  const Entry &minimal = d->muds[1];
  CHECK(minimal.host == "203.0.113.7");
  CHECK_FALSE(minimal.tlsPort);
  CHECK(minimal.tags.empty());
}

TEST_CASE("unusable entries are skipped and wrong fields dropped, each "
          "reported") {
  const auto d = parse(fixture("problems.json"));
  REQUIRE(d);
  REQUIRE(d->muds.size() == 1);
  const Entry &odd = d->muds[0];
  CHECK(odd.name == "Odd Fields");
  CHECK_FALSE(odd.tlsPort);
  CHECK(odd.wssUrl.empty());
  CHECK(odd.encoding.empty());
  CHECK(odd.language.empty());
  CHECK(odd.website.empty());
  CHECK(odd.description.empty());
  CHECK(odd.tags == std::vector<std::string>{"ok"});

  CHECK(hasProblem(*d, 0, "not an object"));
  CHECK(hasProblem(*d, 1, "name"));
  CHECK(hasProblem(*d, 2, "host"));
  CHECK(hasProblem(*d, 3, "port"));
  CHECK(hasProblem(*d, 4, "port"));
  CHECK(hasProblem(*d, 5, "host"));
  CHECK(hasProblem(*d, 6, "tls_port"));
  CHECK(hasProblem(*d, 6, "wss_url"));
  CHECK(hasProblem(*d, 6, "encoding"));
  CHECK(hasProblem(*d, 6, "language"));
  CHECK(hasProblem(*d, 6, "website"));
  CHECK(hasProblem(*d, 6, "description"));
  CHECK(hasProblem(*d, 6, "tags"));
  CHECK(hasProblem(*d, 7, "same name"));
  for (const auto &p : d->problems)
    if (p.index == 6)
      CHECK(p.name == "Odd Fields");
}

TEST_CASE("a document that is not a version 1 directory is refused") {
  CHECK(parse("").error() == DocumentError::NotJson);
  CHECK(parse("{\"schema\": 1, \"muds\": [").error() == DocumentError::NotJson);
  CHECK(parse("[]").error() == DocumentError::BadShape);
  CHECK(parse("{\"muds\": []}").error() == DocumentError::BadShape);
  CHECK(parse("{\"schema\": \"1\", \"muds\": []}").error() ==
        DocumentError::BadShape);
  CHECK(parse("{\"schema\": 1}").error() == DocumentError::BadShape);
  CHECK(parse("{\"schema\": 1, \"muds\": {}}").error() ==
        DocumentError::BadShape);
  CHECK(parse("{\"schema\": 0, \"muds\": []}").error() ==
        DocumentError::BadShape);
  CHECK(parse("{\"schema\": 2, \"muds\": []}").error() ==
        DocumentError::NewerSchema);
  const auto empty = parse("{\"schema\": 1, \"muds\": []}");
  REQUIRE(empty);
  CHECK(empty->muds.empty());
}

TEST_CASE("descriptions are plain text on one line, cut when too long") {
  const auto d = parse(R"({"schema": 1, "muds": [
    {"name": "A", "host": "a.example.org", "port": 4000,
     "description": "  Two\nlines\tand  spaces  "}]})");
  REQUIRE(d);
  REQUIRE(d->muds.size() == 1);
  CHECK(d->muds[0].description == "Two lines and spaces");

  const std::string long_(600, 'x');
  const auto        cut = parse(
      R"({"schema": 1, "muds": [{"name": "B", "host": "b.example.org",
      "port": 4000, "description": ")" +
      long_ + "\"}]}");
  REQUIRE(cut);
  CHECK(cut->muds[0].description.size() == 500);
  CHECK(hasProblem(*cut, 0, "description"));
}

TEST_CASE("encodings are matched by any registry name") {
  const auto d = parse(R"({"schema": 1, "muds": [
    {"name": "A", "host": "a.example.org", "port": 4000, "encoding": "Latin1"},
    {"name": "B", "host": "b.example.org", "port": 4000, "encoding": "UTF-8"}]})");
  REQUIRE(d);
  CHECK(d->muds[0].encoding == "iso-8859-1");
  CHECK(d->muds[1].encoding == "utf-8");
}

TEST_CASE("the search looks at name, tags, language and description") {
  Entry e{.name        = "Valle de Niebla",
          .host        = "niebla.example.org",
          .port        = 5000,
          .language    = "es",
          .description = "Un MUD de fantasía.",
          .tags        = {"roleplay", "PK"}};
  CHECK(matches(e, ""));
  CHECK(matches(e, "  "));
  CHECK(matches(e, "niebla"));
  CHECK(matches(e, "VALLE"));
  CHECK(matches(e, "fantasia"));
  CHECK(matches(e, "pk"));
  CHECK(matches(e, "es"));
  CHECK(matches(e, "valle roleplay"));
  CHECK_FALSE(matches(e, "valle horror"));
  CHECK_FALSE(matches(e, "example.org"));  // the host is not searched
}

TEST_CASE("Add picks the best connection the entry offers") {
  Entry e{.name = "Ashen Keep", .host = "ashen.example.net", .port = 4000};
  auto  mud = mudFor(e, "cp437");
  CHECK(mud.id.empty());
  CHECK(mud.name == "Ashen Keep");
  CHECK(mud.transport == TransportKind::Telnet);
  CHECK(mud.host == "ashen.example.net");
  CHECK(mud.port == 4000);
  CHECK(mud.encoding == "ibm437");

  e.tlsPort  = 4443;
  e.encoding = "iso-8859-1";
  mud        = mudFor(e, "utf-8");
  CHECK(mud.encoding == "iso-8859-1");
  if (tlsAvailable()) {
    CHECK(mud.transport == TransportKind::Tls);
    CHECK(mud.port == 4443);
  } else {
    CHECK(mud.transport == TransportKind::Telnet);
    CHECK(mud.port == 4000);
  }

  e.wssUrl = "wss://play.example.net:8443/ws";
  mud      = mudFor(e, "utf-8");
  if (tlsAvailable()) {
    CHECK(mud.transport == TransportKind::Wss);
    CHECK(mud.host == "play.example.net");
    CHECK(mud.port == 8443);
    CHECK(mud.path == "/ws");
  }

  e.wssUrl = "wss://play.example.net";
  mud      = mudFor(e, "utf-8");
  if (tlsAvailable()) {
    CHECK(mud.port == 443);
    CHECK(mud.path == "/");
  }

  e.description = "Gothic horror.";
  e.website     = "https://ashen.example.net/";
  CHECK(mudFor(e, "utf-8").notes ==
        "Gothic horror.\nhttps://ashen.example.net/");
}
