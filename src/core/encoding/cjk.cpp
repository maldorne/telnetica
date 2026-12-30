#include "core/encoding/cjk.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/encoding/utf8.hpp"

// Each decoder and encoder below follows its algorithm in the WHATWG
// Encoding Standard (https://encoding.spec.whatwg.org/), step by step and
// with the standard's names, so the two can be read side by side. An
// "error" of a decoder becomes U+FFFD; an "error" of an encoder becomes '?'.
namespace telnetica::encoding::cjk {

  namespace {

    // A WHATWG index as gen-encodings writes it: the low 16 bits of the
    // code point of each pointer from `first` on (0: no entry), and a bit
    // per pointer set for the code points in plane 2.
    struct CodeIndex {
      const char16_t     *low;
      std::uint32_t       first;
      std::uint32_t       size;
      const std::uint8_t *plane2;
    };

    // One entry of index gb18030 ranges.
    struct PointerRange {
      std::uint32_t pointer;
      char32_t      codePoint;
    };

#include "cjk_tables.inc"

    constexpr char32_t replacement = U'\uFFFD';
    constexpr char32_t none        = 0;  // the standard's "null"

    std::uint8_t byteOf(int value) {
      return static_cast<std::uint8_t>(value);
    }

    // The index code point for `pointer`, or `none`.
    char32_t codePointAt(const CodeIndex &index, std::uint32_t pointer) {
      if (pointer < index.first || pointer - index.first >= index.size)
        return none;
      const std::uint32_t i   = pointer - index.first;
      const char32_t      low = index.low[i];
      if (low == 0)
        return none;
      if (index.plane2 && ((index.plane2[i / 8] >> (i % 8)) & 1) != 0)
        return 0x20000 + low;
      return low;
    }

    // Code point to pointer, sorted by code point, for the encoders. Built
    // the first time an encoder needs it.
    using Reverse = std::vector<std::pair<char32_t, std::uint16_t>>;

    // Pointers `keep` rejects are left out. Of the pointers that share a
    // code point the first is used ("index pointer"), or the last for the
    // code points in `preferLast`.
    template <typename Keep>
    Reverse makeReverse(const CodeIndex &index, Keep keep,
                        std::span<const char32_t> preferLast = {}) {
      Reverse all;
      for (std::uint32_t p = index.first; p < index.first + index.size; ++p)
        if (const char32_t cp = codePointAt(index, p); cp != none && keep(p))
          all.emplace_back(cp, static_cast<std::uint16_t>(p));
      std::stable_sort(
          all.begin(), all.end(),
          [](const auto &a, const auto &b) { return a.first < b.first; });
      Reverse out;
      out.reserve(all.size());
      for (const auto &entry : all) {
        if (!out.empty() && out.back().first == entry.first) {
          if (std::ranges::find(preferLast, entry.first) != preferLast.end())
            out.back().second = entry.second;
          continue;
        }
        out.push_back(entry);
      }
      return out;
    }

    std::optional<std::uint32_t> pointerIn(const Reverse &reverse,
                                           char32_t       cp) {
      const auto it = std::lower_bound(
          reverse.begin(), reverse.end(), cp,
          [](const auto &entry, char32_t v) { return entry.first < v; });
      if (it == reverse.end() || it->first != cp)
        return std::nullopt;
      return it->second;
    }

    bool everyPointer(std::uint32_t) {
      return true;
    }

    const Reverse &gb18030Reverse() {
      static const Reverse r = makeReverse(kIndex_gb18030, everyPointer);
      return r;
    }

    // Index Big5 pointer: without the HKSCS extensions, and the last
    // pointer for six code points the index has twice.
    const Reverse &big5Reverse() {
      static constexpr char32_t last[] = {0x2550, 0x255E, 0x2561,
                                          0x256A, 0x5341, 0x5345};
      static const Reverse      r      = makeReverse(
          kIndex_big5, [](std::uint32_t p) { return p >= (0xA1 - 0x81) * 157; },
          last);
      return r;
    }

    const Reverse &jis0208Reverse() {
      static const Reverse r = makeReverse(kIndex_jis0208, everyPointer);
      return r;
    }

