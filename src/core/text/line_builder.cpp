#include "core/text/line_builder.hpp"

#include <string>
#include <utility>

#include "core/encoding/encoding.hpp"
#include "core/encoding/utf8.hpp"

namespace telnetica {

  LineBuilder::LineBuilder(std::size_t maxLineBytes)
      : maxLineBytes_(maxLineBytes) {}

  void LineBuilder::startText() {
    afterCr_ = false;
    afterLf_ = false;
    if (partial_.flags & StyledLine::Prompt)
      endLine();
  }

  void LineBuilder::print(std::string_view text, const Style &style) {
    startText();
    std::size_t start = 0;
    std::size_t pos   = 0;
    while (pos < text.size()) {
      const std::size_t at = pos;
      const char32_t    cp = utf8::next(text, pos);
      if (cp >= 0x80 && cp < 0xA0) {  // C1 control
        append(text.substr(start, at - start), style, RunSource::Server);
        start = pos;
        continue;
      }
      column_ += static_cast<std::size_t>(encoding::charWidth(cp));
      if (partial_.text.size() + (pos - start) >= maxLineBytes_) {
        append(text.substr(start, pos - start), style, RunSource::Server);
        start = pos;
        endLine();
      }
    }
    append(text.substr(start), style, RunSource::Server);
  }

  void LineBuilder::control(char c, const Style &style) {
    switch (c) {
    case '\n':
      if (afterCr_) {
        afterCr_ = false;
        return;
      }
      endLine();
      afterLf_ = true;
      return;
    case '\r':
      if (afterLf_) {
        afterLf_ = false;
        return;
      }
      endLine();
      afterCr_ = true;
      return;
    case '\t': {
      startText();
      const std::size_t spaces = 8 - column_ % 8;
      append(std::string(spaces, ' '), style, RunSource::Server);
      column_ += spaces;
      return;
    }
    case '\a':
      ++bells_;
      return;
    default:
      return;
    }
  }

  void LineBuilder::endPrompt() {
    if (partial_.text.empty())
      return;
    partial_.flags |= StyledLine::Prompt;
    partialChanged_ = true;
  }

  void LineBuilder::echo(std::string_view text) {
    afterCr_ = false;
    afterLf_ = false;
    append(text, Style{}, RunSource::Echo);
    partial_.flags |= StyledLine::LocalEcho;
    endLine();
  }

  void LineBuilder::append(std::string_view text, const Style &style,
                           RunSource source) {
    if (text.empty())
      return;
    auto      &runs  = partial_.runs;
    const auto start = static_cast<std::uint32_t>(partial_.text.size());
    if (!runs.empty() && runs.back().style == style &&
        runs.back().source == source &&
        runs.back().start + runs.back().length == start) {
      runs.back().length += static_cast<std::uint32_t>(text.size());
    } else {
      runs.push_back(
          {start, static_cast<std::uint32_t>(text.size()), style, source});
    }
    partial_.text.append(text);
    partialChanged_ = true;
  }

  void LineBuilder::endLine() {
    done_.push_back(std::move(partial_));
    partial_        = StyledLine{};
    column_         = 0;
    partialChanged_ = true;
  }

  std::vector<StyledLine> LineBuilder::takeLines() {
    return std::exchange(done_, {});
  }

  bool LineBuilder::takePartialChanged() {
    return std::exchange(partialChanged_, false);
  }

  unsigned LineBuilder::takeBells() {
    return std::exchange(bells_, 0u);
  }

}  // namespace telnetica
