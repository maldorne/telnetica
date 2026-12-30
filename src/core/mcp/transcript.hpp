#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

// What an AI agent reads of the session: the output's text, as the window
// shows it, without colours.
namespace telnetica::mcp {

  // The last lines of the output as plain text, and the partial line (a
  // prompt waiting for more). Lines are numbered from the first ever
  // appended; the oldest are dropped past the capacity. Written on the UI
  // thread, read on the agents' server thread: every call is thread-safe.
  // It holds only what the window shows, so never a password: the session
  // masks or leaves out what is typed with the echo off.
  class Transcript {
  public:
    explicit Transcript(std::size_t capacity = 2000);

    // A completed line. Ends the partial line: the session sends it again
    // when it changes.
    void append(std::string line);
    // Replaces the partial line; empty removes it.
    void setPartial(std::string line);
    // Keeps the partial line as a completed one (a system line follows it
    // on screen).
    void commitPartial();
    // Whether a session is connected; set by the app.
    void setConnected(bool connected);
    bool connected() const;

    struct Snapshot {
      std::uint64_t            first = 0;  // the number of lines[0]
      std::vector<std::string> lines;
      std::string              partial;
      // One past the last completed line: where the next one will be.
      std::uint64_t end = 0;
    };

    // The completed lines numbered `from` on (those still kept), and the
    // partial line.
    Snapshot since(std::uint64_t from) const;
    // The last `count` lines, the partial line counting as one when there
    // is one.
    Snapshot last(std::size_t count) const;
    // Where the next completed line will be.
    std::uint64_t end() const;

  private:
    void trim();

    mutable std::mutex      mutex_;
    std::size_t             capacity_;
    std::deque<std::string> lines_;
    std::uint64_t           first_ = 0;
    std::string             partial_;
    bool                    connected_ = false;
  };

  // `text` cut to at most `maxBytes`, keeping its end and never splitting
  // a UTF-8 character; true in `cut` when something was dropped.
  std::string keepTail(std::string text, std::size_t maxBytes,
                       bool *cut = nullptr);

}  // namespace telnetica::mcp
