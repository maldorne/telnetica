#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <string_view>

#include "core/config/files.hpp"
#include "core/config/user_themes.hpp"
#include "support/temp_dir.hpp"

namespace fs = std::filesystem;
using namespace telnetica::config;

namespace {

  UserTheme lagoon() {
    return userThemeFrom(*findPreset("night"), "Lagoon");
  }

  const std::string kValid = R"(name = "Lagoon"
base = "dark"
background = "#101820"
foreground = "#E0E8F0"
accent = "#FFB000"
selection = "#334455"
bold_as_bright = false
[ansi]
black = "#000000"
red = "#FF5555"
green = "#55FF55"
yellow = "#FFFF55"
blue = "#5555FF"
magenta = "#FF55FF"
cyan = "#55FFFF"
white = "#AAAAAA"
bright_black = "#555555"
bright_red = "#FF7777"
bright_green = "#77FF77"
bright_yellow = "#FFFF77"
bright_blue = "#7777FF"
bright_magenta = "#FF77FF"
bright_cyan = "#77FFFF"
bright_white = "#FFFFFF"
)";

}  // namespace

TEST_CASE("colours are read and written as #RRGGBB") {
  CHECK(parseColour("#1e1813") == rgb(0x1E1813));
  CHECK(parseColour(" #ABCDEF ") == rgb(0xABCDEF));
  CHECK_FALSE(parseColour("1E1813"));
  CHECK_FALSE(parseColour("#1E181"));
  CHECK_FALSE(parseColour("#1E18GG"));
  CHECK(colourText(rgb(0x0a0b0c)) == "#0A0B0C");
}

TEST_CASE("a user theme survives a round trip through its file") {
  const auto theme = parseUserTheme(kValid, "lagoon.toml");
  REQUIRE(theme);
  CHECK(theme->id == "lagoon");
  CHECK(theme->name == "Lagoon");
  CHECK(theme->dark);
  CHECK(theme->background == rgb(0x101820));
  CHECK(theme->ansi[9] == rgb(0xFF7777));
  CHECK_FALSE(theme->boldAsBright);
  const auto again = parseUserTheme(formatUserTheme(*theme), "lagoon.toml");
  REQUIRE(again);
  CHECK(*again == *theme);
}

TEST_CASE("a theme file with a bad colour or base is refused with its key") {
  std::string bad = kValid;
  bad.replace(bad.find("#FF7777"), 7, "red");
  const auto colour = parseUserTheme(bad, "x.toml");
  REQUIRE_FALSE(colour);
  CHECK(colour.error().code == ProblemCode::BadColour);
  CHECK(colour.error().detail == "ansi.bright_red");
  CHECK(colour.error().line == 18);

  std::string noBase = kValid;
  noBase.replace(noBase.find("\"dark\""), 6, "\"dim\"");
  const auto base = parseUserTheme(noBase, "x.toml");
  REQUIRE_FALSE(base);
  CHECK(base.error().code == ProblemCode::BadBase);

  std::string noAccent = kValid;
  noAccent.erase(noAccent.find("accent"),
                 std::string_view("accent = \"#FFB000\"\n").size());
  const auto accent = parseUserTheme(noAccent, "x.toml");
  REQUIRE_FALSE(accent);
  CHECK(accent.error().detail == "accent");

  CHECK(parseUserTheme("name = ", "x.toml").error().code == ProblemCode::Parse);
}

TEST_CASE("a theme without a name is called by its file") {
  std::string unnamed = kValid;
  unnamed.erase(0, unnamed.find('\n') + 1);
  const auto theme = parseUserTheme(unnamed, "my-colours.toml");
  REQUIRE(theme);
  CHECK(theme->name == "my-colours");
}

TEST_CASE("a duplicated preset keeps its colours") {
  const auto &paper = *findPreset("paper");
  const auto  theme = userThemeFrom(paper, "Paper copy");
  CHECK_FALSE(theme.dark);
  CHECK(theme.background == paper.background);
  CHECK(theme.ansi == paper.ansi);
  CHECK_FALSE(theme.boldAsBright);
  CHECK(userThemeFrom(*findPreset("night"), "n").boldAsBright);
  const auto preset = presetOf(theme);
  CHECK(preset.cursor == paper.accent);
  CHECK(preset.bold == BoldRendering::Weight);
  CHECK(contrastRatio(preset.muted, preset.background) >= 4.5);
}

TEST_CASE("the muted colour stays readable") {
  const Rgb bg = rgb(0x1E1813);
  const Rgb fg = rgb(0xE9E0D1);
  const Rgb m  = derivedMuted(bg, fg);
  CHECK(m != fg);
  CHECK(contrastRatio(m, bg) >= 4.5);
  CHECK(contrastRatio(m, bg) < contrastRatio(fg, bg));
  // Already faint: left as it is.
  CHECK(derivedMuted(bg, rgb(0x504840)) == rgb(0x504840));
}

