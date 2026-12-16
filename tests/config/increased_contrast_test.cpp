#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "core/config/theme_presets.hpp"

using namespace telnetica::config;

namespace {

  double chroma(Rgb c) {
    const Oklab o = oklab(c);
    return std::hypot(o.a, o.b);
  }

  // The angle between two hues, in degrees (0 to 180).
  double hueDistance(Rgb a, Rgb b) {
    const Oklab x = oklab(a);
    const Oklab y = oklab(b);
    double d = std::abs(std::atan2(x.b, x.a) - std::atan2(y.b, y.a)) * 180.0 /
               std::numbers::pi;
    return d > 180.0 ? 360.0 - d : d;
  }

  double oklabDistance(Rgb x, Rgb y) {
    const Oklab a = oklab(x);
    const Oklab b = oklab(y);
    return std::sqrt((a.l - b.l) * (a.l - b.l) + (a.a - b.a) * (a.a - b.a) +
                     (a.b - b.b) * (a.b - b.b));
  }

  bool pure(Rgb c) {
    return c.hex() == 0x000000 || c.hex() == 0xFFFFFF;
  }

  bool usesPure(const ThemePreset &p) {
    if (pure(p.background) || pure(p.foreground) || pure(p.selection) ||
        pure(p.cursor) || pure(p.accent) || pure(p.muted))
      return true;
    for (const auto c : p.ansi)
      if (pure(c))
        return true;
    return false;
  }

  // ANSI black on a dark preset is mostly a background colour (MUDs send it
  // to clear the background), so it is left where the preset puts it: raised
  // to 7:1 it would paint a light block behind such text.
  bool exempt(const ThemePreset &p, std::size_t index) {
    return p.dark && index == 0;
  }

  // Each text colour of the variant next to the base colour it comes from.
  struct Pair {
    Rgb base;
    Rgb derived;
  };

  std::vector<Pair> textPairs(const ThemePreset &base, const ThemePreset &hc) {
    std::vector<Pair> pairs = {{base.foreground, hc.foreground},
                               {base.muted, hc.muted},
                               {base.accent, hc.accent},
                               {base.cursor, hc.cursor}};
    for (std::size_t i = 0; i < base.ansi.size(); ++i)
      if (!exempt(base, i))
        pairs.push_back({base.ansi[i], hc.ansi[i]});
    return pairs;
  }

}  // namespace

TEST_CASE("the increased-contrast variant asks for WCAG AAA") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const ThemePreset hc = withIncreasedContrast(p);
    CHECK(hc.increasedContrast);
    CHECK(requiredContrast(hc) == 7.0);
    CHECK(hc.id == p.id);
    CHECK(hc.dark == p.dark);
    CHECK(hc.bold == p.bold);
  }
}

TEST_CASE("with increased contrast every text colour reaches 7:1") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const ThemePreset hc = withIncreasedContrast(p);
    CHECK(contrastRatio(hc.foreground, hc.background) >= 7.0);
    CHECK(contrastRatio(hc.muted, hc.background) >= 7.0);
    CHECK(contrastRatio(hc.accent, hc.background) >= 7.0);
    CHECK(contrastRatio(hc.cursor, hc.background) >= 7.0);
    CHECK(contrastRatio(hc.foreground,
                        mix(hc.background, hc.foreground, hc.noticeMix)) >= 7.0);
    for (std::size_t i = 0; i < hc.ansi.size(); ++i) {
      CAPTURE(i);
      if (!exempt(p, i))
        CHECK(contrastRatio(hc.ansi[i], hc.background) >= 7.0);
    }
  }
}

TEST_CASE("with increased contrast selected text stays readable") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const ThemePreset hc = withIncreasedContrast(p);
    const double      need = requiredContrast(hc);
    const auto onSelection = [&](Rgb c) {
      return contrastRatio(readableOn(c, hc.selection, hc.foreground, need), hc.selection);
    };
    CHECK(onSelection(hc.foreground) >= need);
    CHECK(onSelection(hc.muted) >= need);
    CHECK(onSelection(hc.accent) >= need);
    for (std::size_t i = 0; i < hc.ansi.size(); ++i) {
      CAPTURE(i);
      if (!exempt(p, i))
        CHECK(onSelection(hc.ansi[i]) >= need);
    }
  }
}

TEST_CASE("with increased contrast background and foreground move apart") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const ThemePreset hc = withIncreasedContrast(p);
    CHECK(contrastRatio(hc.foreground, hc.background) >=
          contrastRatio(p.foreground, p.background));
    // A dark theme stays dark and a light one light.
    if (p.dark) {
      CHECK(oklab(hc.background).l <= oklab(p.background).l);
      CHECK(oklab(hc.foreground).l >= oklab(p.foreground).l);
      CHECK(oklab(hc.background).l < 0.5);
      CHECK(oklab(hc.foreground).l > 0.5);
    } else {
      CHECK(oklab(hc.background).l >= oklab(p.background).l);
      CHECK(oklab(hc.foreground).l <= oklab(p.foreground).l);
      CHECK(oklab(hc.background).l > 0.5);
      CHECK(oklab(hc.foreground).l < 0.5);
    }
  }
}

TEST_CASE("with increased contrast every colour keeps its hue") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const ThemePreset hc = withIncreasedContrast(p);
    auto pairs = textPairs(p, hc);
    pairs.push_back({p.background, hc.background});
    pairs.push_back({p.selection, hc.selection});
    for (std::size_t i = 0; i < pairs.size(); ++i) {
      CAPTURE(i);
      // Near-greys have no hue to keep, and rounding to 8 bits moves the
      // hue of faint colours a lot.
      if (chroma(pairs[i].base) < 0.04 || chroma(pairs[i].derived) < 0.02)
        continue;
      CHECK(hueDistance(pairs[i].base, pairs[i].derived) <= 6.0);
    }
  }
}

