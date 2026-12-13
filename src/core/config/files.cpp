#include "core/config/files.hpp"

#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace telnetica::config {

  namespace fs = std::filesystem;

  std::optional<std::string> readFile(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
      return std::nullopt;
    std::string content((std::istreambuf_iterator<char>(in)),
                        std::istreambuf_iterator<char>());
    if (in.bad())
      return std::nullopt;
    return content;
  }

  bool writeFileAtomic(const fs::path &file, std::string_view content,
                       std::string *error) {
    const auto fail = [error](std::string why) {
      if (error)
        *error = std::move(why);
      return false;
    };
    std::error_code ec;
    if (file.has_parent_path()) {
      fs::create_directories(file.parent_path(), ec);
      if (ec)
        return fail(ec.message());
    }
    fs::path temp = file;
    temp += ".tmp";
    {
      std::ofstream out(temp, std::ios::binary | std::ios::trunc);
      if (!out)
        return fail("cannot create " + temp.string());
      out.write(content.data(), static_cast<std::streamsize>(content.size()));
      out.flush();
      if (!out) {
        out.close();
        fs::remove(temp, ec);
        return fail("cannot write " + temp.string());
      }
    }
    fs::rename(temp, file, ec);
    if (ec) {
      std::error_code ignored;
      fs::remove(temp, ignored);
      return fail(ec.message());
    }
    return true;
  }

}  // namespace telnetica::config