TEST_CASE(
    "contrast is checked against the background and flagged under 4.5:1") {
  UserTheme t  = lagoon();
  t.background = rgb(0x000000);
  t.foreground = rgb(0xFFFFFF);
  CHECK(checkForeground(t).ratio == doctest::Approx(21.0));
  CHECK_FALSE(checkForeground(t).low);
  t.ansi[1] = rgb(0x444444);
  CHECK(checkAnsi(t, 1).low);
  CHECK(checkAnsi(t, 1).ratio ==
        doctest::Approx(contrastRatio(rgb(0x444444), rgb(0))));
  // ANSI black on a dark base is a background colour: never flagged.
  t.ansi[0] = rgb(0x111111);
  CHECK(checkAnsi(t, 0).exempt);
  CHECK_FALSE(checkAnsi(t, 0).low);
  t.dark = false;
  CHECK(checkAnsi(t, 0).low);
  t.foreground = rgb(0x333333);
  CHECK(checkForeground(t).low);
}

TEST_CASE("the connected MUD's preset wins while it exists") {
  const auto exists = [](std::string_view id) {
    return id == "night" || id == "lagoon";
  };
  CHECK(activePresetId("night", "lagoon", exists) == "lagoon");
  CHECK(activePresetId("night", "", exists) == "night");
  CHECK(activePresetId("night", "gone", exists) == "night");
  CHECK(activePresetId("gone", "", exists) == "");
  CHECK(activePresetId("", "lagoon", exists) == "lagoon");
}

TEST_CASE("the library saves, renames and deletes user themes") {
  test_support::TempDir dir;
  ThemeLibrary          lib(dir.path());
  int                   changes = 0;
  lib.subscribe([&changes] { ++changes; });
  CHECK(lib.load().empty());
  const auto id = lib.add(lagoon());
  REQUIRE(id);
  CHECK(*id == "lagoon");
  CHECK(fs::exists(dir / "lagoon.toml"));
  CHECK(lib.exists("lagoon"));
  CHECK(lib.exists("night"));
  CHECK(lib.preset("lagoon")->name == "Lagoon");
  CHECK(lib.preset("paper")->id == "paper");
  CHECK_FALSE(lib.preset("nope"));

  UserTheme renamed = *lib.find("lagoon");
  renamed.name      = "  Deep Lagoon ";
  renamed.ansi[1]   = rgb(0x123456);
  REQUIRE(lib.update(renamed));
  CHECK(lib.find("lagoon")->name == "Deep Lagoon");

  ThemeLibrary again(dir.path());
  CHECK(again.load().empty());
  REQUIRE(again.themes().size() == 1);
  CHECK(again.themes()[0].ansi[1] == rgb(0x123456));
  CHECK(again.themes()[0].id == "lagoon");

  REQUIRE(lib.remove("lagoon"));
  CHECK_FALSE(fs::exists(dir / "lagoon.toml"));
  CHECK(lib.remove("lagoon").error() == ThemeError::NotFound);
  CHECK(changes == 4);
}

TEST_CASE("theme names are unique against built-ins and each other") {
  test_support::TempDir dir;
  ThemeLibrary          lib(dir.path());
  lib.load();
  UserTheme t = lagoon();
  t.name      = "night";
  CHECK(lib.add(t).error() == ThemeError::DuplicateName);
  t.name = "Classic VGA";
  CHECK(lib.add(t).error() == ThemeError::DuplicateName);
  t.name = "classic-vga";
  CHECK(lib.add(t).error() == ThemeError::DuplicateName);
  t.name = "   ";
  CHECK(lib.add(t).error() == ThemeError::EmptyName);
  REQUIRE(lib.add(lagoon()));
  CHECK(lib.add(lagoon()).error() == ThemeError::DuplicateName);
  t.name = "LAGOON";
  CHECK(lib.nameTaken("LAGOON"));
  CHECK_FALSE(lib.nameTaken("LAGOON", "lagoon"));
}

TEST_CASE("ids never take a built-in's or a file's") {
  test_support::TempDir dir;
  writeFileAtomic(dir / "sea.toml", "not = [valid");
  ThemeLibrary lib(dir.path());
  CHECK(lib.load().size() == 1);
  UserTheme t = lagoon();
  t.name      = "Sea";
  CHECK(*lib.add(t) == "sea-2");
  t.name = "Night!";  // slug "night" is a built-in id; the name is not taken
  CHECK(lib.nameTaken("Night!") == false);
  CHECK(*lib.add(t) == "night-2");
  t.name = "Con";
  CHECK(*lib.add(t) == "con-2");
}

TEST_CASE("loading reports bad files and keeps their ids") {
  test_support::TempDir dir;
  writeFileAtomic(dir / "a.toml", kValid);
  writeFileAtomic(dir / "b.toml", kValid);  // the same name
  writeFileAtomic(dir / "paper.toml",
                  "name = \"Mine\"\n" + kValid.substr(kValid.find('\n') + 1));
  std::string bad = kValid;
  bad.replace(bad.find("\"dark\""), 6, "1");
  writeFileAtomic(dir / "c.toml", bad);
  ThemeLibrary lib(dir.path());
  const auto   problems = lib.load();
  REQUIRE(problems.size() == 3);
  CHECK(problems[0].code == ProblemCode::DuplicateThemeName);
  CHECK(problems[0].file == dir / "b.toml");
  CHECK(problems[0].detail == "Lagoon");
  CHECK(problems[1].code == ProblemCode::BadBase);
  CHECK(problems[2].code == ProblemCode::DuplicateThemeName);
  CHECK(problems[2].detail == "Paper");
  REQUIRE(lib.themes().size() == 1);
  CHECK(lib.themes()[0].id == "a");
  UserTheme t = lagoon();
  t.name      = "C";
  CHECK(*lib.add(t) == "c-2");
}