    // Index Shift_JIS pointer: jis0208 without pointers 8272 to 8835, so
    // the later duplicates are used.
    const Reverse &shiftJisReverse() {
      static const Reverse r = makeReverse(
          kIndex_jis0208, [](std::uint32_t p) { return p < 8272 || p > 8835; });
      return r;
    }

    const Reverse &eucKrReverse() {
      static const Reverse r = makeReverse(kIndex_euc_kr, everyPointer);
      return r;
    }

    // Index gb18030 ranges code point.
    char32_t rangesCodePoint(std::uint32_t pointer) {
      if ((pointer > 39419 && pointer < 189000) || pointer > 1237575)
        return none;
      if (pointer == 7457)
        return 0xE7C7;
      const auto it = std::upper_bound(
          std::begin(kIndex_gb18030_ranges), std::end(kIndex_gb18030_ranges),
          pointer,
          [](std::uint32_t v, const PointerRange &r) { return v < r.pointer; });
      const auto &range = *std::prev(it);  // the first range is at 0
      return range.codePoint + (pointer - range.pointer);
    }

    // Index gb18030 ranges pointer; `cp` is not ASCII.
    std::uint32_t rangesPointer(char32_t cp) {
      if (cp == 0xE7C7)
        return 7457;
      const auto it = std::upper_bound(
          std::begin(kIndex_gb18030_ranges), std::end(kIndex_gb18030_ranges),
          cp,
          [](char32_t v, const PointerRange &r) { return v < r.codePoint; });
      const auto &range = *std::prev(it);  // the first range is at U+0080
      return range.pointer + (cp - range.codePoint);
    }

    bool isAscii(int byte) {
      return byte >= 0 && byte <= 0x7F;
    }

    bool inRange(int byte, int first, int last) {
      return byte >= first && byte <= last;
    }

    // The standard's decode loop: bytes a handler "restores" are read again
    // before the rest of the input, in this call or the next.
    class MultiByteDecoder : public Decoder {
    public:
      void decode(std::string_view bytes, std::string &out) final {
        std::size_t i = 0;
        while (true) {
          int byte;
          if (queued_ > 0)
            byte = take();
          else if (i < bytes.size())
            byte = static_cast<unsigned char>(bytes[i++]);
          else
            break;
          step(byte, out);
        }
      }

      void flush(std::string &out) final {
        while (true) {
          while (queued_ > 0)
            step(take(), out);
          if (!step(end, out))
            break;
        }
      }

    protected:
      static constexpr int end = -1;  // end-of-queue

      // Handles one byte, or `end`. False is "finished", only for `end`.
      virtual bool step(int byte, std::string &out) = 0;

      // Puts bytes back in front of the input, to be read in this order.
      void restore(std::initializer_list<std::uint8_t> bytes) {
        std::copy_backward(queue_.begin(), queue_.begin() + queued_,
                           queue_.begin() + queued_ + bytes.size());
        std::copy(bytes.begin(), bytes.end(), queue_.begin());
        queued_ += bytes.size();
      }

      static bool emit(std::string &out, char32_t cp) {
        utf8::append(out, cp);
        return true;
      }

      static bool error(std::string &out) {
        utf8::append(out, replacement);
        return true;
      }

    private:
      int take() {
        const int byte = queue_[0];
        std::copy(queue_.begin() + 1, queue_.begin() + queued_, queue_.begin());
        --queued_;
        return byte;
      }

      // At most three bytes are restored at once, and only while at most
      // two are still waiting.
      std::array<std::uint8_t, 8> queue_{};
      std::size_t                 queued_ = 0;
    };

    // Encodes code point by code point; a code point the encoding cannot
    // represent becomes '?'.
    class MultiByteEncoder : public Encoder {
    public:
      void encode(std::string_view utf8, std::string &out) final {
        std::size_t pos = 0;
        while (pos < utf8.size())
          if (!put(utf8::next(utf8, pos), out))
            out.push_back('?');
      }

    protected:
      // False is "error".
      virtual bool put(char32_t cp, std::string &out) = 0;

      static bool bytes(std::string &out, std::uint32_t a, std::uint32_t b) {
        out.push_back(static_cast<char>(a));
        out.push_back(static_cast<char>(b));
        return true;
      }
    };

