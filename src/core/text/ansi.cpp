#include "core/text/ansi.hpp"

#include <algorithm>
#include <vector>

namespace telnetica {

  namespace {

    constexpr std::size_t maxParams = 64;

    std::uint8_t channel(int v) {
      return static_cast<std::uint8_t>(std::clamp(v, 0, 255));
    }

    bool validChannel(int v) {
      return v >= 0 && v <= 255;
    }

    // Colon form, one group: 38:5:n, 38:2:cs:r:g:b or 38:2:r:g:b.
    bool colonColor(const std::vector<int> &g, Color &out) {
      if (g.size() >= 3 && g[1] == 5) {
        if (!validChannel(g[2]))
          return false;
        out = Color::palette(channel(g[2]));
        return true;
      }
      if (g[1] == 2 && g.size() >= 5) {
        const std::size_t at = g.size() >= 6 ? 3 : 2;
        if (!validChannel(g[at]) || !validChannel(g[at + 1]) ||
            !validChannel(g[at + 2]))
          return false;
        out = Color::rgb(channel(g[at]), channel(g[at + 1]), channel(g[at + 2]));
        return true;
      }
      return false;
    }

    // Semicolon form: 38;5;n or 38;2;r;g;b. `rest` holds the values after
    // 38/48/58; `used` says how many were consumed, valid or not.
    bool semicolonColor(const std::vector<int> &rest, Color &out,
                        std::size_t &used) {
      used = 0;
      if (rest.empty())
        return false;
      if (rest[0] == 5) {
        used = std::min<std::size_t>(rest.size(), 2);
        if (rest.size() < 2 || !validChannel(rest[1]))
          return false;
        out = Color::palette(channel(rest[1]));
        return true;
      }
      if (rest[0] == 2) {
        used = std::min<std::size_t>(rest.size(), 4);
        if (rest.size() < 4 || !validChannel(rest[1]) ||
            !validChannel(rest[2]) || !validChannel(rest[3]))
          return false;
        out = Color::rgb(channel(rest[1]), channel(rest[2]), channel(rest[3]));
        return true;
      }
      return false;
    }

    bool isPrivate(const std::string &params) {
      return params.find_first_of("<=>?") != std::string::npos;
    }

  }  // namespace

  void AnsiParser::reset() {
    state_           = State::Ground;
    params_.clear();
    csiIntermediate_ = false;
    paramsOverflow_  = false;
    style_           = {};
  }

  void AnsiParser::feed(std::string_view text, AnsiSink &sink) {
    std::size_t runStart = 0;
    bool        inRun    = false;
    auto        flush    = [&](std::size_t end) {
      if (inRun && end > runStart)
        sink.print(text.substr(runStart, end - runStart), style_);
      inRun = false;
    };

    std::size_t i = 0;
    while (i < text.size()) {
      const auto c       = static_cast<unsigned char>(text[i]);
      bool       advance = true;
      switch (state_) {
      case State::Ground:
        if (c == 0x1B) {
          flush(i);
          state_ = State::Escape;
        } else if (c < 0x20 || c == 0x7F) {
          flush(i);
          sink.control(static_cast<char>(c), style_);
        } else if (!inRun) {
          inRun    = true;
          runStart = i;
        }
        break;
      case State::Escape:
        if (c == 0x18 || c == 0x1A) {
          state_ = State::Ground;
        } else if (c == 0x1B) {
          // stays: a fresh escape
        } else if (c < 0x20) {
          sink.control(static_cast<char>(c), style_);
        } else if (c >= 0x80) {
          state_  = State::Ground;  // not part of a sequence: read it again
          advance = false;
        } else if (c == '[') {
          params_.clear();
          paramsOverflow_  = false;
          csiIntermediate_ = false;
          state_           = State::Csi;
        } else if (c == ']' || c == 'P' || c == 'X' || c == '^' || c == '_') {
          state_ = State::String;
        } else if (c >= 0x20 && c <= 0x2F) {
          state_ = State::EscapeIntermediate;
        } else {
          state_ = State::Ground;  // two-byte sequence or garbage: dropped
        }
        break;
      case State::EscapeIntermediate:
        if (c == 0x18 || c == 0x1A) {
          state_ = State::Ground;
        } else if (c == 0x1B) {
          state_ = State::Escape;
        } else if (c < 0x20) {
          sink.control(static_cast<char>(c), style_);
        } else if (c >= 0x80) {
          state_  = State::Ground;
          advance = false;
        } else if (c > 0x2F) {
          state_ = State::Ground;
        }
        break;
      case State::Csi:
        if (c == 0x18 || c == 0x1A) {
          state_ = State::Ground;
        } else if (c >= 0x30 && c <= 0x3F) {
          if (params_.size() < maxParams)
            params_.push_back(static_cast<char>(c));
          else
            paramsOverflow_ = true;
        } else if (c >= 0x20 && c <= 0x2F) {
          csiIntermediate_ = true;
        } else if (c >= 0x40 && c <= 0x7E) {
          if (c == 'm' && !csiIntermediate_ && !paramsOverflow_ &&
              !isPrivate(params_))
            applySgr();
          state_ = State::Ground;
        } else if (c == 0x1B) {
          state_ = State::Escape;
        } else if (c < 0x20) {
          sink.control(static_cast<char>(c), style_);  // executed in place
        } else {
          state_  = State::Ground;  // not part of a sequence: read it again
          advance = false;
        }
        break;
      case State::String:
        if (c == 0x07)
          state_ = State::Ground;
        else if (c == 0x18 || c == 0x1A)
          state_ = State::Ground;
        else if (c == 0x1B)
          state_ = State::StringEscape;
        break;
      case State::StringEscape:
        if (c == '\\') {
          state_ = State::Ground;
        } else if (c == 0x18 || c == 0x1A) {
          state_ = State::Ground;
        } else {
          state_  = State::Escape;
          advance = false;
        }
        break;
      }
      if (advance)
        ++i;
    }
    flush(text.size());
  }

