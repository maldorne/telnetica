#include <doctest/doctest.h>

#include <filesystem>
#include <string>

#include "core/config/paths.hpp"

using telnetica::config::pathFromUtf8;
using telnetica::config::pathToUtf8;

TEST_CASE("paths turn into UTF-8 text and back") {
  const std::string             text = "Ñandú/日本/файл.toml";
  const std::filesystem::path   p    = pathFromUtf8(text);
  CHECK(pathToUtf8(p) == text);
  CHECK(pathToUtf8(p.filename()) == "файл.toml");
}

TEST_CASE("an empty path is empty text") {
  CHECK(pathToUtf8(std::filesystem::path()).empty());
  CHECK(pathFromUtf8("").empty());
}
