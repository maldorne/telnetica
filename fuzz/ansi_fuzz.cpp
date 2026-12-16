#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "core/encoding/encoding.hpp"
#include "core/text/ansi.hpp"
#include "core/text/line_builder.hpp"

namespace enc = telnetica::encoding;

// Bytes decoded as UTF-8 (the parser takes whole code points), then
// through the ANSI parser into lines: every style run must lie inside its
// line's text.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  auto        decoder = enc::makeDecoder(*enc::findEncoding("utf-8"));
  std::string text;
  decoder->decode(std::string_view(reinterpret_cast<const char *>(data), size), text);
  decoder->flush(text);

  telnetica::AnsiParser  parser;
  telnetica::LineBuilder lines;
  parser.feed(text, lines);
  for (const auto &line : lines.takeLines())
    for (const auto &run : line.runs)
      if (run.start + run.length > line.text.size())
        __builtin_trap();
  return 0;
}
