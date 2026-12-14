#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <set>
#include <string_view>

#include "core/config/theme_presets.hpp"

using namespace telnetica::config;

namespace {

  // Colours allowed below the required contrast:
  // - ANSI black on a dark background: MUDs use it mostly as a background
  //   colour, and as text it is meant to recede.
  // - Classic VGA keeps the exact DOS palette, whose black, dark red, brown,
  //   dark blue, dark magenta, dark grey and light blue are below 4.5:1 on
  //   black. Exactness is the point of that preset.
  bool exempt(const ThemePreset &p, std::size_t index) {
    if (p.id == "classic-vga")
      return index == 0 || index == 1 || index == 3 || index == 4 ||
             index == 5 || index == 8 || index == 12;
    return p.dark && index == 0;
  }

  double required(const ThemePreset &p) {
    return p.id == "high-contrast" ? 7.0 : 4.5;  // WCAG AAA : AA
  }

}  // namespace

TEST_CASE("contrast follows the WCAG formula") {
  CHECK(contrastRatio(rgb(0x000000), rgb(0xFFFFFF)) == doctest::Approx(21.0));
  CHECK(contrastRatio(rgb(0x777777), rgb(0x777777)) == doctest::Approx(1.0));
  CHECK(contrastRatio(rgb(0x767676), rgb(0xFFFFFF)) == doctest::Approx(4.54).epsilon(0.01));
}

TEST_CASE("there are seven presets in menu order") {
  const std::array<std::string_view, 7> ids = {
      "night", "paper", "sepia", "newsprint", "classic-vga", "high-contrast", "phosphor"};
  REQUIRE(themePresets().size() == ids.size());
  for (std::size_t i = 0; i < ids.size(); ++i)
    CHECK(themePresets()[i].id == ids[i]);
  CHECK(findPreset("sepia") == &themePresets()[2]);
  CHECK(findPreset("nope") == nullptr);
}

TEST_CASE("the default follows the system appearance") {
  CHECK(defaultPreset(true).id == "night");
  CHECK(defaultPreset(false).id == "paper");
}

TEST_CASE("every text colour meets WCAG contrast against its background") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const double need = required(p);
    CHECK(contrastRatio(p.foreground, p.background) >= need);
    CHECK(contrastRatio(p.muted, p.background) >= need);
    CHECK(contrastRatio(p.accent, p.background) >= need);
    CHECK(contrastRatio(p.foreground, p.selection) >= need);
    CHECK(contrastRatio(p.foreground, mix(p.background, p.foreground, kNoticeMix)) >= need);
    CHECK(contrastRatio(p.cursor, p.background) >= 3.0);  // a UI component
    for (std::size_t i = 0; i < p.ansi.size(); ++i) {
      CAPTURE(i);
      if (!exempt(p, i))
        CHECK(contrastRatio(p.ansi[i], p.background) >= need);
    }
  }
}

TEST_CASE("neutrals are tinted, never pure black or white") {
  for (const auto &p : themePresets()) {
    if (p.id == "classic-vga")
      continue;
    CAPTURE(p.id);
    std::set<std::uint32_t> colours = {p.background.hex(), p.foreground.hex(),
                                       p.selection.hex(), p.cursor.hex(),
                                       p.accent.hex(), p.muted.hex()};
    for (const auto c : p.ansi)
      colours.insert(c.hex());
    CHECK_FALSE(colours.contains(0x000000));
    CHECK_FALSE(colours.contains(0xFFFFFF));
  }
}

TEST_CASE("Classic VGA is the exact DOS palette") {
  const auto *vga = findPreset("classic-vga");
  REQUIRE(vga);
  const std::array<std::uint32_t, 16> dos = {
      0x000000, 0xAA0000, 0x00AA00, 0xAA5500, 0x0000AA, 0xAA00AA, 0x00AAAA, 0xAAAAAA,
      0x555555, 0xFF5555, 0x55FF55, 0xFFFF55, 0x5555FF, 0xFF55FF, 0x55FFFF, 0xFFFFFF};
  for (std::size_t i = 0; i < dos.size(); ++i)
    CHECK(vga->ansi[i].hex() == dos[i]);
  CHECK(vga->background.hex() == 0x000000);
  CHECK(vga->bold == BoldRendering::BrightColour);
}

TEST_CASE("mixing goes from one colour to the other") {
  CHECK(mix(rgb(0x000000), rgb(0xFFFFFF), 0.0) == rgb(0x000000));
  CHECK(mix(rgb(0x000000), rgb(0xFFFFFF), 1.0) == rgb(0xFFFFFF));
  CHECK(mix(rgb(0x000000), rgb(0xC8C8C8), 0.5) == rgb(0x646464));
}
