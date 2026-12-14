#include "core/log/debug_log.hpp"

#include <ctime>
#include <mutex>
#include <system_error>
#include <utility>

#include "core/config/files.hpp"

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
    for (const char c : message)
      line.push_back(static_cast<unsigned char>(c) < 0x20 || c == 0x7F ? ' '
                                                                       : c);
    return line;
  }

  RotatingFile::RotatingFile(fs::path file, std::uintmax_t maxBytes, int keep)
      : file_(std::move(file)), maxBytes_(maxBytes), keep_(keep) {
    open();
  }

  void RotatingFile::open() {
    std::error_code ec;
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
    p.replace_filename(file_.stem().string() + "." + std::to_string(n) +
                       file_.extension().string());
    return p;
  }

  void RotatingFile::rotate() {
    out_.close();
    std::error_code ec;
    fs::remove(numbered(keep_), ec);
    for (int n = keep_ - 1; n >= 1; --n)
      fs::rename(numbered(n), numbered(n + 1), ec);  // missing ones are fine
    fs::rename(file_, numbered(1), ec);
    open();
  }

  void RotatingFile::write(std::string_view line) {
    if (size_ > 0 && size_ + line.size() + 1 > maxBytes_)
      rotate();
    if (!out_.is_open() || !out_)
      return;
    out_ << line << '\n';
    out_.flush();
    size_ += line.size() + 1;
  }

}  // namespace telnetica::log
