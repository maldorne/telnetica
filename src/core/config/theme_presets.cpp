#include "core/config/theme_presets.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace telnetica::config {

  namespace {

    constexpr std::array<ThemePreset, 6> presets = {{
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

    std::uint8_t encoded(double linearValue) {
      const double c = std::clamp(linearValue, 0.0, 1.0);
      const double v = c <= 0.0031308 ? 12.92 * c : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
      return static_cast<std::uint8_t>(std::lround(v * 255.0));
    }

    struct Linear {
      double r = 0, g = 0, b = 0;

      bool inGamut() const {
        constexpr double slack = 1e-6;
        return r >= -slack && r <= 1 + slack && g >= -slack && g <= 1 + slack &&
               b >= -slack && b <= 1 + slack;
      }
    };

    Linear linearFromOklab(Oklab o) {
      const double l = std::pow(o.l + 0.3963377774 * o.a + 0.2158037573 * o.b, 3);
      const double m = std::pow(o.l - 0.1055613458 * o.a - 0.0638541728 * o.b, 3);
      const double s = std::pow(o.l - 0.0894841775 * o.a - 1.2914855480 * o.b, 3);
      return {4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
              -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
              -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s};
    }

    // Contrast every text colour reaches with increased contrast.
    constexpr double kIncreasedContrast = 7.0;

    // How far the background and foreground move toward black or white
    // (dark presets) or white or black (light ones), as a share of the way
    // left.
    constexpr double kBackgroundPush = 0.4;
    constexpr double kForegroundPush = 0.5;

    // How much farther from the background the selection goes.
    constexpr double kSelectionBoost = 1.5;

    // Mixes of the variant: the separator and notice twice as strong.
    constexpr double kStrongSeparatorMix = 2 * kSeparatorMix;
    constexpr double kStrongNoticeMix    = 2 * kNoticeMix;

    // Steps in OKLab lightness while looking for a colour that reads.
    constexpr double kLightnessStep = 0.002;

    bool isPure(Rgb c) {
      return c.hex() == 0x000000 || c.hex() == 0xFFFFFF;
    }

    bool hasPure(const ThemePreset &p) {
      if (isPure(p.background) || isPure(p.foreground) || isPure(p.selection) ||
          isPure(p.cursor) || isPure(p.accent) || isPure(p.muted))
        return true;
      return std::ranges::any_of(p.ansi, isPure);
    }

    // `colour` moved `share` of the way toward lightness `target` (0 or 1),
    // its chroma reduced as the room left to that extreme shrinks.
    Rgb pushed(Rgb colour, double target, double share, bool allowPure) {
      const Oklab o = oklab(colour);
      for (; share > 0.01; share *= 0.8) {
        const double l     = o.l + (target - o.l) * share;
        const double room  = std::abs(target - o.l);
        const double scale = room > 0 ? std::sqrt(std::abs(target - l) / room) : 1.0;
        const Rgb    moved = rgbFromOklab({l, o.a * scale, o.b * scale});
        if (allowPure || !isPure(moved))
          return moved;
      }
      return colour;
    }

    // Which way text moves away from `background` in lightness: +1 on a
    // dark background, -1 on a light one.
    double awayFrom(Rgb background) {
      return oklab(background).l < 0.5 ? 1.0 : -1.0;
    }

    // `colour` at lightness distance `d` from `background`, keeping its hue
    // and chroma (the gamut may take some chroma near the extremes).
    Rgb atDistance(Rgb colour, Rgb background, double d) {
      const Oklab o = oklab(colour);
      return rgbFromOklab({oklab(background).l + awayFrom(background) * d, o.a, o.b});
    }

    // The lightness distance from `background` at which `colour` first
    // reaches `need`, searched outward from where it is (from the
    // background itself with `fromBackground`, which gives the distance its
    // hue needs wherever it stands). Never one that makes it pure black or
    // white unless `allowPure`: then the last distance before that.
    double floorDistance(Rgb colour, Rgb background, double need, bool allowPure,
                         bool fromBackground = false) {
      const double from  = oklab(background).l;
      const double side  = awayFrom(background);
      const double start =
          fromBackground ? 0.0 : std::max(0.0, side * (oklab(colour).l - from));
      double       last  = start;
      for (double d = start; from + side * d >= 0.0 && from + side * d <= 1.0;
           d += kLightnessStep) {
        const Rgb moved = atDistance(colour, background, d);
        if (!allowPure && isPure(moved))
          return last;
        if (contrastRatio(moved, background) >= need)
          return d;
        last = d;
      }
      return last;
    }

    // `colour` itself while it reaches `need` on `background`, otherwise
    // moved in lightness, away from the background, until it does.
    Rgb reaching(Rgb colour, Rgb background, double need, bool allowPure) {
      if (contrastRatio(colour, background) >= need)
        return colour;
      return atDistance(colour, background, floorDistance(colour, background, need, allowPure));
    }

    // The ANSI colours (all but `skip`) raised to `need` without merging:
    // each one's lightness distance from the background is mapped from the
    // span the palette covers onto the span between the distance its hue
    // needs and the farthest colour. Colours of one hue share that floor,
    // so a dim and a bright one keep their order and part of their spacing;
    // none moves toward the background.
    void raiseAnsi(std::array<Rgb, 16> &ansi, const std::array<Rgb, 16> &base, Rgb background,
                   double need, bool allowPure, std::optional<std::size_t> skip) {
      const double from     = oklab(background).l;
      const double side     = awayFrom(background);
      const auto   distance = [&](Rgb c) { return side * (oklab(c).l - from); };
      double       nearest = 1.0, farthest = 0.0;
      for (std::size_t i = 0; i < base.size(); ++i) {
        if (i == skip)
          continue;
        nearest  = std::min(nearest, distance(base[i]));
        farthest = std::max(farthest, distance(base[i]));
      }
      for (std::size_t i = 0; i < base.size(); ++i) {
        if (i == skip)
          continue;
        const double floor  = floorDistance(base[i], background, need, allowPure, true);
        const double d      = distance(base[i]);
        const double top    = std::max(farthest, floor);
        const double mapped = farthest > nearest
                                  ? floor + (d - nearest) * (top - floor) / (farthest - nearest)
                                  : floor;
        const double target = std::max(mapped, floor);
        if (target <= d && contrastRatio(base[i], background) >= need)
          continue;  // already readable and as far as the map asks
        Rgb moved = atDistance(base[i], background, std::max(target, d));
        if (!allowPure && isPure(moved))
          moved = atDistance(base[i], background,
                             floorDistance(base[i], background, need, allowPure));
        ansi[i] = moved;
      }
    }

    // The selection moved farther from the background, then back toward it
    // until the foreground reads on it.
    Rgb strongerSelection(const ThemePreset &base, Rgb background, Rgb foreground,
                          double need) {
      const Oklab  sel  = oklab(base.selection);
      const double from = oklab(background).l;
      const double gap  = (sel.l - oklab(base.background).l) * kSelectionBoost;
      const double step = gap > 0 ? -kLightnessStep : kLightnessStep;
      for (double l = std::clamp(from + gap, 0.0, 1.0); (l - from) * gap > 0; l += step) {
        const Rgb candidate = rgbFromOklab({l, sel.a, sel.b});
        if (contrastRatio(foreground, candidate) >= need)
          return candidate;
      }
      return background;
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
    return p.increasedContrast ? 7.0 : 4.5;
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

  Rgb rgbFromOklab(Oklab o) {
    o.l = std::clamp(o.l, 0.0, 1.0);
    Linear c = linearFromOklab(o);
    if (!c.inGamut()) {
      // Bisect the share of chroma that stays in gamut.
      double low = 0.0, high = 1.0;
      for (int i = 0; i < 32; ++i) {
        const double mid = (low + high) / 2;
        if (linearFromOklab({o.l, o.a * mid, o.b * mid}).inGamut())
          low = mid;
        else
          high = mid;
      }
      c = linearFromOklab({o.l, o.a * low, o.b * low});
    }
    return {encoded(c.r), encoded(c.g), encoded(c.b)};
  }

  ThemePreset withIncreasedContrast(const ThemePreset &p) {
    const bool   allowPure = hasPure(p);
    const double towardFg  = p.dark ? 1.0 : 0.0;
    const double need      = kIncreasedContrast;

    ThemePreset hc       = p;
    hc.increasedContrast = true;
    hc.separatorMix      = kStrongSeparatorMix;
    hc.noticeMix         = kStrongNoticeMix;
    hc.background        = pushed(p.background, 1.0 - towardFg, kBackgroundPush, allowPure);
    hc.foreground        = reaching(pushed(p.foreground, towardFg, kForegroundPush, allowPure),
                                    hc.background, need, allowPure);
    hc.muted             = reaching(p.muted, hc.background, need, allowPure);
    hc.accent            = reaching(p.accent, hc.background, need, allowPure);
    hc.cursor            = reaching(p.cursor, hc.background, need, allowPure);
    // ANSI black on a dark preset serves as a background and stays.
    raiseAnsi(hc.ansi, p.ansi, hc.background, need, allowPure,
              p.dark ? std::optional<std::size_t>(0) : std::nullopt);
    hc.selection = strongerSelection(p, hc.background, hc.foreground, need);
    return hc;
  }

  Rgb mix(Rgb a, Rgb b, double t) {
    const auto m = [t](std::uint8_t x, std::uint8_t y) {
      return static_cast<std::uint8_t>(std::lround(x + (y - x) * t));
    };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
  }

}  // namespace telnetica::config
