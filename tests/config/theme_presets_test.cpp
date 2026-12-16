#include <doctest/doctest.h>

#include <array>
#include <cmath>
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
    return requiredContrast(p);
  }

  double lightness(Rgb c) {
    return oklab(c).l;
  }

  double chroma(Rgb c) {
    const Oklab o = oklab(c);
    return std::hypot(o.a, o.b);
  }

}  // namespace

TEST_CASE("contrast follows the WCAG formula") {
  CHECK(contrastRatio(rgb(0x000000), rgb(0xFFFFFF)) == doctest::Approx(21.0));
  CHECK(contrastRatio(rgb(0x777777), rgb(0x777777)) == doctest::Approx(1.0));
  CHECK(contrastRatio(rgb(0x767676), rgb(0xFFFFFF)) == doctest::Approx(4.54).epsilon(0.01));
}

TEST_CASE("there are six presets in menu order") {
  const std::array<std::string_view, 6> ids = {
      "night", "paper", "sepia", "newsprint", "classic-vga", "phosphor"};
  REQUIRE(themePresets().size() == ids.size());
  for (std::size_t i = 0; i < ids.size(); ++i)
    CHECK(themePresets()[i].id == ids[i]);
  CHECK(findPreset("sepia") == &themePresets()[2]);
  CHECK(findPreset("nope") == nullptr);
  CHECK(findPreset("high-contrast") == nullptr);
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

TEST_CASE("presets ask for WCAG AA at normal contrast") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    CHECK_FALSE(p.increasedContrast);
    CHECK(requiredContrast(p) == 4.5);
  }
}

TEST_CASE("selected text keeps its colour only while it stays readable") {
  const Rgb selection = rgb(0x0000AA);
  const Rgb fallback  = rgb(0xFFFFFF);
  // Light grey on dark blue is above 4.5:1, so it stays.
  CHECK(readableOn(rgb(0xAAAAAA), selection, fallback, 4.5) == rgb(0xAAAAAA));
  // Dark red on dark blue is not, so the fallback is drawn instead.
  CHECK(readableOn(rgb(0xAA0000), selection, fallback, 4.5) == fallback);
  // The same grey is below 7:1 there.
  CHECK(readableOn(rgb(0xAAAAAA), selection, fallback, 7.0) == fallback);
}

TEST_CASE("every text colour stays readable on the selection") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const double need = required(p);
    const auto   onSelection = [&](Rgb c) {
      return contrastRatio(readableOn(c, p.selection, p.foreground, need), p.selection);
    };
    CHECK(onSelection(p.foreground) >= need);
    CHECK(onSelection(p.muted) >= need);
    CHECK(onSelection(p.accent) >= need);
    for (std::size_t i = 0; i < p.ansi.size(); ++i) {
      CAPTURE(i);
      if (!exempt(p, i))
        CHECK(onSelection(p.ansi[i]) >= need);
    }
  }
}

// Distinct means a visible step in OKLCH from the foreground. Muted text
// must differ in lightness by at least 0.08 (it reads as dimmer, never as
// a different hue at the same weight). The accent must differ by at least
// 0.08 in lightness or 0.05 in chroma: either brighter/darker, or clearly
// more or less colourful.
TEST_CASE("muted and accent colours are distinct from the foreground") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    CHECK(std::abs(lightness(p.muted) - lightness(p.foreground)) >= 0.08);
    const bool accentDistinct =
        std::abs(lightness(p.accent) - lightness(p.foreground)) >= 0.08 ||
        std::abs(chroma(p.accent) - chroma(p.foreground)) >= 0.05;
    CHECK(accentDistinct);
  }
}

TEST_CASE("OKLab lightness runs from black to white") {
  CHECK(oklab(rgb(0x000000)).l < 1e-9);
  CHECK(oklab(rgb(0xFFFFFF)).l == doctest::Approx(1.0).epsilon(0.001));
  CHECK(chroma(rgb(0x808080)) < 1e-3);  // greys have no chroma
  CHECK(oklab(rgb(0xFF0000)).l == doctest::Approx(0.628).epsilon(0.001));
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
