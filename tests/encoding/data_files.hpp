#pragma once

#include <cstdio>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace encoding_test {

  inline std::string dataDir() {
    return std::string(TELNETICA_SOURCE_DIR) + "/data/encodings/";
  }

  struct ManifestEntry {
    std::string id;
    std::string file;
  };

  inline std::string trimmed(const std::string &s) {
    const auto first = s.find_first_not_of(" \t\r");
    if (first == std::string::npos)
      return {};
    const auto last = s.find_last_not_of(" \t\r");
    return s.substr(first, last - first + 1);
  }

  inline std::vector<ManifestEntry> readManifest() {
    std::ifstream in(dataDir() + "manifest.txt");
    if (!in)
      throw std::runtime_error("cannot open manifest.txt");
    std::vector<ManifestEntry> out;
    std::string                line;
    while (std::getline(in, line)) {
      if (line.empty() || line[0] == '#')
        continue;
      std::vector<std::string> fields;
      std::size_t              start = 0;
      for (std::size_t bar; (bar = line.find('|', start)) != std::string::npos;
           start = bar + 1)
        fields.push_back(trimmed(line.substr(start, bar - start)));
      fields.push_back(trimmed(line.substr(start)));
      out.push_back({fields.at(0), fields.at(3)});
    }
    return out;
  }

  // Byte (0x80..0xFF) to code point, as the file says. Bytes the file leaves
  // undefined are absent.
  inline std::map<int, char32_t> readMapping(const std::string &file) {
    std::ifstream in(dataDir() + file);
    if (!in)
      throw std::runtime_error("cannot open " + file);
    std::map<int, char32_t> out;
    std::string             line;
    while (std::getline(in, line)) {
      if (line.empty() || line[0] == '#')
        continue;
      unsigned byte = 0, cp = 0;
      if (std::sscanf(line.c_str(), "0x%x 0x%x", &byte, &cp) == 2) {
        // unicode.org: byte, code point
      } else if (std::sscanf(line.c_str(), " %u 0x%x", &byte, &cp) == 2) {
        byte += 0x80;  // WHATWG: pointer, code point
      } else {
        continue;
      }
      if (byte >= 0x80)
        out[static_cast<int>(byte)] = static_cast<char32_t>(cp);
    }
    return out;
  }

}  // namespace encoding_test
