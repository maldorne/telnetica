// Generates encoding_tables.inc from the public data in data/encodings:
// the upper half of every single-byte encoding, the registry from
// manifest.txt, and the zero-width and wide code point ranges.
//
// Usage: gen-encodings <data dir> <output file>
// The output is rewritten only when its content changes, so an unchanged
// build stays unchanged.
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

  struct Entry {
    std::string id;
    std::string display;
    std::string aliases;
    std::string file;
  };

  using Ranges = std::vector<std::pair<std::uint32_t, std::uint32_t>>;

  std::string trim(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r");
    if (first == std::string_view::npos)
      return {};
    const auto last = s.find_last_not_of(" \t\r");
    return std::string(s.substr(first, last - first + 1));
  }

  std::vector<std::string> split(std::string_view s, char separator) {
    std::vector<std::string> out;
    std::size_t              start = 0;
    for (std::size_t at; (at = s.find(separator, start)) != s.npos;
         start = at + 1)
      out.push_back(trim(s.substr(start, at - start)));
    out.push_back(trim(s.substr(start)));
    return out;
  }

  std::vector<std::string> words(std::string_view s) {
    std::vector<std::string> out;
    std::istringstream       in{std::string(s)};
    for (std::string w; in >> w;)
      out.push_back(w);
    return out;
  }

  std::vector<std::string> lines(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
      throw std::runtime_error("cannot read " + file.string());
    std::vector<std::string> out;
    for (std::string line; std::getline(in, line);) {
      if (!line.empty() && line.back() == '\r')
        line.pop_back();
      out.push_back(std::move(line));
    }
    return out;
  }

  std::uint32_t hex(const std::string &s) {
    return static_cast<std::uint32_t>(std::stoul(s, nullptr, 16));
  }

  // Parse failures must say where they are.
  std::runtime_error
  failAt(const fs::path &file, std::size_t line, const std::string &what) {
    return std::runtime_error(
        std::format("{}:{}: {}", file.string(), line, what));
  }

  std::string cEscape(const std::string &s) {
    std::string out;
    for (const char c : s) {
      if (c == '"' || c == '\\')
        out.push_back('\\');
      out.push_back(c);
    }
    return out;
  }

  // Aliases are a comma separated list; spaces around each one are noise.
  std::string normalizeAliases(const std::string &aliases) {
    std::string out;
    for (const auto &a : split(aliases, ',')) {
      if (a.empty())
        continue;
      if (!out.empty())
        out += ',';
      out += a;
    }
    return out;
  }

  std::vector<Entry> readManifest(const fs::path &dir) {
    std::vector<Entry> out;
    const auto file = dir / "manifest.txt";
    std::size_t number = 0;
    for (const auto &line : lines(file)) {
      ++number;
      if (trim(line).empty() || line[0] == '#')
        continue;
      const auto f = split(line, '|');
      if (f.size() != 4)
        throw failAt(file, number, "bad line: " + line);
      out.push_back({f[0], f[1], normalizeAliases(f[2]), f[3]});
    }
    return out;
  }

  // Two formats: unicode.org ("0xBB 0xUUUU #name") and WHATWG indexes
  // ("pointer 0xUUUU name", where the byte is 0x80 + pointer).
  std::array<std::uint32_t, 128> readTable(const fs::path &file) {
    std::array<std::uint32_t, 128> table;
    table.fill(0xFFFD);
    std::array<bool, 128> seen{};
    std::size_t           number = 0;
    for (const auto &raw : lines(file)) {
      ++number;
      const auto w = words(raw.substr(0, raw.find('#')));
      if (w.size() < 2 || !w[1].starts_with("0x"))
        continue;  // comment, or a byte the file leaves undefined
      std::uint32_t byte, cp;
      try {
        byte = w[0].starts_with("0x")
                   ? hex(w[0])
                   : 0x80 + static_cast<std::uint32_t>(std::stoul(w[0]));
        cp   = hex(w[1]);
      } catch (const std::exception &) {
        throw failAt(file, number, "bad number: " + trim(raw));
      }
      if (byte < 0x80) {
        if (cp != byte)
          throw failAt(file, number, "lower half is not ASCII");
        continue;
      }
      if (byte > 0xFF)
        throw failAt(file, number, "byte out of range");
      if (seen[byte - 0x80])
        throw failAt(file, number,
                     std::format("byte 0x{:02X} defined twice", byte));
      seen[byte - 0x80]  = true;
      table[byte - 0x80] = cp;
    }
    return table;
  }

  Ranges merge(Ranges r) {
    std::sort(r.begin(), r.end());
    Ranges out;
    for (const auto &[first, last] : r) {
      if (!out.empty() && first <= out.back().second + 1)
        out.back().second = std::max(out.back().second, last);
      else
        out.push_back({first, last});
    }
    return out;
  }

  Ranges subtract(const Ranges &from, const Ranges &listed) {
    Ranges out;
    for (auto [first, last] : from) {
      for (const auto &[lo, hi] : listed) {
        if (hi < first || lo > last)
          continue;
        if (lo > first)
          out.push_back({first, lo - 1});
        if (hi >= last) {
          first = last + 1;
          break;
        }
        first = hi + 1;
      }
      if (first <= last)
        out.push_back({first, last});
    }
    return out;
  }

  // East Asian Wide (W) and Fullwidth (F) take two columns. Code points the
  // file does not list at all, inside the blocks reserved for ideographs,
  // default to wide.
  Ranges readWide(const fs::path &file) {
    Ranges      out;
    Ranges      listed;
    std::size_t number = 0;
    for (const auto &raw : lines(file)) {
      ++number;
      const auto content = trim(raw.substr(0, raw.find('#')));
      if (content.empty())
        continue;
      const auto f = split(content, ';');
      if (f.size() < 2)
        throw failAt(file, number, "bad line: " + content);
      std::pair<std::uint32_t, std::uint32_t> range;
      try {
        const auto dots = f[0].find("..");
        range = dots == std::string::npos
                    ? std::pair{hex(f[0]), hex(f[0])}
                    : std::pair{hex(f[0].substr(0, dots)),
                                hex(f[0].substr(dots + 2))};
      } catch (const std::exception &) {
        throw failAt(file, number, "bad code point: " + f[0]);
      }
      listed.push_back(range);
      if (f[1] == "W" || f[1] == "F")
        out.push_back(range);
    }
    const Ranges defaults{{0x3400, 0x4DBF},   {0x4E00, 0x9FFF},
                          {0xF900, 0xFAFF},   {0x20000, 0x2FFFD},
                          {0x30000, 0x3FFFD}};
    for (const auto &r : subtract(defaults, merge(std::move(listed))))
      out.push_back(r);
    return merge(std::move(out));
  }

  // Combining marks and format characters take no column, except the soft
  // hyphen, which terminals show. Hangul medial vowels and final consonants
  // join the syllable before them.
  Ranges readZeroWidth(const fs::path &file) {
    Ranges out{{0x1160, 0x11FF}, {0xD7B0, 0xD7FF}};
    for (const auto &raw : lines(file)) {
      const auto f = split(raw, ';');
      if (f.size() < 3)
        continue;
      const auto cp = hex(f[0]);
      if (f[2] == "Mn" || f[2] == "Me" || (f[2] == "Cf" && cp != 0x00AD))
        out.push_back({cp, cp});
    }
    return merge(std::move(out));
  }

  std::string tableName(const std::string &id) {
    std::string name = "kTable_" + id;
    std::replace(name.begin(), name.end(), '-', '_');
    return name;
  }

  std::string kindOf(const Entry &e) {
    if (e.file != "-")
      return "SingleByte";
    if (e.id == "utf-8")
      return "Utf8";
    if (e.id == "ascii")
      return "Ascii";
    throw std::runtime_error("manifest.txt: no data file for " + e.id);
  }

  void writeRanges(std::string &o, const char *name, const Ranges &ranges) {
    o += std::format("inline constexpr CodepointRange {}[] = {{\n", name);
    for (const auto &[first, last] : ranges)
      o += std::format("  {{0x{:05X}, 0x{:05X}}},\n", first, last);
    o += "};\n\n";
  }

  std::string generate(const fs::path &dir) {
    const auto  entries = readManifest(dir);
    std::string o = "// Generated by tools/gen-encodings from data/encodings. "
                    "Do not edit.\n\n";
    for (const auto &e : entries) {
      if (e.file == "-")
        continue;
      const auto table = readTable(dir / e.file);
      o += std::format("inline constexpr char32_t {}[128] = {{\n",
                       tableName(e.id));
      for (std::size_t i = 0; i < table.size(); ++i)
        o += std::format("{}0x{:04X},{}", i % 8 == 0 ? "  " : " ", table[i],
                         i % 8 == 7 ? "\n" : "");
      o += "};\n\n";
    }
    o += "inline constexpr EncodingInfo kEncodings[] = {\n";
    for (const auto &e : entries)
      o += std::format("  {{\"{}\", \"{}\", \"{}\", Kind::{}, {}}},\n", cEscape(e.id),
                       cEscape(e.display), cEscape(e.aliases), kindOf(e),
                       e.file == "-" ? "nullptr" : tableName(e.id));
    o += "};\n\n";
    writeRanges(o, "kZeroWidthRanges",
                readZeroWidth(dir / "unicode-data.txt"));
    writeRanges(o, "kWideRanges", readWide(dir / "east-asian-width.txt"));
    return o;
  }

}  // namespace

int main(int argc, char **argv) {
  if (argc != 3) {
    std::cerr << "usage: gen-encodings <data dir> <output file>\n";
    return 2;
  }
  try {
    const std::string content = generate(argv[1]);
    const fs::path    output  = argv[2];
    if (fs::exists(output)) {
      std::ifstream      in(output, std::ios::binary);
      std::ostringstream old;
      old << in.rdbuf();
      if (old.str() == content)
        return 0;
    }
    const fs::path temp = output.string() + ".tmp";
    {
      std::ofstream out(temp, std::ios::binary);
      out << content;
      if (!out)
        throw std::runtime_error("cannot write " + temp.string());
    }
    fs::rename(temp, output);
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "gen-encodings: " << e.what() << "\n";
    return 1;
  }
}
