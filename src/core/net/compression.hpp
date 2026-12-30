#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

// zlib streams for MCCP2 (server to client) and MCCP3 (client to server),
// https://tintin.mudhalla.net/protocols/mccp/. The telnet library knows
// nothing of them: the session inflates before the parser and deflates
// after it. Both ends of the test MUD use them too.
namespace telnetica::net {

  // Reads one zlib stream.
  class Inflater {
  public:
    enum class Status {
      More,   // everything given was read; the stream goes on
      End,    // the stream ended; the bytes after `consumed` are plain
      Error,  // not a zlib stream, or a corrupted one
    };

    struct Result {
      Status      status   = Status::More;
      std::size_t consumed = 0;  // bytes of `input` that belonged to the stream
    };

    Inflater();
    ~Inflater();
    Inflater(const Inflater &)            = delete;
    Inflater &operator=(const Inflater &) = delete;

    // Appends what `input` inflates to. After End or Error, the inflater
    // must not be used again.
    Result inflate(std::string_view input, std::string &out);

    // Compressed bytes read and plain bytes produced, for the debug log.
    std::uint64_t totalIn() const;
    std::uint64_t totalOut() const;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };

  // Writes one zlib stream, flushed after every write so the peer can read
  // each write whole as soon as it arrives.
  class Deflater {
  public:
    Deflater();
    ~Deflater();
    Deflater(const Deflater &)            = delete;
    Deflater &operator=(const Deflater &) = delete;

    // Appends `input`, compressed, to `out` (Z_SYNC_FLUSH).
    void deflate(std::string_view input, std::string &out);
    // Ends the stream (Z_FINISH); what is sent after it goes plain. The
    // deflater must not be used again.
    void finish(std::string &out);

    std::uint64_t totalIn() const;
    std::uint64_t totalOut() const;

  private:
    struct State;
    std::unique_ptr<State> state_;
  };

}  // namespace telnetica::net
