// Copies a documentation content folder, expanding generated tables in
// every Markdown page:
//   telnetica-docs-data <content dir> <staging dir> [repository root]
// The repository root is where third-party-notices.md is read from.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "docs-data/tables.hpp"

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  if (argc != 3 && argc != 4) {
    std::cerr << "usage: telnetica-docs-data <content dir> <staging dir> [repository root]\n";
    return 2;
  }
  const fs::path in = argv[1], out = argv[2];
  const fs::path notices = argc == 4 ? fs::path(argv[3]) / "third-party-notices.md" : fs::path();
  if (!fs::is_directory(in)) {
    std::cerr << "telnetica-docs-data: " << in.string() << " is not a folder\n";
    return 1;
  }
  fs::remove_all(out);
  fs::create_directories(out);
  for (const auto &entry : fs::recursive_directory_iterator(in)) {
    const fs::path target = out / fs::relative(entry.path(), in);
    if (entry.is_directory()) {
      fs::create_directories(target);
      continue;
    }
    fs::create_directories(target.parent_path());
    if (entry.path().extension() != ".md") {
      fs::copy_file(entry.path(), target);
      continue;
    }
    std::ifstream     file(entry.path(), std::ios::binary);
    const std::string page{std::istreambuf_iterator<char>(file), {}};
    std::ofstream     written(target, std::ios::binary);
    written << telnetica::docs::expandGenerated(page, notices);
    if (!written) {
      std::cerr << "telnetica-docs-data: could not write " << target.string() << "\n";
      return 1;
    }
  }
  return 0;
}
