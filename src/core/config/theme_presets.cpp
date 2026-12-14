#include "core/config/theme_presets.hpp"

#include <cmath>
#include <utility>

namespace telnetica::config {

  namespace {

    constexpr std::array<ThemePreset, 7> presets = {{
        {
            .id = "night",
            .name = "Night",
            .dark = true,
            .background = rgb(0x1E1813),
            .foreground = rgb(0xE9E0D1),
            .ansi = {
                rgb(0x38322D), rgb(0xDD726B), rgb(0x52A357), rgb(0xCB9D29),
                rgb(0x5594E2), rgb(0xC576BE), rgb(0x07A2A8), rgb(0xD0C9C0),
                rgb(0x89827C), rgb(0xFAA39B), rgb(0x8BC98D), rgb(0xE8C476),
                rgb(0x8BBDFC), rgb(0xE5A5DE), rgb(0x55CBD1), rgb(0xF6F3EC),
            },
            .selection = rgb(0x54391F),
            .cursor = rgb(0xED9F30),
            .accent = rgb(0xED9F30),
            .muted = rgb(0x8F8478),
            .bold = BoldRendering::Both,
        },
        {
            .id = "paper",
            .name = "Paper",
            .dark = false,
            .background = rgb(0xFAF5EC),
            .foreground = rgb(0x2F241E),
            .ansi = {
                rgb(0x251D19), rgb(0xA12F2F), rgb(0x026719), rgb(0x795001),
                rgb(0x0557AA), rgb(0x8A3786), rgb(0x046267), rgb(0x635C57),
                rgb(0x746E6A), rgb(0xB84D49), rgb(0x297F32), rgb(0x976505),
                rgb(0x2F70BF), rgb(0xA1529B), rgb(0x027C81), rgb(0x372E29),
            },
            .selection = rgb(0xF2D4BE),
            .cursor = rgb(0xA8511C),
            .accent = rgb(0xA8511C),
            .muted = rgb(0x766A62),
            .bold = BoldRendering::Weight,
        },
        {
            .id = "sepia",
            .name = "Sepia",
            .dark = false,
            .background = rgb(0xF2E4CF),
            .foreground = rgb(0x402B1C),
            .ansi = {
                rgb(0x2F2016), rgb(0x982F2E), rgb(0x006217), rgb(0x734D03),
                rgb(0x0D54A0), rgb(0x83367E), rgb(0x035E63), rgb(0x62544A),
                rgb(0x726358), rgb(0xA84742), rgb(0x26742E), rgb(0x8B5C01),
                rgb(0x2B66AF), rgb(0x934B8E), rgb(0x057176), rgb(0x463326),
            },
            .selection = rgb(0xEAC6A5),
            .cursor = rgb(0xA44020),
            .accent = rgb(0xA44020),
            .muted = rgb(0x735F50),
            .bold = BoldRendering::Weight,
        },
        {
            .id = "newsprint",
            .name = "Newsprint",
            .dark = false,
            .background = rgb(0xEDF0F4),
            .foreground = rgb(0x25292F),
            .ansi = {
                rgb(0x1E2226), rgb(0x903935), rgb(0x1A6223), rgb(0x754D00),
                rgb(0x1F5596), rgb(0x7D3D79), rgb(0x055F63), rgb(0x565B60),
                rgb(0x696C71), rgb(0xA6534E), rgb(0x3B793F), rgb(0x926209),
                rgb(0x3D6DAA), rgb(0x93568E), rgb(0x04787E), rgb(0x32363B),
            },
            .selection = rgb(0xC7DAEE),
            .cursor = rgb(0x32669A),
            .accent = rgb(0x32669A),
            .muted = rgb(0x646970),
            .bold = BoldRendering::Weight,
        },
        {
            .id = "classic-vga",
            .name = "Classic VGA",
            .dark = true,
            .background = rgb(0x000000),
            .foreground = rgb(0xAAAAAA),
            .ansi = {
                rgb(0x000000), rgb(0xAA0000), rgb(0x00AA00), rgb(0xAA5500),
                rgb(0x0000AA), rgb(0xAA00AA), rgb(0x00AAAA), rgb(0xAAAAAA),
                rgb(0x555555), rgb(0xFF5555), rgb(0x55FF55), rgb(0xFFFF55),
                rgb(0x5555FF), rgb(0xFF55FF), rgb(0x55FFFF), rgb(0xFFFFFF),
            },
            .selection = rgb(0x0000AA),
            .cursor = rgb(0xAAAAAA),
            .accent = rgb(0x55FFFF),
            .muted = rgb(0x808080),
            .bold = BoldRendering::BrightColour,
        },
        {
            .id = "high-contrast",
            .name = "High Contrast",
            .dark = true,
            .background = rgb(0x0C0E12),
            .foreground = rgb(0xF4F7FB),
            .ansi = {
                rgb(0x32363B), rgb(0xEE857D), rgb(0x67B46A), rgb(0xD2AD42),
                rgb(0x68A5F3), rgb(0xD589CF), rgb(0x0AB4BC), rgb(0xDCDEE2),
                rgb(0x9B9FA3), rgb(0xFFB0A8), rgb(0x97D298), rgb(0xEDD286),
                rgb(0x9BC7FE), rgb(0xEDB0E7), rgb(0x67D4D9), rgb(0xF8FAFD),
            },
            .selection = rgb(0x284E7D),
            .cursor = rgb(0xECCA33),
            .accent = rgb(0xECCA33),
            .muted = rgb(0x9B9EA5),
            .bold = BoldRendering::Both,
        },
        {
            .id = "phosphor",
            .name = "Phosphor",
            .dark = true,
            .background = rgb(0x09130B),
            .foreground = rgb(0x62D97A),
            .ansi = {
                rgb(0x1E3722), rgb(0x2C9647), rgb(0x43AA5A), rgb(0x4EB463),
                rgb(0x379F4F), rgb(0x3EA555), rgb(0x49AF5E), rgb(0x6DBA79),
                rgb(0x5E8763), rgb(0x58CF71), rgb(0x6CE282), rgb(0x74EA8A),
                rgb(0x5DD475), rgb(0x62D97A), rgb(0x70E686), rgb(0xACEDB5),
            },
            .selection = rgb(0x1A4824),
            .cursor = rgb(0xA8F7B8),
            .accent = rgb(0xA8F7B8),
            .muted = rgb(0x578D5F),
            .bold = BoldRendering::Both,
        },
    }};

