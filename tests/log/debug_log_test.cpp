#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "core/config/files.hpp"
#include "core/log/debug_log.hpp"
#include "support/temp_dir.hpp"

namespace fs   = std::filesystem;
namespace dlog = telnetica::log;

namespace {

  class Capture final : public dlog::Sink {
  public:
    void write(std::string_view line) override {
      lines.emplace_back(line);
    }
    std::vector<std::string> lines;
  };

  std::chrono::system_clock::time_point at(int h, int m, int s) {
    using namespace std::chrono;
    return sys_days{year{2026} / 12 / 14} + hours{h} + minutes{m} + seconds{s};
  }

}  // namespace

TEST_CASE("a log line has the UTC time, the category and the message") {
  CHECK(dlog::formatLine(at(9, 5, 7), "session", "connected") ==
        "2026-12-14T09:05:07Z session: connected");
}

TEST_CASE("control characters never break a log line") {
  CHECK(dlog::formatLine(at(0, 0, 0), "x", "a\nb\x1b[0m") ==
        "2026-12-14T00:00:00Z x: a b [0m");
}

TEST_CASE("invisible and line-breaking characters are shown as U+FFFD") {
  const std::string bad = "\xEF\xBF\xBD";
  CHECK(dlog::formatLine(at(0, 0, 0), "x", "a\xC2\x85" "b") ==
        "2026-12-14T00:00:00Z x: a" + bad + "b");
  CHECK(dlog::formatLine(at(0, 0, 0), "x", "a\xE2\x80\xA8" "b\xE2\x80\xA9") ==
        "2026-12-14T00:00:00Z x: a" + bad + "b" + bad);
  for (const char *bidi :
       {"\xE2\x80\x8E", "\xE2\x80\x8F", "\xE2\x80\xAA", "\xE2\x80\xAE",
        "\xE2\x81\xA6", "\xE2\x81\xA9"}) {
    CAPTURE(bidi);
    CHECK(dlog::formatLine(at(0, 0, 0), "x", std::string("a") + bidi + "b") ==
          "2026-12-14T00:00:00Z x: a" + bad + "b");
  }
}

TEST_CASE("invalid UTF-8 in a log line becomes U+FFFD, valid text is kept") {
  const std::string bad = "\xEF\xBF\xBD";
  CHECK(dlog::formatLine(at(0, 0, 0), "x", "a\xFF" "b\xC3") ==
        "2026-12-14T00:00:00Z x: a" + bad + "b" + bad);
  CHECK(dlog::formatLine(at(0, 0, 0), "x", "\xC0\xAF\xED\xA0\x80") ==
        "2026-12-14T00:00:00Z x: " + bad + bad + bad + bad + bad);
  CHECK(dlog::formatLine(at(0, 0, 0), "x", "\xC3\xB1" "and\xC3\xBA \xF0\x9F\x90\x89") ==
        "2026-12-14T00:00:00Z x: \xC3\xB1" "and\xC3\xBA \xF0\x9F\x90\x89");
}

TEST_CASE("lines go to the sink, and nowhere without one") {
  dlog::setSink(nullptr);
  dlog::write("app", "lost");
  auto sink = std::make_shared<Capture>();
  dlog::setSink(sink);
  dlog::write("app", "started");
  dlog::setSink(nullptr);
  REQUIRE(sink->lines.size() == 1);
  CHECK(sink->lines[0].ends_with(" app: started"));
}

TEST_CASE("the log file rotates and keeps two old files") {
  test_support::TempDir dir;
  const auto            file = dir / "telnetica.log";
  {
    dlog::RotatingFile out(file, 100, 2);
    for (int i = 0; i < 20; ++i)
      out.write(std::string(30, static_cast<char>('a' + i)));
  }
  CHECK(fs::exists(file));
  CHECK(fs::exists(dir / "telnetica.1.log"));
  CHECK(fs::exists(dir / "telnetica.2.log"));
  CHECK_FALSE(fs::exists(dir / "telnetica.3.log"));
  CHECK(fs::file_size(file) <= 100);
}

