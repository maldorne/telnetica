#include "core/encoding/encoding.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "core/encoding/cjk.hpp"
#include "core/encoding/utf8.hpp"

namespace telnetica::encoding {

  namespace {

    struct CodepointRange {
      char32_t first;
      char32_t last;
    };

#include "encoding_tables.inc"

    constexpr char32_t replacement = U'\uFFFD';

    char lower(char c) {
      return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }

    bool sameName(std::string_view a, std::string_view b) {
      return a.size() == b.size() &&
             std::equal(a.begin(), a.end(), b.begin(),
                        [](char x, char y) { return lower(x) == lower(y); });
    }

    bool hasAlias(std::string_view aliases, std::string_view name) {
      std::size_t start = 0;
      while (start <= aliases.size()) {
        const auto comma = aliases.find(',', start);
        const auto alias = aliases.substr(
            start, comma == std::string_view::npos ? std::string_view::npos
                                                   : comma - start);
        if (!alias.empty() && sameName(alias, name))
          return true;
        if (comma == std::string_view::npos)
          return false;
        start = comma + 1;
      }
      return false;
    }

    template <std::size_t N>
    bool inRanges(const CodepointRange (&ranges)[N], char32_t cp) {
      const auto it = std::upper_bound(
          std::begin(ranges), std::end(ranges), cp,
          [](char32_t value, const CodepointRange &r) {
            return value < r.first;
          });
      return it != std::begin(ranges) && cp <= std::prev(it)->last;
    }

    // UTF-8 decoder of the WHATWG Encoding Standard: one U+FFFD per maximal
    // invalid subpart.
    class Utf8Decoder final : public Decoder {
    public:
      void decode(std::string_view bytes, std::string &out) override {
        std::size_t i = 0;
        while (i < bytes.size()) {
          const auto b = static_cast<unsigned char>(bytes[i]);
          if (needed_ == 0) {
            ++i;
            if (b <= 0x7F) {
              out.push_back(static_cast<char>(b));
            } else if (b >= 0xC2 && b <= 0xDF) {
              needed_ = 1;
              cp_     = b & 0x1F;
            } else if (b >= 0xE0 && b <= 0xEF) {
              if (b == 0xE0)
                lower_ = 0xA0;
              if (b == 0xED)
                upper_ = 0x9F;
              needed_ = 2;
              cp_     = b & 0x0F;
            } else if (b >= 0xF0 && b <= 0xF4) {
              if (b == 0xF0)
                lower_ = 0x90;
              if (b == 0xF4)
                upper_ = 0x8F;
              needed_ = 3;
              cp_     = b & 0x07;
            } else {
              utf8::append(out, replacement);
            }
            continue;
          }
          if (b < lower_ || b > upper_) {
            // Not a continuation: the sequence so far is one error, and this
            // byte starts over (so `i` does not advance).
            reset();
            utf8::append(out, replacement);
            continue;
          }
          ++i;
          lower_ = 0x80;
          upper_ = 0xBF;
          cp_    = (cp_ << 6) | (b & 0x3F);
          if (++seen_ == needed_) {
            utf8::append(out, cp_);
            reset();
          }
        }
      }

      void flush(std::string &out) override {
        if (needed_ != 0) {
          reset();
          utf8::append(out, replacement);
        }
      }

    private:
      void reset() {
        cp_     = 0;
        needed_ = 0;
        seen_   = 0;
        lower_  = 0x80;
        upper_  = 0xBF;
      }

      char32_t      cp_     = 0;
      int           needed_ = 0;
      int           seen_   = 0;
      unsigned char lower_  = 0x80;
      unsigned char upper_  = 0xBF;
    };

    class Utf8Encoder final : public Encoder {
    public:
      void encode(std::string_view utf8, std::string &out) override {
        out.append(utf8);
      }
    };

    // ASCII and the single-byte encodings: the lower half is ASCII, the
    // upper half comes from a table (absent for ASCII: all invalid).
    class SingleByteDecoder final : public Decoder {
    public:
      explicit SingleByteDecoder(const char32_t *table) : table_(table) {}

      void decode(std::string_view bytes, std::string &out) override {
        for (const char c : bytes) {
          const auto b = static_cast<unsigned char>(c);
          if (b < 0x80)
            out.push_back(c);
          else
            utf8::append(out, table_ ? table_[b - 0x80] : replacement);
        }
      }

      void flush(std::string &) override {}

    private:
      const char32_t *table_;
    };

    class SingleByteEncoder final : public Encoder {
    public:
      explicit SingleByteEncoder(const char32_t *table) {
        if (!table)
          return;
        for (int i = 0; i < 128; ++i)
          if (table[i] != replacement)
            reverse_.emplace_back(table[i], static_cast<char>(0x80 + i));
        std::stable_sort(
            reverse_.begin(), reverse_.end(),
            [](const auto &a, const auto &b) { return a.first < b.first; });
      }

      void encode(std::string_view utf8, std::string &out) override {
        std::size_t pos = 0;
        while (pos < utf8.size()) {
          const char32_t cp = utf8::next(utf8, pos);
          if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
            continue;
          }
          const auto it = std::lower_bound(
              reverse_.begin(), reverse_.end(), cp,
              [](const auto &entry, char32_t v) { return entry.first < v; });
          out.push_back(it != reverse_.end() && it->first == cp ? it->second
                                                                 : '?');
        }
      }

    private:
      std::vector<std::pair<char32_t, char>> reverse_;
    };

  }  // namespace

  std::span<const EncodingInfo> encodings() {
    return kEncodings;
  }

  const EncodingInfo *findEncoding(std::string_view name) {
    if (name.empty())
      return nullptr;
    for (const auto &info : kEncodings)
      if (sameName(info.id, name) || hasAlias(info.aliases, name))
        return &info;
    return nullptr;
  }

  std::unique_ptr<Decoder> makeDecoder(const EncodingInfo &info) {
    if (info.kind == Kind::Utf8)
      return std::make_unique<Utf8Decoder>();
    if (auto decoder = cjk::makeDecoder(info.kind))
      return decoder;
    return std::make_unique<SingleByteDecoder>(info.table);
  }

  std::unique_ptr<Encoder> makeEncoder(const EncodingInfo &info) {
    if (info.kind == Kind::Utf8)
      return std::make_unique<Utf8Encoder>();
    if (auto encoder = cjk::makeEncoder(info.kind))
      return encoder;
    return std::make_unique<SingleByteEncoder>(info.table);
  }

  int charWidth(char32_t cp) {
    if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0))
      return 0;
    if (cp < 0x300)
      return 1;
    if (inRanges(kZeroWidthRanges, cp))
      return 0;
    if (inRanges(kWideRanges, cp))
      return 2;
    return 1;
  }

}  // namespace telnetica::encoding