    double linear(std::uint8_t value) {
      const double c = value / 255.0;
      return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    }

  }  // namespace

  std::span<const ThemePreset> themePresets() {
    return presets;
  }

  const ThemePreset *findPreset(std::string_view id) {
    for (const auto &p : presets)
      if (p.id == id)
        return &p;
    return nullptr;
  }

  const ThemePreset &defaultPreset(bool systemDark) {
    return *findPreset(systemDark ? "night" : "paper");
  }

  double relativeLuminance(Rgb c) {
    return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b);
  }

  double contrastRatio(Rgb a, Rgb b) {
    double la = relativeLuminance(a);
    double lb = relativeLuminance(b);
    if (la < lb)
      std::swap(la, lb);
    return (la + 0.05) / (lb + 0.05);
  }

  double requiredContrast(const ThemePreset &p) {
    return p.id == "high-contrast" ? 7.0 : 4.5;
  }

  Rgb readableOn(Rgb text, Rgb background, Rgb fallback, double need) {
    return contrastRatio(text, background) >= need ? text : fallback;
  }

  Oklab oklab(Rgb c) {
    const double r = linear(c.r);
    const double g = linear(c.g);
    const double b = linear(c.b);
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return {0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
            1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s};
  }

  Rgb mix(Rgb a, Rgb b, double t) {
    const auto m = [t](std::uint8_t x, std::uint8_t y) {
      return static_cast<std::uint8_t>(std::lround(x + (y - x) * t));
    };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
  }

}  // namespace telnetica::config
