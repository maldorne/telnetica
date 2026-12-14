#include <doctest/doctest.h>

#include <filesystem>
#include <iterator>
#include <string>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "core/config/files.hpp"
#include "support/temp_dir.hpp"

namespace fs = std::filesystem;
using telnetica::config::ensureFile;
using telnetica::config::FileAccess;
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

TEST_CASE("a private file is created for the owner only") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "p.txt", "x", nullptr, FileAccess::Private));
  CHECK((fs::status(dir / "p.txt").permissions() & fs::perms::mask) ==
        (fs::perms::owner_read | fs::perms::owner_write));
}

TEST_CASE("missing directories for a private file are created for the owner only") {
  test_support::TempDir dir;
  const auto            sub = dir.path() / "history";
  REQUIRE(writeFileAtomic(sub / "a" / "p.txt", "x", nullptr,
                          FileAccess::Private));
  CHECK((fs::status(sub).permissions() & fs::perms::mask) ==
        fs::perms::owner_all);
  CHECK((fs::status(sub / "a").permissions() & fs::perms::mask) ==
        fs::perms::owner_all);
}

TEST_CASE("an existing file written as private becomes private") {
#ifndef _WIN32
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.txt", "old"));
  fs::permissions(dir / "a.txt", fs::perms::owner_read | fs::perms::owner_write |
                                     fs::perms::group_read |
                                     fs::perms::others_read);
  REQUIRE(writeFileAtomic(dir / "a.txt", "new", nullptr, FileAccess::Private));
  CHECK(readFile(dir / "a.txt") == "new");
  CHECK((fs::status(dir / "a.txt").permissions() & fs::perms::mask) ==
        (fs::perms::owner_read | fs::perms::owner_write));
#endif
}

TEST_CASE("an existing file written as shared keeps its permissions") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.txt", "old"));
  const auto mode = fs::perms::owner_read | fs::perms::owner_write |
                    fs::perms::group_read | fs::perms::others_read;
  fs::permissions(dir / "a.txt", mode);
  REQUIRE(writeFileAtomic(dir / "a.txt", "new", nullptr, FileAccess::Shared));
  CHECK((fs::status(dir / "a.txt").permissions() & fs::perms::mask) == mode);
}

TEST_CASE("a file written as shared still follows the umask") {
  test_support::TempDir dir;
  const mode_t          mask = ::umask(022);
  const bool            ok   = writeFileAtomic(dir / "s.txt", "x");
  ::umask(mask);
  REQUIRE(ok);
  CHECK((fs::status(dir / "s.txt").permissions() & fs::perms::mask) ==
        (fs::perms::owner_read | fs::perms::owner_write |
         fs::perms::group_read | fs::perms::others_read));
}

TEST_CASE("ensureFile creates a missing private file and leaves an existing one alone") {
  test_support::TempDir dir;
  const auto            file = dir.path() / "logs" / "t.log";
  REQUIRE(ensureFile(file, FileAccess::Private));
  CHECK(readFile(file) == "");
  CHECK((fs::status(file).permissions() & fs::perms::mask) ==
        (fs::perms::owner_read | fs::perms::owner_write));
  CHECK((fs::status(file.parent_path()).permissions() & fs::perms::mask) ==
        fs::perms::owner_all);
  REQUIRE(writeFileAtomic(file, "kept"));
  REQUIRE(ensureFile(file, FileAccess::Private));
  CHECK(readFile(file) == "kept");
}

TEST_CASE("ensureFile tightens an existing private file to 0600") {
  test_support::TempDir dir;
  const auto            file = dir.path() / "t.log";
  REQUIRE(writeFileAtomic(file, "kept"));
  fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write |
                            fs::perms::group_read | fs::perms::others_read);
  REQUIRE(ensureFile(file, FileAccess::Private));
  CHECK((fs::status(file).permissions() & fs::perms::mask) ==
        (fs::perms::owner_read | fs::perms::owner_write));
  CHECK(readFile(file) == "kept");
}

TEST_CASE("ensureFile refuses a private file that is a symlink") {
  test_support::TempDir dir;
  const auto            target = dir.path() / "elsewhere.txt";
  const auto            link   = dir.path() / "t.log";
  REQUIRE(writeFileAtomic(target, "secret"));
  fs::permissions(target, fs::perms::owner_read | fs::perms::owner_write |
                              fs::perms::group_read);
  fs::create_symlink(target, link);
  std::string error;
  CHECK_FALSE(ensureFile(link, FileAccess::Private, &error));
  CHECK_FALSE(error.empty());
  CHECK((fs::status(target).permissions() & fs::perms::mask) ==
        (fs::perms::owner_read | fs::perms::owner_write |
         fs::perms::group_read));
}

#endif
