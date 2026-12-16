#include "core/log/debug_log.hpp"

#include <ctime>
#include <mutex>
#include <system_error>
#include <utility>

#include "core/config/files.hpp"
#include "core/config/paths.hpp"

namespace telnetica::log {

  namespace fs = std::filesystem;

  namespace {

    std::mutex &guard() {
      static std::mutex m;
      return m;
    }

    std::shared_ptr<Sink> &current() {
      static std::shared_ptr<Sink> sink;
      return sink;
    }

    constexpr std::string_view kReplacement = "\xEF\xBF\xBD";  // U+FFFD

    // The code point of the well-formed UTF-8 sequence at the start of
    // `text` and its length, or length 0 when it is not well formed.
    std::pair<char32_t, std::size_t> decode(std::string_view text) {
      const auto byte = [&text](std::size_t i) {
        return static_cast<unsigned char>(text[i]);
      };
      const unsigned char lead = byte(0);
      std::size_t         size = 0;
      char32_t            cp   = 0;
      unsigned char       low  = 0x80;
      unsigned char       high = 0xBF;
      if (lead >= 0xC2 && lead <= 0xDF) {
        size = 2;
        cp   = lead & 0x1F;
      } else if (lead >= 0xE0 && lead <= 0xEF) {
        size = 3;
        cp   = lead & 0x0F;
        if (lead == 0xE0)
          low = 0xA0;  // no overlong forms
        if (lead == 0xED)
          high = 0x9F;  // no surrogates
      } else if (lead >= 0xF0 && lead <= 0xF4) {
        size = 4;
        cp   = lead & 0x07;
        if (lead == 0xF0)
          low = 0x90;
        if (lead == 0xF4)
          high = 0x8F;  // nothing past U+10FFFF
      } else {
        return {0, 0};
      }
      if (text.size() < size)
        return {0, 0};
      for (std::size_t i = 1; i < size; ++i) {
        const unsigned char b = byte(i);
        if (b < (i == 1 ? low : 0x80) || b > (i == 1 ? high : 0xBF))
          return {0, 0};
        cp = (cp << 6) | (b & 0x3F);
      }
      return {cp, size};
    }

    // Characters that would hide, reorder or break a log line.
    bool unsafe(char32_t cp) {
      return (cp >= 0x80 && cp <= 0x9F) || cp == 0x2028 || cp == 0x2029 ||
             cp == 0x200E || cp == 0x200F || (cp >= 0x202A && cp <= 0x202E) ||
             (cp >= 0x2066 && cp <= 0x2069);
    }

  }  // namespace

  void setSink(std::shared_ptr<Sink> sink) {
    std::lock_guard lock(guard());
    current() = std::move(sink);
  }

  void write(std::string_view category, std::string_view message) {
    std::lock_guard lock(guard());
    if (current())
      current()->write(
          formatLine(std::chrono::system_clock::now(), category, message));
  }

  std::string formatLine(std::chrono::system_clock::time_point time,
                         std::string_view category, std::string_view message) {
    const std::time_t t = std::chrono::system_clock::to_time_t(time);
    std::tm           utc{};
#ifdef _WIN32
    gmtime_s(&utc, &t);
#else
    gmtime_r(&t, &utc);
#endif
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", &utc);
    std::string line = std::string(stamp) + " " + std::string(category) + ": ";
    while (!message.empty()) {
      const auto c = static_cast<unsigned char>(message[0]);
      if (c < 0x80) {
        line.push_back(c < 0x20 || c == 0x7F ? ' ' : static_cast<char>(c));
        message.remove_prefix(1);
        continue;
      }
      const auto [cp, size] = decode(message);
      if (size == 0 || unsafe(cp)) {
        line += kReplacement;
        message.remove_prefix(size == 0 ? 1 : size);
        continue;
      }
      line += message.substr(0, size);
      message.remove_prefix(size);
    }
    return line;
  }

  RotatingFile::RotatingFile(fs::path file, std::uintmax_t maxBytes, int keep)
      : file_(std::move(file)), maxBytes_(maxBytes), keep_(keep) {
    open();
  }

  void RotatingFile::open() {
    std::error_code ec;
    size_ = 0;
    out_.clear();
    if (!config::ensureFile(file_, config::FileAccess::Private))
      return;  // out_ stays closed, so nothing is written
    out_.open(file_, std::ios::binary | std::ios::app);
    size_ = fs::file_size(file_, ec);
    if (ec)
      size_ = 0;
  }

  fs::path RotatingFile::numbered(int n) const {
    fs::path p = file_;
    p.replace_filename(config::pathFromUtf8(config::pathToUtf8(file_.stem()) + "." +
                                            std::to_string(n) +
                                            config::pathToUtf8(file_.extension())));
    return p;
  }

  bool RotatingFile::shift() {
    std::error_code ec;
    fs::remove(numbered(keep_), ec);
    if (ec)
      return false;
    for (int n = keep_ - 1; n >= 0; --n) {
      const fs::path from = n == 0 ? file_ : numbered(n);
      if (!fs::exists(fs::symlink_status(from, ec)))
        continue;  // missing ones are fine
      fs::rename(from, numbered(n + 1), ec);
      if (ec)
        return false;
    }
    return true;
  }

  void RotatingFile::rotate() {
    out_.close();
    if (!shift())
      rotating_ = false;  // keep appending rather than retry on every line
    open();
  }

  void RotatingFile::write(std::string_view line) {
    if (rotating_ && size_ > 0 && size_ + line.size() + 1 > maxBytes_)
      rotate();
    if (!out_.is_open() || !out_)
      return;
    out_ << line << '\n';
    out_.flush();
    size_ += line.size() + 1;
  }

}  // namespace telnetica::log
