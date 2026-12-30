#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace telnetica::encoding {

  enum class Kind : std::uint8_t {
    Utf8,
    Ascii,
    SingleByte,
    // The multi-byte encodings of the WHATWG Encoding Standard.
    Gbk,
    Gb18030,
    Big5,
    ShiftJis,
    EucJp,
    Iso2022Jp,
    EucKr
  };

  struct EncodingInfo {
    std::string_view id;           // canonical name, e.g. "iso-8859-1"
    std::string_view displayName;  // e.g. "Western (ISO-8859-1)"
    std::string_view aliases;      // comma-separated other names
    Kind             kind;
    const char32_t  *table;        // bytes 0x80..0xFF; single-byte only
  };

  // Bytes in one encoding to UTF-8. Streaming: a sequence split across two
  // calls decodes as if it had arrived whole. Invalid input becomes U+FFFD.
  class Decoder {
  public:
    virtual ~Decoder() = default;
    virtual void decode(std::string_view bytes, std::string &utf8) = 0;
    // Ends the stream: an unfinished sequence becomes U+FFFD.
    virtual void flush(std::string &utf8) = 0;
  };

  // UTF-8 to bytes in one encoding. Characters it cannot represent become
  // '?'. The input must be valid UTF-8.
  class Encoder {
  public:
    virtual ~Encoder() = default;
    virtual void encode(std::string_view utf8, std::string &bytes) = 0;
  };

  // Every supported encoding, in menu order (manifest.txt).
  std::span<const EncodingInfo> encodings();

  // By id or alias, ignoring ASCII case. nullptr when unknown.
  const EncodingInfo *findEncoding(std::string_view name);

  std::unique_ptr<Decoder> makeDecoder(const EncodingInfo &info);
  std::unique_ptr<Encoder> makeEncoder(const EncodingInfo &info);

  // Columns a code point takes in a monospace grid: 0, 1 or 2.
  int charWidth(char32_t codepoint);

}  // namespace telnetica::encoding
