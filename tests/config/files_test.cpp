#include <doctest/doctest.h>

#include <filesystem>
#include <iterator>

#include "core/config/files.hpp"
#include "support/temp_dir.hpp"

namespace fs = std::filesystem;
using telnetica::config::readFile;
using telnetica::config::writeFileAtomic;

TEST_CASE("a written file reads back whole") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml", "x = 1\n"));
  CHECK(readFile(dir / "a.toml") == "x = 1\n");
}

TEST_CASE("writing replaces the old content and leaves no temporary file") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml", "old"));
  REQUIRE(writeFileAtomic(dir / "a.toml", "new"));
  CHECK(readFile(dir / "a.toml") == "new");
  CHECK(std::distance(fs::directory_iterator(dir.path()),
                      fs::directory_iterator()) == 1);
}

TEST_CASE("missing directories are created") {
  test_support::TempDir dir;
  const auto file = dir.path() / "muds" / "x.toml";
  REQUIRE(writeFileAtomic(file, "name = \"x\"\n"));
  CHECK(readFile(file) == "name = \"x\"\n");
}

TEST_CASE("a missing file reads as nothing") {
  test_support::TempDir dir;
  CHECK_FALSE(readFile(dir / "none.toml").has_value());
}

TEST_CASE("a failed write keeps the old file") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml", "old"));
  // The temporary file's name is taken by a directory, so the write fails.
  fs::create_directories(dir.path() / "a.toml.tmp" / "blocker");
  std::string error;
  CHECK_FALSE(writeFileAtomic(dir / "a.toml", "new", &error));
  CHECK_FALSE(error.empty());
  CHECK(readFile(dir / "a.toml") == "old");
}
