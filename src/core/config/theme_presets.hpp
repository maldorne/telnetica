#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace telnetica::config {

  struct Rgb {
    std::uint8_t r = 0, g = 0, b = 0;

    constexpr std::uint32_t hex() const {
      return (std::uint32_t{r} << 16) | (std::uint32_t{g} << 8) | b;
    }
    constexpr bool operator==(const Rgb &) const = default;
  };

  constexpr Rgb rgb(std::uint32_t hex) {
    return {static_cast<std::uint8_t>(hex >> 16), static_cast<std::uint8_t>(hex >> 8),
            static_cast<std::uint8_t>(hex)};
  }

  // How bold text is drawn: in the bright variant of its colour, in a
  // heavier weight, or both.
  enum class BoldRendering : std::uint8_t {
    BrightColour,
    Weight,
    Both
  };

  // How far the separator and the "new lines" notice move from the
  // background toward the foreground.
  inline constexpr double kSeparatorMix = 0.10;
  inline constexpr double kNoticeMix    = 0.14;

  // A built-in theme, or its increased-contrast variant. Accent: prompt
  // mark, connected dot, selection tint. Muted: system lines, echoed
  // commands, title band text.
  struct ThemePreset {
    std::string_view    id;    // stored in settings.toml
    std::string_view    name;  // English; the app shows a translated name
    bool                dark;
    Rgb                 background;
    Rgb                 foreground;
    std::array<Rgb, 16> ansi;  // black, red, green, yellow, blue, magenta, cyan, white; then bright
    Rgb                 selection;
    Rgb                 cursor;
    Rgb                 accent;
    Rgb                 muted;
    BoldRendering       bold;
    bool                increasedContrast = false;
    double              separatorMix      = kSeparatorMix;
    double              noticeMix         = kNoticeMix;
  };

  // In menu order.
  std::span<const ThemePreset> themePresets();
  const ThemePreset           *findPreset(std::string_view id);

  // Night on a dark system, Paper on a light one.
  const ThemePreset &defaultPreset(bool systemDark);

  // WCAG 2.2 relative luminance and contrast ratio (1 to 21).
  double relativeLuminance(Rgb colour);
  double contrastRatio(Rgb a, Rgb b);

  // The contrast every text colour of the preset must reach: 7:1 (WCAG AAA)
  // with increased contrast, 4.5:1 (AA) otherwise.
  double requiredContrast(const ThemePreset &preset);

  // The preset with increased contrast, derived from its own colours: the
  // background and foreground pushed apart in lightness, every text colour
  // (except ANSI black on a dark preset, which serves as a background)
  // moved in lightness only until it reaches 7:1, a stronger selection,
  // separator and notice. Hues are kept and nothing gains chroma. Pure
  // black and white appear only when the preset already has them.
  ThemePreset withIncreasedContrast(const ThemePreset &preset);

  // The colour to draw `text` in over `background`: itself while it reaches
  // `need`, otherwise `fallback` (the preset's foreground, which the preset
  // test proves readable on the selection).
  Rgb readableOn(Rgb text, Rgb background, Rgb fallback, double need);

  // OKLab coordinates of an sRGB colour: lightness 0..1 and the a/b axes
  // (chroma is their hypotenuse).
  struct Oklab {
    double l = 0, a = 0, b = 0;
  };
  Oklab oklab(Rgb colour);

  // The sRGB colour nearest to `colour`: outside the sRGB gamut it loses
  // chroma, keeping its lightness and hue.
  Rgb rgbFromOklab(Oklab colour);

  // `a` moved toward `b` by `t` (0..1), per channel.
  Rgb mix(Rgb a, Rgb b, double t);

}  // namespace telnetica::config
