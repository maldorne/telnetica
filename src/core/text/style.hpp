#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace telnetica {

  struct Color {
    enum class Kind : std::uint8_t {
      Default,
      Palette,
      Rgb
    };

    Kind         kind  = Kind::Default;
    std::uint8_t index = 0;  // Palette: 0..255
    std::uint8_t r = 0, g = 0, b = 0;

    static Color palette(std::uint8_t i) {
      return {Kind::Palette, i};
    }

    static Color rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
      return {Kind::Rgb, 0, r, g, b};
    }

    bool operator==(const Color &) const = default;
  };

  namespace attr {
    inline constexpr std::uint16_t Bold      = 1 << 0;
    inline constexpr std::uint16_t Dim       = 1 << 1;
    inline constexpr std::uint16_t Italic    = 1 << 2;
    inline constexpr std::uint16_t Underline = 1 << 3;
    inline constexpr std::uint16_t Blink     = 1 << 4;  // stored, never animated
    inline constexpr std::uint16_t Reverse   = 1 << 5;
    inline constexpr std::uint16_t Conceal   = 1 << 6;
    inline constexpr std::uint16_t Strike    = 1 << 7;
  }  // namespace attr

  struct Style {
    Color         fg;
    Color         bg;
    std::uint16_t attrs = 0;
    bool          operator==(const Style &) const = default;
  };

  // Who wrote a run: the server, the user's own command shown back, or the
  // client itself.
  enum class RunSource : std::uint8_t {
    Server,
    Echo,
    System
  };

  // A stretch of a line's text, as byte offsets into its UTF-8.
  struct StyleRun {
    std::uint32_t start  = 0;
    std::uint32_t length = 0;
    Style         style;
    RunSource     source = RunSource::Server;
    bool          operator==(const StyleRun &) const = default;
  };

  struct StyledLine {
    enum Flag : std::uint8_t {
      Prompt    = 1,  // ended by GA/EOR rather than a newline
      LocalEcho = 2,  // carries the user's command
      System    = 4,  // written by the client
    };

    std::string           text;
    std::vector<StyleRun> runs;
    std::uint8_t          flags = 0;
    bool                  operator==(const StyledLine &) const = default;
  };

}  // namespace telnetica
