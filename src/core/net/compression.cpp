#include "core/net/compression.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <new>

#include <zlib-ng.h>

namespace telnetica::net {

  namespace {

    // Output is produced in pieces of this size.
    constexpr std::size_t chunk = 16384;

    // zlib counts in 32 bits; longer input is fed in pieces.
    constexpr std::size_t maxPiece = std::numeric_limits<std::uint32_t>::max();

    const std::uint8_t *bytesOf(std::string_view s) {
      return reinterpret_cast<const std::uint8_t *>(s.data());
    }

  }  // namespace

  struct Inflater::State {
    zng_stream    z{};
    bool          ready = false;
    std::uint64_t in    = 0;
    std::uint64_t out   = 0;
  };

  Inflater::Inflater() : state_(std::make_unique<State>()) {
    state_->ready = zng_inflateInit(&state_->z) == Z_OK;
  }

  Inflater::~Inflater() {
    if (state_->ready)
      zng_inflateEnd(&state_->z);
  }

  Inflater::Result Inflater::inflate(std::string_view input, std::string &out) {
    if (!state_->ready)
      return {Status::Error, 0};
    auto                           &z = state_->z;
    std::array<std::uint8_t, chunk> buffer;
    std::size_t                     consumed = 0;
    while (consumed < input.size()) {
      const auto piece = std::min(input.size() - consumed, maxPiece);
      z.next_in        = bytesOf(input) + consumed;
      z.avail_in       = static_cast<std::uint32_t>(piece);
      int rc           = Z_OK;
      // Until the piece is read and zlib has nothing more to give.
      do {
        z.next_out          = buffer.data();
        z.avail_out         = static_cast<std::uint32_t>(buffer.size());
        rc                  = zng_inflate(&z, Z_NO_FLUSH);
        const auto produced = buffer.size() - z.avail_out;
        out.append(reinterpret_cast<const char *>(buffer.data()), produced);
        state_->out += produced;
        if (rc == Z_BUF_ERROR)
          rc = Z_OK;  // no progress possible: more input needed
        if (rc != Z_OK)
          break;
      } while (z.avail_in > 0 || z.avail_out == 0);
      const auto read = piece - z.avail_in;
      consumed += read;
      state_->in += read;
      if (rc == Z_STREAM_END)
        return {Status::End, consumed};
      if (rc != Z_OK)
        return {Status::Error, consumed};
    }
    return {Status::More, consumed};
  }

  std::uint64_t Inflater::totalIn() const {
    return state_->in;
  }

  std::uint64_t Inflater::totalOut() const {
    return state_->out;
  }

  struct Deflater::State {
    zng_stream    z{};
    bool          ready = false;
    std::uint64_t in    = 0;
    std::uint64_t out   = 0;

    void run(std::string_view input, int flush, std::string &out_) {
      std::array<std::uint8_t, chunk> buffer;
      std::size_t                     offset = 0;
      do {
        const auto piece = std::min(input.size() - offset, maxPiece);
        const bool last  = offset + piece == input.size();
        z.next_in        = bytesOf(input) + offset;
        z.avail_in       = static_cast<std::uint32_t>(piece);
        int rc           = Z_OK;
        do {
          z.next_out          = buffer.data();
          z.avail_out         = static_cast<std::uint32_t>(buffer.size());
          rc                  = zng_deflate(&z, last ? flush : Z_NO_FLUSH);
          const auto produced = buffer.size() - z.avail_out;
          out_.append(reinterpret_cast<const char *>(buffer.data()), produced);
          out += produced;
        } while (z.avail_out == 0 && rc != Z_STREAM_END);
        offset += piece;
      } while (offset < input.size());
      in += input.size();
    }
  };

  Deflater::Deflater() : state_(std::make_unique<State>()) {
    if (zng_deflateInit(&state_->z, Z_DEFAULT_COMPRESSION) != Z_OK)
      throw std::bad_alloc();
    state_->ready = true;
  }

  Deflater::~Deflater() {
    if (state_->ready)
      zng_deflateEnd(&state_->z);
  }

  void Deflater::deflate(std::string_view input, std::string &out) {
    if (!input.empty())
      state_->run(input, Z_SYNC_FLUSH, out);
  }

  void Deflater::finish(std::string &out) {
    state_->run({}, Z_FINISH, out);
  }

  std::uint64_t Deflater::totalIn() const {
    return state_->in;
  }

  std::uint64_t Deflater::totalOut() const {
    return state_->out;
  }

}  // namespace telnetica::net
