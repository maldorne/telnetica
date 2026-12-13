#include "app/theme.hpp"

namespace telnetica::app {

  wxColour Theme::resolve(const Color &c, bool fg, bool bold) const {
    switch (c.kind) {
    case Color::Kind::Default:
      return fg ? foreground : background;
    case Color::Kind::Rgb:
      return wxColour(c.r, c.g, c.b);
    case Color::Kind::Palette: {
      int i = c.index;
      if (i < 16) {
        if (fg && bold && boldIsBright && i < 8)
          i += 8;
        return ansi[static_cast<std::size_t>(i)];
      }
      if (i < 232) {
        static constexpr unsigned char levels[] = {0, 95, 135, 175, 215, 255};
        const int n = i - 16;
        return wxColour(levels[n / 36], levels[n / 6 % 6], levels[n % 6]);
      }
      const auto v = static_cast<unsigned char>(8 + (i - 232) * 10);
      return wxColour(v, v, v);
    }
    }
    return foreground;
  }

  Theme nightTheme() {
    Theme t;
    t.background       = wxColour(0x1B, 0x19, 0x17);
    t.foreground       = wxColour(0xD9, 0xD3, 0xC7);
    t.echo             = wxColour(0x8E, 0x87, 0x7B);
    t.system           = wxColour(0xA3, 0x9A, 0x8B);
    t.selection        = wxColour(0x3B, 0x37, 0x31);
    t.separator        = wxColour(0x2E, 0x2B, 0x27);
    t.noticeBackground = wxColour(0x34, 0x31, 0x2C);
    t.noticeForeground = wxColour(0xD9, 0xD3, 0xC7);
    t.ansi = {
        wxColour(0x2B, 0x28, 0x25), wxColour(0xE0, 0x6C, 0x67),
        wxColour(0x9B, 0xC0, 0x7A), wxColour(0xDD, 0xB4, 0x6B),
        wxColour(0x7E, 0xA2, 0xD8), wxColour(0xC5, 0x8F, 0xC8),
        wxColour(0x74, 0xBF, 0xBA), wxColour(0xCE, 0xC7, 0xBA),
        wxColour(0x6E, 0x67, 0x5D), wxColour(0xF0, 0x8F, 0x88),
        wxColour(0xB5, 0xD7, 0x95), wxColour(0xEC, 0xCC, 0x8C),
        wxColour(0xA0, 0xBD, 0xEA), wxColour(0xDA, 0xAB, 0xDB),
        wxColour(0x96, 0xD5, 0xD0), wxColour(0xF2, 0xED, 0xE3),
    };
    return t;
  }

}  // namespace telnetica::app
