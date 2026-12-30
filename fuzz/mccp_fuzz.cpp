#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "core/net/compression.hpp"

using telnetica::net::Deflater;
using telnetica::net::Inflater;
using Status = Inflater::Status;

namespace {

  struct Inflated {
    Status      status   = Status::More;
    std::size_t consumed = 0;
    std::string out;
  };

  // `input` inflated in two pieces, as two reads would bring it.
  Inflated inflate(std::string_view input, std::size_t cut) {
    Inflater   inflater;
    Inflated   r;
    const auto first = inflater.inflate(input.substr(0, cut), r.out);
    r.status         = first.status;
    r.consumed       = first.consumed;
    if (first.status == Status::More) {
      const auto second = inflater.inflate(input.substr(cut), r.out);
      r.status          = second.status;
      r.consumed += second.consumed;
    }
    if (inflater.totalIn() != r.consumed ||
        (r.status != Status::Error && inflater.totalOut() != r.out.size()))
      __builtin_trap();
    return r;
  }

}  // namespace

// Bytes from a server after its MCCP2 start. The first byte picks where to
// cut the rest in two: whole or in two pieces, the inflater must end the
// same way, at the same byte, with the same text. And whatever the input,
// deflated and inflated again it comes back unchanged.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t         size) {
  if (size == 0)
    return 0;
  const std::string_view input(reinterpret_cast<const char *>(data) + 1,
                               size - 1);
  const std::size_t      cut = data[0] % (input.size() + 1);

  const auto whole = inflate(input, input.size());
  const auto split = inflate(input, cut);
  if (whole.status != split.status)
    __builtin_trap();
  if (whole.status != Status::Error &&
      (whole.consumed != split.consumed || whole.out != split.out))
    __builtin_trap();
  if (whole.status == Status::More && whole.consumed != input.size())
    __builtin_trap();

  Deflater    deflater;
  std::string packed;
  deflater.deflate(input.substr(0, cut), packed);
  deflater.deflate(input.substr(cut), packed);
  deflater.finish(packed);
  const auto back = inflate(packed, packed.size() / 2);
  if (back.status != Status::End || back.out != input ||
      back.consumed != packed.size())
    __builtin_trap();
  return 0;
}
