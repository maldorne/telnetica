#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

#include "core/text/ansi.hpp"
#include "core/text/style.hpp"

namespace telnetica {

  class LineBuilder final : public AnsiSink {
  public:
    explicit LineBuilder(std::size_t maxLineBytes = 16384);

    void print(std::string_view text, const Style &style) override;
    void control(char c, const Style &style) override;

    // GA or EOR arrived: the partial line is a prompt. The next text
    // starts a new line.
    void endPrompt();

    // The user sent `text`: it is appended to the partial line in the echo
    // colour and the line ends.
    void echo(std::string_view text);

    std::vector<StyledLine> takeLines();

    const StyledLine &partial() const {
      return partial_;
    }

    bool     takePartialChanged();
    unsigned takeBells();

  private:
    void append(std::string_view text, const Style &style, RunSource source);
    void endLine();
    void startText();

    std::vector<StyledLine> done_;
    StyledLine              partial_;
    std::size_t             column_         = 0;
    std::size_t             maxLineBytes_;
    unsigned                bells_          = 0;
    bool                    partialChanged_ = false;
    bool                    afterCr_        = false;
    bool                    afterLf_        = false;
  };

}  // namespace telnetica