    // gb18030 decoder, also GBK's.
    class Gb18030Decoder final : public MultiByteDecoder {
      bool step(int byte, std::string &out) override {
        if (byte == end) {
          if (first_ == 0 && second_ == 0 && third_ == 0)
            return false;
          first_ = second_ = third_ = 0;
          return error(out);
        }
        if (third_ != 0) {
          if (!inRange(byte, 0x30, 0x39)) {
            restore({second_, third_, byteOf(byte)});
            first_ = second_ = third_ = 0;
            return error(out);
          }
          const char32_t cp = rangesCodePoint(
              (first_ - 0x81u) * (10 * 126 * 10) +
              (second_ - 0x30u) * (10 * 126) + (third_ - 0x81u) * 10 +
              static_cast<std::uint32_t>(byte) - 0x30);
          first_ = second_ = third_ = 0;
          return cp == none ? error(out) : emit(out, cp);
        }
        if (second_ != 0) {
          if (inRange(byte, 0x81, 0xFE)) {
            third_ = byteOf(byte);
            return true;
          }
          restore({second_, byteOf(byte)});
          first_ = second_ = 0;
          return error(out);
        }
        if (first_ != 0) {
          if (inRange(byte, 0x30, 0x39)) {
            second_ = byteOf(byte);
            return true;
          }
          const int leading = first_;
          first_            = 0;
          const int offset  = byte < 0x7F ? 0x40 : 0x41;
          char32_t  cp      = none;
          if (inRange(byte, 0x40, 0x7E) || inRange(byte, 0x80, 0xFE))
            cp = codePointAt(kIndex_gb18030,
                             static_cast<std::uint32_t>((leading - 0x81) * 190 +
                                                        (byte - offset)));
          if (cp != none)
            return emit(out, cp);
          if (isAscii(byte))
            restore({byteOf(byte)});
          return error(out);
        }
        if (isAscii(byte))
          return emit(out, static_cast<char32_t>(byte));
        if (byte == 0x80)
          return emit(out, 0x20AC);
        if (inRange(byte, 0x81, 0xFE)) {
          first_ = byteOf(byte);
          return true;
        }
        return error(out);
      }

      std::uint8_t first_ = 0, second_ = 0, third_ = 0;
    };

    // gb18030 encoder; with `isGbk`, GBK's.
    class Gb18030Encoder final : public MultiByteEncoder {
    public:
      explicit Gb18030Encoder(bool isGbk) : isGbk_(isGbk) {}

    private:
      bool put(char32_t cp, std::string &out) override {
        if (cp < 0x80) {
          out.push_back(static_cast<char>(cp));
          return true;
        }
        // Index gb18030 maps 0xA3 0xA0 to U+3000 instead.
        if (cp == 0xE5E5)
          return false;
        if (isGbk_ && cp == 0x20AC) {
          out.push_back('\x80');
          return true;
        }
        // Private Use code points GB18030-2005 had as two bytes.
        static constexpr std::pair<char32_t, std::uint16_t> privateUse[] = {
            {0xE78D, 0xA6D9}, {0xE78E, 0xA6DA}, {0xE78F, 0xA6DB},
            {0xE790, 0xA6DC}, {0xE791, 0xA6DD}, {0xE792, 0xA6DE},
            {0xE793, 0xA6DF}, {0xE794, 0xA6EC}, {0xE795, 0xA6ED},
            {0xE796, 0xA6F3}, {0xE81E, 0xFE59}, {0xE826, 0xFE61},
            {0xE82B, 0xFE66}, {0xE82C, 0xFE67}, {0xE832, 0xFE6D},
            {0xE843, 0xFE7E}, {0xE854, 0xFE90}, {0xE864, 0xFEA0},
        };
        for (const auto &[code, pair] : privateUse)
          if (code == cp)
            return bytes(out, pair >> 8, pair & 0xFF);
        if (const auto pointer = pointerIn(gb18030Reverse(), cp)) {
          const std::uint32_t leading  = *pointer / 190 + 0x81;
          const std::uint32_t trailing = *pointer % 190;
          const std::uint32_t offset   = trailing < 0x3F ? 0x40 : 0x41;
          return bytes(out, leading, trailing + offset);
        }
        if (isGbk_)
          return false;
        std::uint32_t       pointer = rangesPointer(cp);
        const std::uint32_t byte1   = pointer / (10 * 126 * 10);
        pointer %= 10 * 126 * 10;
        const std::uint32_t byte2 = pointer / (10 * 126);
        pointer %= 10 * 126;
        const std::uint32_t byte3 = pointer / 10;
        const std::uint32_t byte4 = pointer % 10;
        out.push_back(static_cast<char>(byte1 + 0x81));
        out.push_back(static_cast<char>(byte2 + 0x30));
        out.push_back(static_cast<char>(byte3 + 0x81));
        out.push_back(static_cast<char>(byte4 + 0x30));
        return true;
      }

