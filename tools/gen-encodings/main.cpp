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

  std::vector<Entry> readManifest(const fs::path &dir) {
    std::vector<Entry> out;
    for (const auto &line : lines(dir / "manifest.txt")) {
      if (trim(line).empty() || line[0] == '#')
        continue;
      const auto f = split(line, '|');
      if (f.size() != 4)
        throw std::runtime_error("manifest.txt: bad line: " + line);
      out.push_back({f[0], f[1], f[2], f[3]});
    }
    return out;
  }

  // Two formats: unicode.org ("0xBB 0xUUUU #name") and WHATWG indexes
  // ("pointer 0xUUUU name", where the byte is 0x80 + pointer).
  std::array<std::uint32_t, 128> readTable(const fs::path &file) {
    std::array<std::uint32_t, 128> table;
    table.fill(0xFFFD);
    for (const auto &raw : lines(file)) {
      const auto w = words(raw.substr(0, raw.find('#')));
      if (w.size() < 2 || !w[1].starts_with("0x"))
        continue;  // comment, or a byte the file leaves undefined
      const std::uint32_t byte = w[0].starts_with("0x")
                                     ? hex(w[0])
                                     : 0x80 + static_cast<std::uint32_t>(
                                                  std::stoul(w[0]));
      const std::uint32_t cp = hex(w[1]);
      if (byte < 0x80) {
        if (cp != byte)
          throw std::runtime_error(file.string() + ": lower half is not ASCII");
        continue;
      }
      if (byte > 0xFF)
        throw std::runtime_error(file.string() + ": byte out of range");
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

  // East Asian Wide (W) and Fullwidth (F) take two columns.
  Ranges readWide(const fs::path &file) {
    Ranges out;
    for (const auto &raw : lines(file)) {
      const auto content = trim(raw.substr(0, raw.find('#')));
      if (content.empty())
        continue;
      const auto f = split(content, ';');
      if (f.size() < 2 || (f[1] != "W" && f[1] != "F"))
        continue;
      const auto dots = f[0].find("..");
      if (dots == std::string::npos)
        out.push_back({hex(f[0]), hex(f[0])});
      else
        out.push_back({hex(f[0].substr(0, dots)), hex(f[0].substr(dots + 2))});
    }
    return merge(std::move(out));
  }

  // Combining marks and format characters take no column, except the soft
  // hyphen, which terminals show. Hangul medial vowels and final consonants
  // join the syllable before them.
  Ranges readZeroWidth(const fs::path &file) {
    Ranges out{{0x1160, 0x11FF}};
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
      o += std::format("  {{\"{}\", \"{}\", \"{}\", Kind::{}, {}}},\n", e.id,
                       e.display, e.aliases, kindOf(e),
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
