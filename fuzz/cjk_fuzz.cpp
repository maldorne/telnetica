#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/encoding/encoding.hpp"

namespace enc = telnetica::encoding;

namespace {
  std::string decodeAll(const enc::EncodingInfo &info, std::string_view a,
                        std::string_view b) {
    auto        decoder = enc::makeDecoder(info);
    std::string out;
    decoder->decode(a, out);
    decoder->decode(b, out);
    decoder->flush(out);
    return out;
  }

  std::string encode(const enc::EncodingInfo &info, std::string_view utf8) {
    std::string out;
    enc::makeEncoder(info)->encode(utf8, out);
    return out;
  }
}  // namespace

// The first byte picks a multi-byte encoding, the second where to split the
// rest, game text in it. Decoding in two pieces must give what decoding at
// once gives, the result must be valid UTF-8, and what the encoder writes
// for it must decode to text the encoder writes the same way.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t         size) {
  static const std::vector<const enc::EncodingInfo *> multiByte = [] {
    std::vector<const enc::EncodingInfo *> v;
    for (const auto &info : enc::encodings())
      if (info.kind != enc::Kind::Utf8 && info.kind != enc::Kind::Ascii &&
          info.kind != enc::Kind::SingleByte)
        v.push_back(&info);
    return v;
  }();
  static const auto *utf8 = enc::findEncoding("utf-8");
  if (size < 2)
    return 0;
  const auto            &info = *multiByte[data[0] % multiByte.size()];
  const std::string_view input(reinterpret_cast<const char *>(data) + 2,
                               size - 2);
  const std::size_t      cut   = data[1] % (input.size() + 1);
  const std::string      whole = decodeAll(info, input, {});
  if (decodeAll(info, input.substr(0, cut), input.substr(cut)) != whole)
    __builtin_trap();
  if (decodeAll(*utf8, whole, {}) != whole)
    __builtin_trap();
  const std::string bytes = encode(info, whole);
  if (encode(info, decodeAll(info, bytes, {})) != bytes)
    __builtin_trap();
  return 0;
}