      bool isGbk_;
    };

    class Big5Decoder final : public MultiByteDecoder {
      bool step(int byte, std::string &out) override {
        if (byte == end) {
          if (leading_ == 0)
            return false;
          leading_ = 0;
          return error(out);
        }
        if (leading_ != 0) {
          const int leading = leading_;
          leading_          = 0;
          const int offset  = byte < 0x7F ? 0x40 : 0x62;
          if (inRange(byte, 0x40, 0x7E) || inRange(byte, 0xA1, 0xFE)) {
            const auto pointer = static_cast<std::uint32_t>(
                (leading - 0x81) * 157 + (byte - offset));
            // Four pointers stand for two code points each.
            switch (pointer) {
            case 1133:
              return emit(out, 0x00CA) && emit(out, 0x0304);
            case 1135:
              return emit(out, 0x00CA) && emit(out, 0x030C);
            case 1164:
              return emit(out, 0x00EA) && emit(out, 0x0304);
            case 1166:
              return emit(out, 0x00EA) && emit(out, 0x030C);
            default:
              break;
            }
            if (const char32_t cp = codePointAt(kIndex_big5, pointer);
                cp != none)
              return emit(out, cp);
          }
          if (isAscii(byte))
            restore({byteOf(byte)});
          return error(out);
        }
        if (isAscii(byte))
          return emit(out, static_cast<char32_t>(byte));
        if (inRange(byte, 0x81, 0xFE)) {
          leading_ = byteOf(byte);
          return true;
        }
        return error(out);
      }

      std::uint8_t leading_ = 0;
    };

    class Big5Encoder final : public MultiByteEncoder {
      bool put(char32_t cp, std::string &out) override {
        if (cp < 0x80) {
          out.push_back(static_cast<char>(cp));
          return true;
        }
        const auto pointer = pointerIn(big5Reverse(), cp);
        if (!pointer)
          return false;
        const std::uint32_t leading  = *pointer / 157 + 0x81;
        const std::uint32_t trailing = *pointer % 157;
        const std::uint32_t offset   = trailing < 0x3F ? 0x40 : 0x62;
        return bytes(out, leading, trailing + offset);
      }
    };

    class EucJpDecoder final : public MultiByteDecoder {
      bool step(int byte, std::string &out) override {
        if (byte == end) {
          if (leading_ == 0)
            return false;
          leading_ = 0;
          jis0212_ = false;
          return error(out);
        }
        if (leading_ == 0x8E && inRange(byte, 0xA1, 0xDF)) {
          leading_ = 0;
          return emit(out, static_cast<char32_t>(0xFF61 - 0xA1 + byte));
        }
        if (leading_ == 0x8F && inRange(byte, 0xA1, 0xFE)) {
          jis0212_ = true;
          leading_ = byteOf(byte);
          return true;
        }
        if (leading_ != 0) {
          const int leading = leading_;
          leading_          = 0;
          char32_t cp       = none;
          if (inRange(leading, 0xA1, 0xFE) && inRange(byte, 0xA1, 0xFE))
            cp = codePointAt(jis0212_ ? kIndex_jis0212 : kIndex_jis0208,
                             static_cast<std::uint32_t>((leading - 0xA1) * 94 +
                                                        byte - 0xA1));
          jis0212_ = false;
          if (cp != none)
            return emit(out, cp);
          if (isAscii(byte))
            restore({byteOf(byte)});
          return error(out);
        }
        if (isAscii(byte))
          return emit(out, static_cast<char32_t>(byte));
        if (byte == 0x8E || byte == 0x8F || inRange(byte, 0xA1, 0xFE)) {
          leading_ = byteOf(byte);
          return true;
        }
        return error(out);
      }

      bool         jis0212_ = false;
      std::uint8_t leading_ = 0;
    };