  void AnsiParser::applySgr() {
    // ';' separates parameters; ':' separates sub-parameters within one.
    std::vector<std::vector<int>> groups;
    std::vector<int>              group;
    int                           value = -1;
    auto endValue = [&] {
      group.push_back(value < 0 ? 0 : value);
      value = -1;
    };
    for (const char c : params_) {
      if (c >= '0' && c <= '9') {
        value = std::min((value < 0 ? 0 : value) * 10 + (c - '0'), 65535);
      } else if (c == ':') {
        endValue();
      } else if (c == ';') {
        endValue();
        groups.push_back(std::move(group));
        group.clear();
      }
    }
    endValue();
    groups.push_back(std::move(group));

    for (std::size_t i = 0; i < groups.size(); ++i) {
      const auto &g = groups[i];
      const int   p = g[0];
      if (p == 38 || p == 48 || p == 58) {
        Color color;
        bool  ok;
        if (g.size() > 1) {
          ok = colonColor(g, color);
        } else {
          std::vector<int> rest;
          for (std::size_t j = i + 1; j < groups.size(); ++j)
            rest.push_back(groups[j][0]);
          std::size_t used = 0;
          ok               = semicolonColor(rest, color, used);
          i += used;
        }
        if (ok && p != 58)
          (p == 38 ? style_.fg : style_.bg) = color;
        continue;
      }
      if (p == 4 && g.size() > 1) {
        if (g[1] == 0)
          style_.attrs &= ~attr::Underline;
        else
          style_.attrs |= attr::Underline;
        continue;
      }
      switch (p) {
      case 0:
        style_ = {};
        break;
      case 1:
        style_.attrs |= attr::Bold;
        break;
      case 2:
        style_.attrs |= attr::Dim;
        break;
      case 3:
        style_.attrs |= attr::Italic;
        break;
      case 4:
      case 21:
        style_.attrs |= attr::Underline;
        break;
      case 5:
      case 6:
        style_.attrs |= attr::Blink;
        break;
      case 7:
        style_.attrs |= attr::Reverse;
        break;
      case 8:
        style_.attrs |= attr::Conceal;
        break;
      case 9:
        style_.attrs |= attr::Strike;
        break;
      case 22:
        style_.attrs &= ~(attr::Bold | attr::Dim);
        break;
      case 23:
        style_.attrs &= ~attr::Italic;
        break;
      case 24:
        style_.attrs &= ~attr::Underline;
        break;
      case 25:
        style_.attrs &= ~attr::Blink;
        break;
      case 27:
        style_.attrs &= ~attr::Reverse;
        break;
      case 28:
        style_.attrs &= ~attr::Conceal;
        break;
      case 29:
        style_.attrs &= ~attr::Strike;
        break;
      case 59:
        break;
      case 39:
        style_.fg = {};
        break;
      case 49:
        style_.bg = {};
        break;
      default:
        if (p >= 30 && p <= 37)
          style_.fg = Color::palette(static_cast<std::uint8_t>(p - 30));
        else if (p >= 40 && p <= 47)
          style_.bg = Color::palette(static_cast<std::uint8_t>(p - 40));
        else if (p >= 90 && p <= 97)
          style_.fg = Color::palette(static_cast<std::uint8_t>(p - 90 + 8));
        else if (p >= 100 && p <= 107)
          style_.bg = Color::palette(static_cast<std::uint8_t>(p - 100 + 8));
        break;
      }
    }
  }

}  // namespace telnetica
