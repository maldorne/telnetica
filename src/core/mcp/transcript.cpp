#include "core/mcp/transcript.hpp"

#include <algorithm>
#include <utility>

namespace telnetica::mcp {

  Transcript::Transcript(std::size_t capacity)
      : capacity_(std::max<std::size_t>(capacity, 1)) {}

  void Transcript::append(std::string line) {
    const std::lock_guard lock(mutex_);
    partial_.clear();
    lines_.push_back(std::move(line));
    trim();
  }

  void Transcript::setPartial(std::string line) {
    const std::lock_guard lock(mutex_);
    partial_ = std::move(line);
  }

  void Transcript::commitPartial() {
    const std::lock_guard lock(mutex_);
    if (partial_.empty())
      return;
    lines_.push_back(std::move(partial_));
    partial_.clear();
    trim();
  }

  void Transcript::setConnected(bool connected) {
    const std::lock_guard lock(mutex_);
    connected_ = connected;
  }

  bool Transcript::connected() const {
    const std::lock_guard lock(mutex_);
    return connected_;
  }

  void Transcript::trim() {
    while (lines_.size() > capacity_) {
      lines_.pop_front();
      ++first_;
    }
  }

  Transcript::Snapshot Transcript::since(std::uint64_t from) const {
    const std::lock_guard lock(mutex_);
    Snapshot              s;
    s.end         = first_ + lines_.size();
    s.first       = std::clamp(from, first_, s.end);
    s.partial     = partial_;
    const auto at = static_cast<std::ptrdiff_t>(s.first - first_);
    s.lines.assign(lines_.begin() + at, lines_.end());
    return s;
  }

  Transcript::Snapshot Transcript::last(std::size_t count) const {
    const std::lock_guard lock(mutex_);
    Snapshot              s;
    s.end     = first_ + lines_.size();
    s.partial = count > 0 ? partial_ : std::string();
    if (!s.partial.empty())
      --count;
    const std::size_t n = std::min(count, lines_.size());
    s.first             = s.end - n;
    s.lines.assign(lines_.end() - static_cast<std::ptrdiff_t>(n), lines_.end());
    return s;
  }

  std::uint64_t Transcript::end() const {
    const std::lock_guard lock(mutex_);
    return first_ + lines_.size();
  }

  std::string keepTail(std::string text, std::size_t maxBytes, bool *cut) {
    if (cut)
      *cut = text.size() > maxBytes;
    if (text.size() <= maxBytes)
      return text;
    std::size_t start = text.size() - maxBytes;
    // Never inside a character: continuation bytes are 10xxxxxx.
    while (start < text.size() &&
           (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80)
      ++start;
    return text.substr(start);
  }

}  // namespace telnetica::mcp