    class EucJpEncoder final : public MultiByteEncoder {
      bool put(char32_t cp, std::string &out) override {
        if (cp < 0x80) {
          out.push_back(static_cast<char>(cp));
          return true;
        }
        if (cp == 0x00A5) {
          out.push_back('\x5C');
          return true;
        }
        if (cp == 0x203E) {
          out.push_back('\x7E');
          return true;
        }
        if (cp >= 0xFF61 && cp <= 0xFF9F)
          return bytes(out, 0x8E, cp - 0xFF61 + 0xA1);
        if (cp == 0x2212)
          cp = 0xFF0D;
        const auto pointer = pointerIn(jis0208Reverse(), cp);
        if (!pointer)
          return false;
        return bytes(out, *pointer / 94 + 0xA1, *pointer % 94 + 0xA1);
      }
    };

    class Iso2022JpDecoder final : public MultiByteDecoder {
      enum class State : std::uint8_t {
        Ascii,
        Roman,
        Katakana,
        LeadByte,
        TrailByte,
        EscapeStart,
        Escape
      };

      bool step(int byte, std::string &out) override {
        switch (state_) {
        case State::Ascii:
        case State::Roman:
          if (byte == 0x1B) {
            state_ = State::EscapeStart;
            return true;
          }
          if (byte == end)
            return false;
          output_ = false;
          if (!isAscii(byte) || byte == 0x0E || byte == 0x0F)
            return error(out);
          if (state_ == State::Roman && byte == 0x5C)
            return emit(out, 0x00A5);
          if (state_ == State::Roman && byte == 0x7E)
            return emit(out, 0x203E);
          return emit(out, static_cast<char32_t>(byte));
        case State::Katakana:
          if (byte == 0x1B) {
            state_ = State::EscapeStart;
            return true;
          }
          if (byte == end)
            return false;
          output_ = false;
          if (inRange(byte, 0x21, 0x5F))
            return emit(out, static_cast<char32_t>(0xFF61 - 0x21 + byte));
          return error(out);
        case State::LeadByte:
          if (byte == 0x1B) {
            state_ = State::EscapeStart;
            return true;
          }
          if (byte == end)
            return false;
          output_ = false;
          if (inRange(byte, 0x21, 0x7E)) {
            leading_ = byteOf(byte);
            state_   = State::TrailByte;
            return true;
          }
          return error(out);
        case State::TrailByte: {
          if (byte == 0x1B) {
            state_ = State::EscapeStart;
            return error(out);
          }
          state_ = State::LeadByte;
          if (!inRange(byte, 0x21, 0x7E))
            return error(out);
          const char32_t cp = codePointAt(
              kIndex_jis0208,
              static_cast<std::uint32_t>((leading_ - 0x21) * 94 + byte - 0x21));
          return cp == none ? error(out) : emit(out, cp);
        }
        case State::EscapeStart:
          if (byte == 0x24 || byte == 0x28) {
            leading_ = byteOf(byte);
            state_   = State::Escape;
            return true;
          }
          if (byte != end)
            restore({byteOf(byte)});
          output_ = false;
          state_  = outputState_;
          return error(out);
        case State::Escape: {
          const int leading = leading_;
          leading_          = 0;
          std::optional<State> next;
          if (leading == 0x28 && byte == 0x42)
            next = State::Ascii;
          else if (leading == 0x28 && byte == 0x4A)
            next = State::Roman;
          else if (leading == 0x28 && byte == 0x49)
            next = State::Katakana;
          else if (leading == 0x24 && (byte == 0x40 || byte == 0x42))
            next = State::LeadByte;
          if (next) {
            state_ = outputState_ = *next;
            const bool output     = output_;
            output_               = true;
            // Two escapes in a row with nothing between them are an error.
            return output ? error(out) : true;
          }
          if (byte == end)
            restore({byteOf(leading)});
          else
            restore({byteOf(leading), byteOf(byte)});
          output_ = false;
          state_  = outputState_;
          return error(out);
        }
        }
        return error(out);
      }

      State        state_       = State::Ascii;
      State        outputState_ = State::Ascii;
      std::uint8_t leading_     = 0;
      bool         output_      = false;
    };

