#include "core/config/toml_file.hpp"

#include <sstream>
#include <system_error>

#include "core/config/files.hpp"
#include "core/config/paths.hpp"

namespace telnetica::config {

  std::expected<std::optional<toml::table>, ConfigProblem>
  readToml(const std::filesystem::path &file) {
    std::error_code ec;
    const bool      exists = std::filesystem::exists(file, ec);
    if (ec)
      return std::unexpected(ConfigProblem{
          .file = file, .code = ProblemCode::FileUnchecked, .error = ec});
    if (!exists)
      return std::optional<toml::table>{};
    const auto content = readFile(file);
    if (!content)
      return std::unexpected(
          ConfigProblem{.file = file, .code = ProblemCode::FileUnreadable});
    try {
      return std::optional<toml::table>{toml::parse(*content, pathToUtf8(file))};
    } catch (const toml::parse_error &e) {
      return std::unexpected(
          ConfigProblem{.file   = file,
                        .line   = static_cast<int>(e.source().begin.line),
                        .code   = ProblemCode::Parse,
                        .detail = std::string(e.description())});
    }
  }

  std::string formatToml(const toml::table &table) {
    std::ostringstream out;
    out << table << '\n';
    return out.str();
  }

}  // namespace telnetica::config
