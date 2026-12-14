#pragma once

#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace telnetica {

  // Commands typed in one session, newest last, for Up and Down.
  class History {
  public:
    static constexpr std::size_t kDefaultCapacity = 500;

    explicit History(std::size_t capacity = kDefaultCapacity);

    // Stores a command; ignores empty ones and a repeat of the newest.
    void add(std::string entry);

    // Replaces every entry (oldest first), e.g. with a saved history. Empty
    // entries are skipped; only the newest `capacity` are kept.
    void replace(std::vector<std::string> entries);

    // Up: the entry before the cursor. `current` is the text being edited,
    // kept so Down past the newest entry gives it back.
    std::optional<std::string> previous(std::string_view current);

    // Down: the entry after the cursor, or the kept draft past the newest.
    std::optional<std::string> next();

    std::size_t capacity() const {
      return capacity_;
    }

    const std::deque<std::string> &entries() const {
      return entries_;
    }

  private:
    std::deque<std::string> entries_;
    std::size_t             capacity_;
    std::size_t             cursor_ = 0;  // == size(): editing the draft
    std::string             draft_;
  };

}  // namespace telnetica