    // Each call is a whole stream: it starts in ASCII and, if it left it,
    // ends with the escape back.
    class Iso2022JpEncoder final : public Encoder {
    public:
      void encode(std::string_view utf8, std::string &out) override {
        state_          = State::Ascii;
        std::size_t pos = 0;
        while (pos < utf8.size()) {
          char32_t cp = utf8::next(utf8, pos);
          while (true) {
            const Result r = step(cp, out);
            if (r == Result::Done)
              break;
            // An error writes '?', which may need the escape to ASCII.
            if (r == Result::Error)
              cp = U'?';
          }
        }
        if (state_ != State::Ascii)
          out += "\x1B(B";
        state_ = State::Ascii;
      }

    private:
      enum class State : std::uint8_t {
        Ascii,
        Roman,
        Jis0208
      };
      // Again: an escape was written and `cp` is to be encoded again.
      enum class Result : std::uint8_t {
        Done,
        Again,
        Error
      };

      Result step(char32_t &cp, std::string &out) {
        if ((state_ == State::Ascii || state_ == State::Roman) &&
            (cp == 0x0E || cp == 0x0F || cp == 0x1B))
          return Result::Error;
        if (state_ == State::Ascii && cp < 0x80) {
          out.push_back(static_cast<char>(cp));
          return Result::Done;
        }
        if (state_ == State::Roman &&
            ((cp < 0x80 && cp != 0x5C && cp != 0x7E) || cp == 0x00A5 ||
             cp == 0x203E)) {
          out.push_back(cp == 0x00A5   ? '\x5C'
                        : cp == 0x203E ? '\x7E'
                                       : static_cast<char>(cp));
          return Result::Done;
        }
        if (cp < 0x80) {
          state_ = State::Ascii;
          out += "\x1B(B";
          return Result::Again;
        }
        if ((cp == 0x00A5 || cp == 0x203E) && state_ != State::Roman) {
          state_ = State::Roman;
          out += "\x1B(J";
          return Result::Again;
        }
        if (cp == 0x2212)
          cp = 0xFF0D;
        if (cp >= 0xFF61 && cp <= 0xFF9F)
          cp = codePointAt(kIndex_iso_2022_jp_katakana, cp - 0xFF61);
        const auto pointer = pointerIn(jis0208Reverse(), cp);
        if (!pointer) {
          if (state_ == State::Jis0208) {
            state_ = State::Ascii;
            out += "\x1B(B";
            return Result::Again;
          }
          return Result::Error;
        }
        if (state_ != State::Jis0208) {
          state_ = State::Jis0208;
          out += "\x1B$B";
          return Result::Again;
        }
        out.push_back(static_cast<char>(*pointer / 94 + 0x21));
        out.push_back(static_cast<char>(*pointer % 94 + 0x21));
        return Result::Done;
      }

      State state_ = State::Ascii;
    };

    class ShiftJisDecoder final : public MultiByteDecoder {
      bool step(int byte, std::string &out) override {
        if (byte == end) {
          if (leading_ == 0)
            return false;
          leading_ = 0;
          return error(out);
        }
        if (leading_ != 0) {
          const int leading       = leading_;
          leading_                = 0;
          const int offset        = byte < 0x7F ? 0x40 : 0x41;
          const int leadingOffset = leading < 0xA0 ? 0x81 : 0xC1;
          if (inRange(byte, 0x40, 0x7E) || inRange(byte, 0x80, 0xFC)) {
            const auto pointer = static_cast<std::uint32_t>(
                (leading - leadingOffset) * 188 + byte - offset);
            // Windows' end-user-defined characters.
            if (pointer >= 8836 && pointer <= 10715)
              return emit(out, 0xE000 - 8836 + pointer);
            if (const char32_t cp = codePointAt(kIndex_jis0208, pointer);
                cp != none)
              return emit(out, cp);
          }
          if (isAscii(byte))
            restore({byteOf(byte)});
          return error(out);
        }
        if (isAscii(byte) || byte == 0x80)
          return emit(out, static_cast<char32_t>(byte));
        if (inRange(byte, 0xA1, 0xDF))
          return emit(out, static_cast<char32_t>(0xFF61 - 0xA1 + byte));
        if (inRange(byte, 0x81, 0x9F) || inRange(byte, 0xE0, 0xFC)) {
          leading_ = byteOf(byte);
          return true;
        }
        return error(out);
      }

