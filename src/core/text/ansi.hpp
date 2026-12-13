#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "core/text/style.hpp"

namespace telnetica {

  class AnsiSink {
  public:
    virtual ~AnsiSink() = default;
    // Printable text (complete UTF-8) in the current style.
    virtual void print(std::string_view text, const Style &style) = 0;
    // A C0 control character or DEL.
    virtual void control(char c, const Style &style) = 0;
  };

  // Escape sequence parser over decoded text. Input must arrive in whole
  // code points; sequences may be split anywhere.
  class AnsiParser {
  public:
    void feed(std::string_view text, AnsiSink &sink);
    void reset();

    const Style &style() const {
      return style_;
    }

  private:
    enum class State : std::uint8_t {
      Ground,
      Escape,
      EscapeIntermediate,
      Csi,
      String,
      StringEscape
    };

    void applySgr();

    State       state_ = State::Ground;
    std::string params_;
    bool        csiIntermediate_ = false;
    bool        paramsOverflow_  = false;
    Style       style_;
  };

}  // namespace telnetica
