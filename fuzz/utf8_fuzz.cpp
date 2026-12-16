#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "core/encoding/encoding.hpp"

namespace enc = telnetica::encoding;

namespace {
  std::string decodeAll(const enc::EncodingInfo &info, std::string_view a, std::string_view b) {
    auto        decoder = enc::makeDecoder(info);
    std::string out;
    decoder->decode(a, out);
    decoder->decode(b, out);
    decoder->flush(out);
    return out;
  }
}  // namespace

// Any bytes as UTF-8: decoding in two pieces must give what decoding at
// once gives, and the result, decoded again, must come back unchanged
// (it is valid UTF-8).
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  if (size == 0)
    return 0;
  const auto *utf8 = enc::findEncoding("utf-8");
  const std::string_view input(reinterpret_cast<const char *>(data) + 1, size - 1);
  const std::size_t      cut   = data[0] % (input.size() + 1);
  const std::string      whole = decodeAll(*utf8, input, {});
  if (decodeAll(*utf8, input.substr(0, cut), input.substr(cut)) != whole)
    __builtin_trap();
  if (decodeAll(*utf8, whole, {}) != whole)
    __builtin_trap();
  return 0;
}