      std::uint8_t leading_ = 0;
    };

    class ShiftJisEncoder final : public MultiByteEncoder {
      bool put(char32_t cp, std::string &out) override {
        if (cp <= 0x80) {
          out.push_back(static_cast<char>(cp));
          return true;
        }
        if (cp == 0x00A5) {
          out.push_back('\x5C');
          return true;
        }
        if (cp == 0x203E) {
          out.push_back('\x7E');
          return true;
        }
        if (cp >= 0xFF61 && cp <= 0xFF9F) {
          out.push_back(static_cast<char>(cp - 0xFF61 + 0xA1));
          return true;
        }
        if (cp == 0x2212)
          cp = 0xFF0D;
        const auto pointer = pointerIn(shiftJisReverse(), cp);
        if (!pointer)
          return false;
        const std::uint32_t leading       = *pointer / 188;
        const std::uint32_t leadingOffset = leading < 0x1F ? 0x81 : 0xC1;
        const std::uint32_t trailing      = *pointer % 188;
        const std::uint32_t offset        = trailing < 0x3F ? 0x40 : 0x41;
        return bytes(out, leading + leadingOffset, trailing + offset);
      }
    };

    class EucKrDecoder final : public MultiByteDecoder {
      bool step(int byte, std::string &out) override {
        if (byte == end) {
          if (leading_ == 0)
            return false;
          leading_ = 0;
          return error(out);
        }
        if (leading_ != 0) {
          const int leading = leading_;
          leading_          = 0;
          char32_t cp       = none;
          if (inRange(byte, 0x41, 0xFE))
            cp = codePointAt(kIndex_euc_kr,
                             static_cast<std::uint32_t>((leading - 0x81) * 190 +
                                                        (byte - 0x41)));
          if (cp != none)
            return emit(out, cp);
          if (isAscii(byte))
            restore({byteOf(byte)});
          return error(out);
        }
        if (isAscii(byte))
          return emit(out, static_cast<char32_t>(byte));
        if (inRange(byte, 0x81, 0xFE)) {
          leading_ = byteOf(byte);
          return true;
        }
        return error(out);
      }

      std::uint8_t leading_ = 0;
    };

    class EucKrEncoder final : public MultiByteEncoder {
      bool put(char32_t cp, std::string &out) override {
        if (cp < 0x80) {
          out.push_back(static_cast<char>(cp));
          return true;
        }
        const auto pointer = pointerIn(eucKrReverse(), cp);
        if (!pointer)
          return false;
        return bytes(out, *pointer / 190 + 0x81, *pointer % 190 + 0x41);
      }
    };

  }  // namespace

  std::unique_ptr<Decoder> makeDecoder(Kind kind) {
    switch (kind) {
    case Kind::Gbk:
    case Kind::Gb18030:
      return std::make_unique<Gb18030Decoder>();
    case Kind::Big5:
      return std::make_unique<Big5Decoder>();
    case Kind::ShiftJis:
      return std::make_unique<ShiftJisDecoder>();
    case Kind::EucJp:
      return std::make_unique<EucJpDecoder>();
    case Kind::Iso2022Jp:
      return std::make_unique<Iso2022JpDecoder>();
    case Kind::EucKr:
      return std::make_unique<EucKrDecoder>();
    case Kind::Utf8:
    case Kind::Ascii:
    case Kind::SingleByte:
      break;
    }
    return nullptr;
  }

  std::unique_ptr<Encoder> makeEncoder(Kind kind) {
    switch (kind) {
    case Kind::Gbk:
      return std::make_unique<Gb18030Encoder>(true);
    case Kind::Gb18030:
      return std::make_unique<Gb18030Encoder>(false);
    case Kind::Big5:
      return std::make_unique<Big5Encoder>();
    case Kind::ShiftJis:
      return std::make_unique<ShiftJisEncoder>();
    case Kind::EucJp:
      return std::make_unique<EucJpEncoder>();
    case Kind::Iso2022Jp:
      return std::make_unique<Iso2022JpEncoder>();
    case Kind::EucKr:
      return std::make_unique<EucKrEncoder>();
    case Kind::Utf8:
    case Kind::Ascii:
    case Kind::SingleByte:
      break;
    }
    return nullptr;
  }

}  // namespace telnetica::encoding::cjk
