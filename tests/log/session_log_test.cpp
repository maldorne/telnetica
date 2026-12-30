#include <filesystem>
#include <string>

#include <doctest/doctest.h>

#include "core/config/files.hpp"
#include "core/log/session_log.hpp"
#include "core/text/ansi.hpp"
#include "core/text/line_builder.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica;
using telnetica::log::SessionLog;

namespace {

  StyledLine plain(std::string text, std::uint8_t flags = 0) {
    StyledLine line;
    line.runs.push_back(
        {0, static_cast<std::uint32_t>(text.size()), Style{},
         flags & StyledLine::System ? RunSource::System : RunSource::Server});
    line.text  = std::move(text);
    line.flags = flags;
    return line;
  }

  std::string contents(const std::filesystem::path &file) {
    return config::readFile(file).value_or("<missing>");
  }

}  // namespace

TEST_CASE("file names lose the characters some system forbids") {
  CHECK(log::safeFileName("Maldorne") == "Maldorne");
  CHECK(log::safeFileName("a/b\\c:d*e?f\"g<h>i|j") == "a_b_c_d_e_f_g_h_i_j");
  CHECK(log::safeFileName("tab\there\x01") == "tab_here_");
  CHECK(log::safeFileName("  .hidden. ") == "hidden");
  CHECK(log::safeFileName("Ñandú del Río") == "Ñandú del Río");
  CHECK(log::safeFileName("") == "session");
  CHECK(log::safeFileName(" ... ") == "session");
  CHECK(log::safeFileName("mud.example.org") == "mud.example.org");
}

TEST_CASE("long file names are cut on a character boundary") {
  std::string name;
  for (int i = 0; i < 60; ++i)
    name += "é";  // two bytes each
  const auto safe = log::safeFileName(name);
  CHECK(safe.size() == 80);
  std::string a(79, 'a');
  CHECK(log::safeFileName(a + "é") == a);
}

TEST_CASE("a session log is named after the MUD and the time it started") {
  std::tm t{};
  t.tm_year = 2026 - 1900;
  t.tm_mon  = 11;
  t.tm_mday = 3;
  t.tm_hour = 9;
  t.tm_min  = 5;
  t.tm_sec  = 7;
  CHECK(log::sessionLogName("Maldorne", t) == "Maldorne 2026-12-03 090507.txt");
  CHECK(log::sessionLogName("mud:4000", t) == "mud_4000 2026-12-03 090507.txt");
}

TEST_CASE("log text is the plain text of a line") {
  CHECK(log::logText(plain("You see a lamp.")) == "You see a lamp.\n");
  CHECK(log::logText(plain("")) == "\n");
  CHECK(log::logText(plain("Connected.", StyledLine::System)) ==
        "Connected.\n");
}

TEST_CASE("log text has no colour codes") {
  LineBuilder lines;
  AnsiParser  ansi;
  ansi.feed("\x1b[1;31mred\x1b[0m and \x1b[38;2;1;2;3mtrue\x1b[0m\r\n", lines);
  const auto done = lines.takeLines();
  REQUIRE(done.size() == 1);
  CHECK(log::logText(done[0]) == "red and true\n");
}

TEST_CASE("a sent command is written after the prompt with a '> ' prefix") {
  LineBuilder lines;
  AnsiParser  ansi;
  ansi.feed("HP 100/100 > ", lines);
  lines.endPrompt();
  lines.echo("look");
  lines.echo("");
  const auto done = lines.takeLines();
  REQUIRE(done.size() == 2);
  CHECK(log::logText(done[0]) == "HP 100/100 >\n> look\n");
  CHECK(log::logText(done[1]) == ">\n");
}

TEST_CASE("a session log writes nothing until it is flushed") {
  test_support::TempDir dir;
  const auto            file = dir / "logs" / "a.txt";
  SessionLog            log;
  REQUIRE(log.open(file));
  CHECK(log.isOpen());
  CHECK(log.file() == file);
  log.append(plain("one"));
  log.append(plain("two"));
  CHECK(contents(file).empty());
  CHECK(log.flush());
  CHECK(contents(file) == "one\ntwo\n");
  log.append(plain("three"));
  CHECK(log.close());
  CHECK_FALSE(log.isOpen());
  CHECK(contents(file) == "one\ntwo\nthree\n");
}

TEST_CASE("a partial line is written only once it is complete") {
  test_support::TempDir dir;
  const auto            file = dir / "a.txt";
  SessionLog            log;
  REQUIRE(log.open(file));
  log.setPartial(plain("Name: "));
  log.flush();
  CHECK(contents(file).empty());
  log.append(plain("Name: Bob"));  // the session sends it whole
  log.setPartial(plain("HP > "));
  log.commitPartial();  // a system line came after it
  log.append(plain("Disconnected.", StyledLine::System));
  log.setPartial(plain("left out"));
  log.close();
  CHECK(contents(file) == "Name: Bob\nHP > \nDisconnected.\n");
}

TEST_CASE("an empty partial line removes the one kept") {
  test_support::TempDir dir;
  SessionLog            log;
  REQUIRE(log.open(dir / "a.txt"));
  log.setPartial(plain("x"));
  log.setPartial(StyledLine{});
  log.commitPartial();
  log.close();
  CHECK(contents(dir / "a.txt").empty());
}

TEST_CASE("a password is never written") {
  // The session never echoes a password, so no line carries it: only the
  // prompt reaches the log.
  LineBuilder lines;
  AnsiParser  ansi;
  ansi.feed("Password: ", lines);
  lines.endPrompt();
  ansi.feed("\r\nWelcome.\r\n", lines);
  test_support::TempDir dir;
  SessionLog            log;
  REQUIRE(log.open(dir / "a.txt"));
  for (const auto &line : lines.takeLines())
    log.append(line);
  log.close();
  CHECK(contents(dir / "a.txt") == "Password: \nWelcome.\n");
}

TEST_CASE("an existing log is appended to") {
  test_support::TempDir dir;
  REQUIRE(config::writeFileAtomic(dir / "a.txt", "before\n"));
  SessionLog log;
  REQUIRE(log.open(dir / "a.txt"));
  log.append(plain("after"));
  log.close();
  CHECK(contents(dir / "a.txt") == "before\nafter\n");
}

TEST_CASE("a log that cannot be opened says why") {
  test_support::TempDir dir;
  REQUIRE(config::writeFileAtomic(dir / "file", "x"));
  SessionLog  log;
  std::string error;
  CHECK_FALSE(log.open(dir / "file" / "a.txt", &error));
  CHECK_FALSE(log.isOpen());
  CHECK_FALSE(error.empty());
  log.append(plain("dropped"));
  CHECK(log.flush());  // nothing to write
}

TEST_CASE("a partial line kept while closed is not written by the next log") {
  test_support::TempDir dir;
  SessionLog            log;
  log.setPartial(plain("old prompt"));
  REQUIRE(log.open(dir / "a.txt"));
  log.commitPartial();
  log.close();
  CHECK(contents(dir / "a.txt").empty());
}
