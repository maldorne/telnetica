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

  toml::date_time toTomlTime(std::chrono::system_clock::time_point t) {
    const auto seconds = std::chrono::floor<std::chrono::seconds>(t);
    const auto days    = std::chrono::floor<std::chrono::days>(seconds);
    const std::chrono::year_month_day ymd{days};
    const std::chrono::hh_mm_ss       hms{seconds - days};
    return toml::date_time{
        toml::date{static_cast<int>(ymd.year()),
                   static_cast<unsigned>(ymd.month()),
                   static_cast<unsigned>(ymd.day())},
        toml::time{static_cast<unsigned>(hms.hours().count()),
                   static_cast<unsigned>(hms.minutes().count()),
                   static_cast<unsigned>(hms.seconds().count())},
        toml::time_offset{}};
  }

  std::optional<std::chrono::system_clock::time_point>
  fromTomlTime(const toml::date_time &dt) {
    if (!dt.offset)
      return std::nullopt;
    const std::chrono::year_month_day ymd{std::chrono::year{dt.date.year},
                                          std::chrono::month{dt.date.month},
                                          std::chrono::day{dt.date.day}};
    if (!ymd.ok())
      return std::nullopt;
    return std::chrono::system_clock::time_point{std::chrono::sys_days{ymd}} +
           std::chrono::hours{dt.time.hour} +
           std::chrono::minutes{dt.time.minute} +
           std::chrono::seconds{dt.time.second} -
           std::chrono::minutes{dt.offset->minutes};
  }

}  // namespace telnetica::config