TEST_CASE("an existing log file is appended to") {
  test_support::TempDir dir;
  const auto            file = dir / "telnetica.log";
  {
    dlog::RotatingFile(file).write("one");
  }
  {
    dlog::RotatingFile(file).write("two");
  }
  CHECK(telnetica::config::readFile(file) == "one\ntwo\n");
}

TEST_CASE("the first old file holds newer lines than the second") {
  test_support::TempDir dir;
  const auto            file = dir / "telnetica.log";
  {
    dlog::RotatingFile out(file, 100, 2);
    for (int i = 0; i < 20; ++i)
      out.write(std::string(30, static_cast<char>('a' + i)));
  }
  const auto newer = telnetica::config::readFile(dir / "telnetica.1.log");
  const auto older = telnetica::config::readFile(dir / "telnetica.2.log");
  const auto now   = telnetica::config::readFile(file);
  REQUIRE(newer);
  REQUIRE(older);
  REQUIRE(now);
  REQUIRE_FALSE(newer->empty());
  REQUIRE_FALSE(older->empty());
  REQUIRE_FALSE(now->empty());
  CHECK(older->back() == '\n');
  CHECK((*older)[0] < (*newer)[0]);
  CHECK(newer->rbegin()[1] < (*now)[0]);
  CHECK(now->rbegin()[1] == 't');
}

TEST_CASE("a log file that cannot be created is skipped") {
  test_support::TempDir dir;
  REQUIRE(telnetica::config::writeFileAtomic(dir / "plain", "x"));
  const auto file = dir / "plain" / "telnetica.log";
  dlog::RotatingFile out(file, 10, 2);
  for (int i = 0; i < 5; ++i)
    out.write(std::string(30, 'x'));
  CHECK_FALSE(fs::exists(file));
}

TEST_CASE("a line longer than the limit is written whole and the next write rotates") {
  test_support::TempDir dir;
  const auto            file = dir / "telnetica.log";
  const std::string     longLine(50, 'a');
  {
    dlog::RotatingFile out(file, 10, 2);
    out.write(longLine);
    CHECK(telnetica::config::readFile(file) == longLine + "\n");
    out.write("b");
  }
  CHECK(telnetica::config::readFile(dir / "telnetica.1.log") == longLine + "\n");
  CHECK(telnetica::config::readFile(file) == "b\n");
}

TEST_CASE("when the old files cannot be moved, the log keeps appending and loses nothing") {
  test_support::TempDir dir;
  const auto            file = dir / "telnetica.log";
  REQUIRE(telnetica::config::writeFileAtomic(dir / "telnetica.1.log", "old\n"));
  // A folder with something in it cannot be removed or replaced by a file.
  REQUIRE(telnetica::config::writeFileAtomic(dir / "telnetica.2.log" / "keep",
                                             "x"));
  std::string expected;
  {
    dlog::RotatingFile out(file, 100, 2);
    for (int i = 0; i < 10; ++i) {
      const std::string line(30, static_cast<char>('a' + i));
      out.write(line);
      expected += line + "\n";
    }
  }
  CHECK(telnetica::config::readFile(dir / "telnetica.1.log") == "old\n");
  CHECK(telnetica::config::readFile(file) == expected);
}

#ifndef _WIN32
TEST_CASE("the log file and the folders made for it are private") {
  test_support::TempDir dir;
  const auto            data  = dir / "data";
  const auto            file  = data / "telnetica.log";
  const auto            owner = fs::perms::owner_read | fs::perms::owner_write;
  {
    dlog::RotatingFile out(file, 100, 2);
    CHECK((fs::status(file).permissions() & fs::perms::mask) == owner);
    for (int i = 0; i < 10; ++i)
      out.write(std::string(30, 'x'));
  }
  CHECK((fs::status(data).permissions() & fs::perms::mask) ==
        fs::perms::owner_all);
  CHECK((fs::status(file).permissions() & fs::perms::mask) == owner);
  CHECK((fs::status(data / "telnetica.1.log").permissions() &
         fs::perms::mask) == owner);
  CHECK((fs::status(data / "telnetica.2.log").permissions() &
         fs::perms::mask) == owner);
}
#endif
