#include "core/text/scrollback.hpp"

#include <algorithm>
#include <cassert>
#include <utility>

#include "core/encoding/encoding.hpp"
#include "core/encoding/utf8.hpp"

namespace telnetica {

  int displayWidth(std::string_view text) {
    int         width = 0;
    std::size_t pos   = 0;
    while (pos < text.size())
      width += encoding::charWidth(utf8::next(text, pos));
    return width;
  }

  std::vector<std::uint32_t> wrapRows(std::string_view text, int columns) {
    columns = std::max(columns, 1);
    std::vector<std::uint32_t> rows{0};
    std::size_t                rowStart  = 0;
    std::size_t                lastBreak = std::string_view::npos;
    int                        column    = 0;
    bool                       inkSeen   = false;
    std::size_t                pos       = 0;
    while (pos < text.size()) {
      const std::size_t at = pos;
      const char32_t    cp = utf8::next(text, pos);
      const int         w  = encoding::charWidth(cp);
      if (column + w > columns && at > rowStart) {
        if (cp == U' ') {
          // A space at the edge hangs off the row.
          rows.push_back(static_cast<std::uint32_t>(pos));
          rowStart  = pos;
          lastBreak = std::string_view::npos;
          column    = 0;
          inkSeen   = false;
          continue;
        }
        std::size_t start = at;
        int         tail  = 0;
        if (lastBreak != std::string_view::npos && lastBreak > rowStart) {
          tail = displayWidth(text.substr(lastBreak, at - lastBreak));
          if (tail + w <= columns) {
            start = lastBreak;
          } else {
            tail = 0;
          }
        }
        rows.push_back(static_cast<std::uint32_t>(start));
        rowStart  = start;
        lastBreak = std::string_view::npos;
        column    = start == at ? 0 : tail;
        inkSeen   = start != at && tail > 0;
      }
      column += w;
      if (cp == U' ') {
        // A break right after leading spaces would leave a blank row.
        if (inkSeen)
          lastBreak = pos;
      } else if (w > 0) {
        inkSeen = true;
      }
    }
    return rows;
  }

  Scrollback::Scrollback(std::size_t capacity, int columns)
      : capacity_(capacity), columns_(std::max(columns, 1)) {}

  Scrollback::Entry Scrollback::wrap(StyledLine line,
                                     std::uint64_t firstRow) const {
    Entry e;
    e.starts   = wrapRows(line.text, columns_);
    e.line     = std::move(line);
    e.firstRow = firstRow;
    return e;
  }

  void Scrollback::append(StyledLine line) {
    partial_.reset();
    Entry e = wrap(std::move(line), committedEndRow_);
    committedEndRow_ += e.starts.size();
    lines_.push_back(std::move(e));
    while (lines_.size() > capacity_) {
      lines_.pop_front();
      ++firstSeq_;
    }
  }

  void Scrollback::setCapacity(std::size_t lines) {
    capacity_ = std::max<std::size_t>(lines, 1);
    while (lines_.size() > capacity_) {
      lines_.pop_front();
      ++firstSeq_;
    }
  }

  void Scrollback::setPartial(StyledLine line) {
    if (line.text.empty() && line.flags == 0) {
      partial_.reset();
      return;
    }
    partial_ = wrap(std::move(line), committedEndRow_);
  }

  void Scrollback::commitPartial() {
    if (!partial_)
      return;
    StyledLine line = std::move(partial_->line);
    partial_.reset();
    append(std::move(line));
  }

  void Scrollback::setColumns(int columns) {
    columns = std::max(columns, 1);
    if (columns == columns_)
      return;
    columns_          = columns;
    std::uint64_t row = firstRow();
    for (auto &e : lines_) {
      e.starts   = wrapRows(e.line.text, columns_);
      e.firstRow = row;
      row += e.starts.size();
    }
    committedEndRow_ = row;
    if (partial_) {
      partial_->starts   = wrapRows(partial_->line.text, columns_);
      partial_->firstRow = row;
    }
  }

  std::uint64_t Scrollback::endSeq() const {
    return firstSeq_ + lines_.size() + (partial_ ? 1 : 0);
  }

  bool Scrollback::containsSeq(std::uint64_t seq) const {
    return seq >= firstSeq_ && seq < endSeq();
  }

  bool Scrollback::containsRow(std::uint64_t absoluteRow) const {
    return absoluteRow >= firstRow() && absoluteRow < endRow();
  }

  const Scrollback::Entry &Scrollback::entry(std::uint64_t seq) const {
    assert(containsSeq(seq));
    const std::uint64_t index = seq - firstSeq_;
    if (index == lines_.size())
      return *partial_;
    return lines_[index];
  }

  const StyledLine &Scrollback::line(std::uint64_t seq) const {
    return entry(seq).line;
  }

  std::uint64_t Scrollback::firstRow() const {
    return lines_.empty() ? committedEndRow_ : lines_.front().firstRow;
  }

  std::uint64_t Scrollback::endRow() const {
    return committedEndRow_ + (partial_ ? partial_->starts.size() : 0);
  }

  Scrollback::Row Scrollback::row(std::uint64_t absoluteRow) const {
    assert(containsRow(absoluteRow));
    const Entry  *e;
    std::uint64_t seq;
    if (absoluteRow >= committedEndRow_) {
      e   = &*partial_;
      seq = firstSeq_ + lines_.size();
    } else {
      const auto it = std::upper_bound(
          lines_.begin(), lines_.end(), absoluteRow,
          [](std::uint64_t r, const Entry &x) { return r < x.firstRow; });
      e   = &*std::prev(it);
      seq = firstSeq_ + static_cast<std::uint64_t>(
                            std::prev(it) - lines_.begin());
    }
    const auto index = static_cast<std::size_t>(absoluteRow - e->firstRow);
    const auto begin = e->starts[index];
    const auto end   = index + 1 < e->starts.size()
                           ? e->starts[index + 1]
                           : static_cast<std::uint32_t>(e->line.text.size());
    return {seq, begin, end};
  }

  std::uint64_t Scrollback::firstRowOf(std::uint64_t seq) const {
    return entry(seq).firstRow;
  }

  std::uint64_t Scrollback::rowAt(std::uint64_t seq,
                                  std::uint32_t offset) const {
    const Entry &e  = entry(seq);
    const auto   it = std::upper_bound(e.starts.begin(), e.starts.end(), offset);
    return e.firstRow + static_cast<std::uint64_t>(it - e.starts.begin()) - 1;
  }

}  // namespace telnetica
