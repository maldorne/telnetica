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
