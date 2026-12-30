#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "core/encoding/encoding.hpp"
#include "docs-data/tables.hpp"

TEST_CASE("the encodings table has a row per supported encoding") {
  const std::string table = telnetica::docs::encodingsTable();
  CHECK(table.starts_with("| Encoding | Name | Also accepted |\n|---|---|---|\n"));
  for (const auto &e : telnetica::encoding::encodings())
    CHECK(table.find("| " + std::string(e.displayName) + " | `" + std::string(e.id) + "` |") !=
          std::string::npos);
}

TEST_CASE("the telnet table says what the client accepts") {
  const std::string table = telnetica::docs::telnetOptionsTable();
  CHECK(table.find("| 1 | [Echo](https://www.rfc-editor.org/rfc/rfc857) | Accepted from the server |") !=
        std::string::npos);
  CHECK(table.find("| 3 | [Suppress go-ahead](https://www.rfc-editor.org/rfc/rfc858) | Accepted both ways |") !=
        std::string::npos);
  CHECK(
      table.find(
          "| 31 | [Window size (NAWS)](https://www.rfc-editor.org/rfc/rfc1073) "
          "| Done by the client when asked |") != std::string::npos);
  CHECK(table.find(
            "| 25 | [End of record](https://www.rfc-editor.org/rfc/rfc885) | "
            "Accepted from the server |") != std::string::npos);
  CHECK(
      table.find("| 201 | [GMCP](https://tintin.mudhalla.net/protocols/gmcp/) "
                 "| Refused |") != std::string::npos);
}

TEST_CASE("markers are replaced and other text is kept") {
  const std::string page = "# Encodings\n\n<!-- generated:encodings -->\n\nEnd.\n";
  const std::string out  = telnetica::docs::expandGenerated(page);
  CHECK(out.starts_with("# Encodings\n\n| Encoding |"));
  CHECK(out.ends_with("|\n\nEnd.\n"));
  CHECK(telnetica::docs::expandGenerated("<!-- generated:nope -->") ==
        "<!-- generated:nope -->");
  CHECK(telnetica::docs::expandGenerated("<!-- generated:encodings") ==
        "<!-- generated:encodings");
}

TEST_CASE("the notices marker takes the notices file without its heading") {
  const std::filesystem::path file =
      std::filesystem::path(TELNETICA_SOURCE_DIR) / "tests/docs/notices-sample.md";
  CHECK(telnetica::docs::expandGenerated("<!-- generated:third-party-notices -->", file) ==
        "\nwxWidgets: licence text.");
  CHECK(telnetica::docs::expandGenerated("<!-- generated:third-party-notices -->") ==
        "<!-- generated:third-party-notices -->");
  CHECK(telnetica::docs::expandGenerated("<!-- generated:third-party-notices -->",
                                         file.parent_path() / "missing.md") ==
        "<!-- generated:third-party-notices -->");
}

TEST_CASE("the notices marker reads a file with Windows line ends") {
  const std::filesystem::path file =
      std::filesystem::temp_directory_path() / "telnetica-notices-crlf.md";
  {
    std::ofstream out(file, std::ios::binary);
    out << "# Notices\r\n\r\nwxWidgets: licence text.\r\n";
  }
  CHECK(telnetica::docs::expandGenerated("<!-- generated:third-party-notices -->", file) ==
        "\nwxWidgets: licence text.");
  std::filesystem::remove(file);
}
