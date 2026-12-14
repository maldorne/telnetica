#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string_view>
#include <vector>

#include "core/text/style.hpp"

namespace telnetica {

  // Byte offsets where each display row of `text` starts when wrapped at
  // `columns`. Breaks after the last space in a row when there is one,
  // otherwise between characters. Always at least {0}.
  std::vector<std::uint32_t> wrapRows(std::string_view text, int columns);

  // Display columns of UTF-8 text.
  int displayWidth(std::string_view text);

  // Lines on display: committed lines plus the partial line, each wrapped.
  // Lines are numbered by sequence and rows by absolute row; numbers keep
  // growing as old lines are evicted, so a saved position stays valid until
  // its line is gone.
  class Scrollback {
  public:
    struct Row {
      std::uint64_t seq;
      std::uint32_t begin;  // byte range within the line
      std::uint32_t end;
    };

    explicit Scrollback(std::size_t capacity = 20000, int columns = 80);

    // Adds a completed line. Drops the partial line: the session sends it
    // again whenever it changes.
    void append(StyledLine line);

    // Replaces the partial line; an empty one removes it.
    void setPartial(StyledLine line);

    // Makes the partial line a committed one (on disconnect).
    void commitPartial();

    void setColumns(int columns);

    // Keeps at most `lines` committed lines (at least one), dropping the
    // oldest at once.
    void setCapacity(std::size_t lines);

    int columns() const {
      return columns_;
    }

    std::uint64_t firstSeq() const {
      return firstSeq_;
    }

    // One past the last line, the partial line included.
    std::uint64_t endSeq() const;

    std::size_t lineCount() const {
      return lines_.size();
    }

    bool hasPartial() const {
      return partial_.has_value();
    }

    // The accessors below require their argument to be inside the stored
    // range: check with containsSeq / containsRow first, since eviction
    // makes older numbers invalid. Out-of-range use is a precondition
    // violation (asserted in debug builds).
    bool containsSeq(std::uint64_t seq) const;
    bool containsRow(std::uint64_t absoluteRow) const;

    const StyledLine &line(std::uint64_t seq) const;
    std::uint64_t     firstRow() const;
    std::uint64_t     endRow() const;
    Row               row(std::uint64_t absoluteRow) const;
    std::uint64_t     firstRowOf(std::uint64_t seq) const;
    std::uint64_t     rowAt(std::uint64_t seq, std::uint32_t offset) const;

  private:
    struct Entry {
      StyledLine                 line;
      std::vector<std::uint32_t> starts;
      std::uint64_t              firstRow = 0;
    };

    const Entry &entry(std::uint64_t seq) const;
    Entry        wrap(StyledLine line, std::uint64_t firstRow) const;

    std::deque<Entry>    lines_;
    std::optional<Entry> partial_;
    std::size_t          capacity_;
    int                  columns_;
    std::uint64_t        firstSeq_        = 0;
    std::uint64_t        committedEndRow_ = 0;
  };

}  // namespace telnetica
