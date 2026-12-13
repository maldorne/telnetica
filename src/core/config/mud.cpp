#include "core/config/mud.hpp"

#include <algorithm>
#include <system_error>
#include <utility>

#include "core/config/files.hpp"
#include "core/config/toml_file.hpp"
#include "core/encoding/encoding.hpp"
#include "core/text/fold.hpp"

namespace telnetica::config {

  namespace fs = std::filesystem;

  namespace {

    constexpr std::size_t kMaxSlug = 40;

    std::expected<Mud, ConfigProblem> mudFrom(const toml::table &t,
                                              const fs::path    &file) {
      const auto problem = [&file](const toml::node *node, std::string message) {
        const int line = node ? static_cast<int>(node->source().begin.line) : 1;
        return std::unexpected(ConfigProblem{file, line, std::move(message)});
      };
      Mud m;
      m.id            = file.stem().string();
      const auto host = t["host"].value<std::string>();
      if (!host || trimAscii(*host).empty())
        return problem(t.get("host"), "host is missing");
      const auto port = t["port"].value<std::int64_t>();
      if (!port || *port < 1 || *port > 65535)
        return problem(t.get("port"), "port must be a number from 1 to 65535");
      m.host = std::string(trimAscii(*host));
      m.port = static_cast<std::uint16_t>(*port);
      m.name = std::string(trimAscii(t["name"].value_or(std::string{})));
      if (m.name.empty())
        m.name = m.host;
      if (const auto e = t["encoding"].value<std::string>())
        if (const auto *info = encoding::findEncoding(*e))
          m.encoding = std::string(info->id);
      m.preset = t["preset"].value_or(std::string{});
      m.notes  = t["notes"].value_or(std::string{});
      return m;
    }

    std::string formatMud(const Mud &m) {
      toml::table t{{"name", m.name},
                    {"host", m.host},
                    {"port", static_cast<std::int64_t>(m.port)},
                    {"encoding", m.encoding}};
      if (!m.preset.empty())
        t.insert("preset", m.preset);
      if (!m.notes.empty())
        t.insert("notes", m.notes);
      return formatToml(t);
    }

  }  // namespace

  std::string slugify(std::string_view text) {
    std::string out;
    for (const char c : foldForSearch(text)) {
      const bool keep = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
      if (keep)
        out.push_back(c);
      else if (!out.empty() && out.back() != '-')
        out.push_back('-');
      if (out.size() >= kMaxSlug)
        break;
    }
    while (!out.empty() && out.back() == '-')
      out.pop_back();
    return out;
  }

  std::string makeMudId(std::string_view                             name,
                        const std::function<bool(std::string_view)> &taken) {
    std::string base = slugify(name);
    if (base.empty())
      base = "mud";
    std::string id = base;
    for (int n = 2; taken(id); ++n)
      id = base + "-" + std::to_string(n);
    return id;
  }

  MudLibrary::MudLibrary(fs::path dir) : dir_(std::move(dir)) {}

  std::vector<ConfigProblem> MudLibrary::load() {
    muds_.clear();
    reserved_.clear();
    removed_.reset();
    std::vector<ConfigProblem> problems;
    std::error_code            ec;
    for (const auto &entry : fs::directory_iterator(dir_, ec)) {
      if (!entry.is_regular_file(ec) || entry.path().extension() != ".toml")
        continue;
      const auto parsed = readToml(entry.path());
      if (parsed && !*parsed)
        continue;  // removed between listing and reading
      auto mud = parsed ? mudFrom(**parsed, entry.path())
                        : std::expected<Mud, ConfigProblem>(
                              std::unexpected(parsed.error()));
      if (!mud) {
        problems.push_back(mud.error());
        reserved_.insert(entry.path().stem().string());
        continue;
      }
      muds_.push_back(std::move(*mud));
    }
    sort();
    std::ranges::sort(problems, {}, &ConfigProblem::file);
    return problems;
  }

  const Mud *MudLibrary::find(std::string_view id) const {
    const auto it = std::ranges::find_if(
        muds_, [id](const Mud &m) { return m.id == id; });
    return it == muds_.end() ? nullptr : &*it;
  }

  const Mud *MudLibrary::findByName(std::string_view name) const {
    const std::string key = foldForSearch(trimAscii(name));
    for (const auto &m : muds_)
      if (foldForSearch(m.name) == key)
        return &m;
    return nullptr;
  }

  bool MudLibrary::nameTaken(std::string_view name,
                             std::string_view exceptId) const {
    const Mud *other = findByName(name);
    return other && other->id != exceptId;
  }

  std::expected<std::string, MudError> MudLibrary::add(Mud mud) {
    mud.name = std::string(trimAscii(mud.name));
    if (mud.name.empty())
      return std::unexpected(MudError::EmptyName);
    if (nameTaken(mud.name, {}))
      return std::unexpected(MudError::DuplicateName);
    mud.id = makeMudId(mud.name, [this](std::string_view id) { return taken(id); });
    if (!write(mud))
      return std::unexpected(MudError::WriteFailed);
    std::string id = mud.id;
    muds_.push_back(std::move(mud));
    sort();
    return id;
  }

  std::expected<void, MudError> MudLibrary::update(const Mud &mud) {
    const auto it = std::ranges::find_if(
        muds_, [&mud](const Mud &m) { return m.id == mud.id; });
    if (it == muds_.end())
      return std::unexpected(MudError::NotFound);
    Mud next  = mud;
    next.name = std::string(trimAscii(next.name));
    if (next.name.empty())
      return std::unexpected(MudError::EmptyName);
    if (nameTaken(next.name, next.id))
      return std::unexpected(MudError::DuplicateName);
    if (!write(next))
      return std::unexpected(MudError::WriteFailed);
    *it = std::move(next);
    sort();
    return {};
  }

  std::expected<void, MudError> MudLibrary::remove(std::string_view id) {
    const auto it = std::ranges::find_if(
        muds_, [id](const Mud &m) { return m.id == id; });
    if (it == muds_.end())
      return std::unexpected(MudError::NotFound);
    std::error_code ec;
    fs::remove(fileFor(id), ec);
    if (ec)
      return std::unexpected(MudError::WriteFailed);
    removed_ = std::move(*it);
    muds_.erase(it);
    return {};
  }

  std::expected<std::string, MudError> MudLibrary::undoRemove() {
    if (!removed_)
      return std::unexpected(MudError::NotFound);
    if (nameTaken(removed_->name, {}))
      return std::unexpected(MudError::DuplicateName);
    Mud mud = *removed_;
    if (taken(mud.id))
      mud.id = makeMudId(mud.name, [this](std::string_view id) { return taken(id); });
    if (!write(mud))
      return std::unexpected(MudError::WriteFailed);
    removed_.reset();
    std::string id = mud.id;
    muds_.push_back(std::move(mud));
    sort();
    return id;
  }

  fs::path MudLibrary::fileFor(std::string_view id) const {
    return dir_ / (std::string(id) + ".toml");
  }

  bool MudLibrary::taken(std::string_view id) const {
    if (find(id) || reserved_.contains(id))
      return true;
    std::error_code ec;
    return fs::exists(fileFor(id), ec);
  }

  bool MudLibrary::write(const Mud &mud) const {
    return writeFileAtomic(fileFor(mud.id), formatMud(mud));
  }

  void MudLibrary::sort() {
    std::ranges::sort(muds_, [](const Mud &a, const Mud &b) {
      const auto fa = foldForSearch(a.name);
      const auto fb = foldForSearch(b.name);
      return fa != fb ? fa < fb : a.id < b.id;
    });
  }

}  // namespace telnetica::config
