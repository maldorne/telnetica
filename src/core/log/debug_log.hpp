#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>

// The debug log: what the client did, for diagnosing problems. Never game
// text, never anything the user typed.
namespace telnetica::log {

  class Sink {
  public:
    virtual ~Sink()                           = default;
    virtual void write(std::string_view line) = 0;
  };

  // Where lines go; nothing is written while there is no sink. Thread-safe.
  void setSink(std::shared_ptr<Sink> sink);

  // One line: UTC time, category, message. Thread-safe.
  void write(std::string_view category, std::string_view message);

  // "2026-12-14T09:05:07Z session: connected". ASCII control characters
  // become spaces so a line is always one line; C1 controls, line and
  // paragraph separators, bidi controls and invalid UTF-8 become U+FFFD.
  std::string formatLine(std::chrono::system_clock::time_point time,
                         std::string_view category, std::string_view message);

  // A file that is renamed to <stem>.1<ext> when it would pass `maxBytes`;
  // older files move up to <stem>.<keep><ext> and the oldest is dropped.
  // The file is private to the owner (0600, folders made for it 0700). A line
  // longer than `maxBytes` is written whole. When the file cannot be opened,
  // lines are dropped; when the old files cannot be moved, rotation stops and
  // the file keeps growing, so nothing already written is lost.
  class RotatingFile final : public Sink {
  public:
    explicit RotatingFile(std::filesystem::path file,
                          std::uintmax_t maxBytes = 1 << 20, int keep = 2);
    void write(std::string_view line) override;

  private:
    void                  open();
    void                  rotate();
    bool                  shift();
    std::filesystem::path numbered(int n) const;

    std::filesystem::path file_;
    std::uintmax_t        maxBytes_;
    int                   keep_;
    std::ofstream         out_;
    std::uintmax_t        size_     = 0;
    bool                  rotating_ = true;
  };

}  // namespace telnetica::log