TEST_CASE("with increased contrast no colour grows more colourful") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const ThemePreset hc = withIncreasedContrast(p);
    auto pairs = textPairs(p, hc);
    pairs.push_back({p.background, hc.background});
    pairs.push_back({p.selection, hc.selection});
    for (std::size_t i = 0; i < pairs.size(); ++i) {
      CAPTURE(i);
      CHECK(chroma(pairs[i].derived) <= chroma(pairs[i].base) + 0.01);
    }
    // Near black and near white, a tint shows as a colour cast: the
    // background and foreground keep at most a faint one.
    CHECK(chroma(hc.background) <= chroma(p.background) + 0.005);
    CHECK(chroma(hc.foreground) <= chroma(p.foreground) + 0.005);
  }
}

TEST_CASE("with increased contrast no colour moves toward the background") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const ThemePreset hc   = withIncreasedContrast(p);
    const double      from = oklab(hc.background).l;
    const auto distance = [from](Rgb c) { return std::abs(oklab(c).l - from); };
    for (std::size_t i = 0; i < p.ansi.size(); ++i) {
      CAPTURE(i);
      if (!exempt(p, i))
        CHECK(distance(hc.ansi[i]) >= distance(p.ansi[i]) - 0.003);  // 8-bit rounding
    }
    CHECK(distance(hc.muted) >= distance(p.muted) - 0.003);
    CHECK(distance(hc.accent) >= distance(p.accent) - 0.003);
    CHECK(distance(hc.cursor) >= distance(p.cursor) - 0.003);
  }
}

TEST_CASE("with increased contrast ANSI black on a dark preset is left as it is") {
  for (const auto &p : themePresets()) {
    if (!p.dark)
      continue;
    CAPTURE(p.id);
    CHECK(withIncreasedContrast(p).ansi[0] == p.ansi[0]);
  }
}

// Raising every colour to 7:1 must not merge colours the preset tells
// apart: each pair of ANSI colours at least 0.02 apart in OKLab keeps at
// least a third of its distance. Not half: on pure black, 7:1 leaves text
// less than half the lightness range Classic VGA spreads its colours over.
TEST_CASE("with increased contrast ANSI colours stay apart") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const ThemePreset hc = withIncreasedContrast(p);
    for (std::size_t i = 0; i < p.ansi.size(); ++i)
      for (std::size_t j = i + 1; j < p.ansi.size(); ++j) {
        if (exempt(p, i) || exempt(p, j))
          continue;
        const double base = oklabDistance(p.ansi[i], p.ansi[j]);
        if (base < 0.02)
          continue;
        CAPTURE(i);
        CAPTURE(j);
        CHECK(oklabDistance(hc.ansi[i], hc.ansi[j]) >= base / 3.0);
      }
  }
}

TEST_CASE("with increased contrast selection, separator and notice are stronger") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    const ThemePreset hc = withIncreasedContrast(p);
    CHECK(hc.separatorMix > p.separatorMix);
    CHECK(hc.noticeMix > p.noticeMix);
    CHECK(contrastRatio(mix(hc.background, hc.foreground, hc.separatorMix), hc.background) >
          contrastRatio(mix(p.background, p.foreground, p.separatorMix), p.background));
    CHECK(contrastRatio(mix(hc.background, hc.foreground, hc.noticeMix), hc.background) >
          contrastRatio(mix(p.background, p.foreground, p.noticeMix), p.background));
    CHECK(contrastRatio(hc.selection, hc.background) >=
          contrastRatio(p.selection, p.background));
  }
}

TEST_CASE("with increased contrast pure black and white appear only where the preset has them") {
  for (const auto &p : themePresets()) {
    CAPTURE(p.id);
    if (usesPure(p))
      continue;
    const ThemePreset hc = withIncreasedContrast(p);
    CHECK_FALSE(usesPure(hc));
  }
}

TEST_CASE("Classic VGA reaches 7:1 too with increased contrast") {
  const auto *vga = findPreset("classic-vga");
  REQUIRE(vga);
  const ThemePreset hc = withIncreasedContrast(*vga);
  CHECK(hc.background == rgb(0x000000));
  // Dark blue, below 4.5:1 in the exact palette.
  CHECK(contrastRatio(hc.ansi[4], hc.background) >= 7.0);
  CHECK(hueDistance(hc.ansi[4], vga->ansi[4]) <= 6.0);
}

TEST_CASE("OKLab converts back to the same sRGB colour") {
  for (const std::uint32_t hex : {0x000000u, 0xFFFFFFu, 0x1E1813u, 0xED9F30u, 0x0557AAu,
                                   0x62D97Au, 0xFF0000u}) {
    CAPTURE(hex);
    CHECK(rgbFromOklab(oklab(rgb(hex))) == rgb(hex));
  }
  // Outside the sRGB gamut the colour loses chroma, not lightness or hue.
  const Oklab vivid{0.9, 0.0, 0.3};
  const Rgb   clipped = rgbFromOklab(vivid);
  CHECK(oklab(clipped).l == doctest::Approx(0.9).epsilon(0.01));
  CHECK(chroma(clipped) < 0.3);
  CHECK(std::atan2(oklab(clipped).b, oklab(clipped).a) ==
        doctest::Approx(std::numbers::pi / 2).epsilon(0.05));
}
