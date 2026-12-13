#include <doctest/doctest.h>

#include <filesystem>
#include <iterator>
#include <string>

#ifndef _WIN32
#include <unistd.h>
#endif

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

TEST_CASE("a leftover temporary name does not block a save") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml", "old"));
  fs::create_directories(dir.path() / "a.toml.tmp" / "blocker");
  REQUIRE(writeFileAtomic(dir / "a.toml", "new"));
  CHECK(readFile(dir / "a.toml") == "new");
}

TEST_CASE("a failed rename leaves no temporary file behind") {
  test_support::TempDir dir;
  // The target is a directory that is not empty, so the rename fails.
  fs::create_directories(dir.path() / "a.toml" / "blocker");
  std::string error;
  CHECK_FALSE(writeFileAtomic(dir / "a.toml", "new", &error));
  CHECK_FALSE(error.empty());
  CHECK(fs::is_directory(dir / "a.toml"));
  CHECK(std::distance(fs::directory_iterator(dir.path()),
                      fs::directory_iterator()) == 1);
}

#ifndef _WIN32

TEST_CASE("a failed write keeps the old file") {
  if (geteuid() == 0)
    return;  // root ignores directory permissions
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml", "old"));
  fs::permissions(dir.path(), fs::perms::owner_read | fs::perms::owner_exec);
  std::string error;
  const bool  written = writeFileAtomic(dir / "a.toml", "new", &error);
  fs::permissions(dir.path(), fs::perms::owner_all);
  CHECK_FALSE(written);
  CHECK_FALSE(error.empty());
  CHECK(readFile(dir / "a.toml") == "old");
  CHECK(std::distance(fs::directory_iterator(dir.path()),
                      fs::directory_iterator()) == 1);
}

TEST_CASE("replacing a file keeps its permissions") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml", "old"));
  const auto mode = fs::perms::owner_read | fs::perms::owner_write |
                    fs::perms::group_read;
  fs::permissions(dir / "a.toml", mode);
  REQUIRE(writeFileAtomic(dir / "a.toml", "new"));
  CHECK(readFile(dir / "a.toml") == "new");
  CHECK((fs::status(dir / "a.toml").permissions() & fs::perms::mask) == mode);
}

TEST_CASE("writing through a symlink replaces its target and keeps the link") {
  test_support::TempDir dir;
  fs::create_directories(dir.path() / "real");
  REQUIRE(writeFileAtomic(dir.path() / "real" / "a.toml", "old"));
  fs::create_symlink(fs::path("real") / "a.toml", dir / "a.toml");
  REQUIRE(writeFileAtomic(dir / "a.toml", "new"));
  CHECK(fs::is_symlink(fs::symlink_status(dir / "a.toml")));
  CHECK(readFile(dir.path() / "real" / "a.toml") == "new");
  CHECK(std::distance(fs::directory_iterator(dir.path()),
                      fs::directory_iterator()) == 2);
  CHECK(std::distance(fs::directory_iterator(dir.path() / "real"),
                      fs::directory_iterator()) == 1);
}

#endif
