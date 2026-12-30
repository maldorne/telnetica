#pragma once

#include <memory>

#include "core/encoding/encoding.hpp"

// The multi-byte encodings (GBK, gb18030, Big5, Shift_JIS, EUC-JP,
// ISO-2022-JP, EUC-KR), written from the algorithms of the WHATWG Encoding
// Standard, https://encoding.spec.whatwg.org/. Internal to the encoding
// module: use makeDecoder and makeEncoder.
namespace telnetica::encoding::cjk {

  // nullptr when `kind` is not one of the multi-byte kinds.
  std::unique_ptr<Decoder> makeDecoder(Kind kind);
  std::unique_ptr<Encoder> makeEncoder(Kind kind);

}  // namespace telnetica::encoding::cjk
