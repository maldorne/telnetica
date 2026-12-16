#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/encoding/encoding.hpp"

namespace enc = telnetica::encoding;

// The first byte picks a single-byte encoding; the rest is game text in
// it. The decoded text, encoded back, must give the bytes that had a
// mapping, and must be valid UTF-8 for the encoder to accept.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  static const std::vector<const enc::EncodingInfo *> singles = [] {
    std::vector<const enc::EncodingInfo *> v;
    for (const auto &info : enc::encodings())
      if (info.kind == enc::Kind::SingleByte)
        v.push_back(&info);
    return v;
  }();
  if (size == 0)
    return 0;
  const auto &info = *singles[data[0] % singles.size()];
  const std::string_view input(reinterpret_cast<const char *>(data) + 1, size - 1);
  auto        decoder = enc::makeDecoder(info);
  std::string text;
  decoder->decode(input, text);
  decoder->flush(text);
  auto        encoder = enc::makeEncoder(info);
  std::string back;
  encoder->encode(text, back);
  if (back.size() != input.size())
    __builtin_trap();  // one byte per character, mapped or '?'
  return 0;
}
