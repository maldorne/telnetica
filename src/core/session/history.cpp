#include "core/session/history.hpp"

#include <utility>

namespace telnetica {

  History::History(std::size_t capacity) : capacity_(capacity) {}

  void History::add(std::string entry) {
    if (!entry.empty() && (entries_.empty() || entries_.back() != entry)) {
      entries_.push_back(std::move(entry));
      while (entries_.size() > capacity_)
        entries_.pop_front();
    }
    cursor_ = entries_.size();
    draft_.clear();
  }

  void History::replace(std::vector<std::string> entries) {
    entries_.clear();
    for (auto &entry : entries)
      if (!entry.empty())
        entries_.push_back(std::move(entry));
    while (entries_.size() > capacity_)
      entries_.pop_front();
    cursor_ = entries_.size();
    draft_.clear();
  }

  std::optional<std::string> History::previous(std::string_view current) {
    if (cursor_ == entries_.size())
      draft_ = std::string(current);
    if (cursor_ == 0)
      return std::nullopt;
    --cursor_;
    return entries_[cursor_];
  }

  std::optional<std::string> History::next() {
    if (cursor_ >= entries_.size())
      return std::nullopt;
    ++cursor_;
    if (cursor_ == entries_.size())
      return draft_;
    return entries_[cursor_];
  }

}  // namespace telnetica
