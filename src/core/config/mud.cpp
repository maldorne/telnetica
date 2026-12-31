#include "core/config/mud.hpp"

#include <algorithm>
#include <system_error>
#include <utility>

#include "core/config/files.hpp"
#include "core/config/paths.hpp"
#include "core/config/toml_file.hpp"
#include "core/encoding/encoding.hpp"
#include "core/text/fold.hpp"

namespace telnetica::config {

  namespace fs = std::filesystem;

  namespace {

    constexpr std::size_t kMaxSlug = 40;

    std::expected<Mud, ConfigProblem> mudFrom(const toml::table &t,
                                              const fs::path    &file) {
      const auto problem = [&file](const toml::node *node, ProblemCode code) {
        const int line = node ? static_cast<int>(node->source().begin.line) : 1;
        return std::unexpected(
            ConfigProblem{.file = file, .line = line, .code = code});
      };
      Mud m;
      m.id            = pathToUtf8(file.stem());
      const auto host = t["host"].value<std::string>();
      const auto port = t["port"].value<std::int64_t>();
      if (const auto ok =
              checkAddress(host.value_or(std::string{}), port.value_or(0));
          !ok) {
        if (ok.error() == MudError::MissingHost)
          return problem(t.get("host"), ProblemCode::MissingHost);
        if (ok.error() == MudError::BadHost)
          return problem(t.get("host"), ProblemCode::BadHost);
        return problem(t.get("port"), ProblemCode::BadPort);
      }
      m.host = std::string(trimAscii(*host));
      m.port = static_cast<std::uint16_t>(*port);
      // A word this version does not know (a newer transport) leaves the
      // MUD out rather than connect it some other way.
      if (const auto *node = t.get("transport")) {
        const auto word = node->value<std::string>();
        const auto kind = word ? transportFromId(*word) : std::nullopt;
        if (!kind)
          return std::unexpected(
              ConfigProblem{.file = file,
                            .line = static_cast<int>(node->source().begin.line),
                            .code = ProblemCode::UnknownTransport,
                            .detail = word.value_or(std::string{})});
        m.transport = *kind;
      }
      // Like an unknown encoding, a path or subprotocol that cannot be used
      // falls back to the default.
      if (isWebSocket(m.transport)) {
        if (const auto path = normalizePath(t["path"].value_or(std::string{})))
          m.path = *path;
        const std::string subprotocol(
            trimAscii(t["subprotocol"].value_or(std::string{})));
        if (isSubprotocolList(subprotocol))
          m.subprotocol = subprotocol;
      }
      m.name = std::string(trimAscii(t["name"].value_or(std::string{})));
      if (m.name.empty())
        m.name = m.host;
      if (const auto e = t["encoding"].value<std::string>())
        if (const auto *info = encoding::findEncoding(*e))
          m.encoding = std::string(info->id);
      m.preset = t["preset"].value_or(std::string{});
      m.notes  = t["notes"].value_or(std::string{});
      // A character that cannot be used (no name, a name used already) is
      // left out; the MUD is still loaded, and the next save drops it.
      if (const auto *list = t["characters"].as_array()) {
        for (const auto &node : *list) {
          const auto *entry = node.as_table();
          if (!entry)
            continue;
          std::vector<Character> one = m.characters;
          one.push_back({.name      = (*entry)["name"].value_or(std::string{}),
                         .autoLogin = (*entry)["auto_login"].value_or(true)});
          if (normalizeCharacters(one))
            m.characters = std::move(one);
        }
      }
      if (const auto dt = t["last_connected"].value<toml::date_time>())
        m.lastConnected = fromTomlTime(*dt);
      m.lastCharacter = t["last_character"].value_or(std::string{});
      return m;
    }

    // Trims the name and host and checks them as loading would.
    std::expected<void, MudError> normalize(Mud &mud) {
      mud.name = std::string(trimAscii(mud.name));
      if (mud.name.empty())
        return std::unexpected(MudError::EmptyName);
      mud.host = std::string(trimAscii(mud.host));
      if (const auto ok = checkAddress(mud.host, mud.port); !ok)
        return ok;
      const auto path = normalizePath(mud.path);
      mud.subprotocol = std::string(trimAscii(mud.subprotocol));
      if (!path || !isSubprotocolList(mud.subprotocol))
        return std::unexpected(MudError::BadPath);
      mud.path = *path;
      return normalizeCharacters(mud.characters);
    }

    std::string formatMud(const Mud &m) {
      toml::table t{{"name", m.name},
                    {"host", m.host},
                    {"port", static_cast<std::int64_t>(m.port)},
                    {"transport", transportId(m.transport)},
                    {"encoding", m.encoding}};
      if (isWebSocket(m.transport)) {
        t.insert("path", m.path);
        if (!m.subprotocol.empty())
          t.insert("subprotocol", m.subprotocol);
      }
      if (!m.preset.empty())
        t.insert("preset", m.preset);
      if (!m.notes.empty())
        t.insert("notes", m.notes);
      if (!m.characters.empty()) {
        toml::array list;
        for (const auto &c : m.characters)
          list.push_back(
              toml::table{{"name", c.name}, {"auto_login", c.autoLogin}});
        t.insert("characters", std::move(list));
      }
      if (m.lastConnected) {
        t.insert("last_connected", toTomlTime(*m.lastConnected));
        if (!m.lastCharacter.empty())
          t.insert("last_character", m.lastCharacter);
      }
      return formatToml(t);
    }

  }  // namespace

  std::expected<void, MudError> checkAddress(std::string_view host,
                                             std::int64_t     port) {
    host = trimAscii(host);
    if (host.empty())
      return std::unexpected(MudError::MissingHost);
    for (std::size_t i = 0; i < host.size(); ++i) {
      const auto c = static_cast<unsigned char>(host[i]);
      // U+0080 to U+00A0 (C1 controls and no-break space) in UTF-8.
      const bool c1 = c == 0xC2 && i + 1 < host.size() &&
                      static_cast<unsigned char>(host[i + 1]) >= 0x80 &&
                      static_cast<unsigned char>(host[i + 1]) <= 0xA0;
      if (c <= 0x20 || c == 0x7F || c == '@' || c == '/' || c == '\\' || c1)
        return std::unexpected(MudError::BadHost);
    }
    if (port < 1 || port > 65535)
      return std::unexpected(MudError::BadPort);
    return {};
  }

  std::optional<std::string> normalizePath(std::string_view path) {
    path = trimAscii(path);
    std::string out;
    if (!path.starts_with('/'))
      out = "/";
    for (const char ch : path) {
      const auto c = static_cast<unsigned char>(ch);
      if (c <= 0x20 || c == 0x7F || c == '#')
        return std::nullopt;
      if (c >= 0x80) {
        static constexpr char kHex[] = "0123456789ABCDEF";
        out += '%';
        out += kHex[c >> 4];
        out += kHex[c & 0x0F];
      } else {
        out += ch;
      }
    }
    return out;
  }

  bool isSubprotocolList(std::string_view text) {
    if (trimAscii(text).empty())
      return true;
    // RFC 9110 tchar: ALPHA, DIGIT and !#$%&'*+-.^_`|~
    static constexpr std::string_view kSymbols = "!#$%&'*+-.^_`|~";
    for (;;) {
      const auto             comma = text.find(',');
      const std::string_view item  = trimAscii(text.substr(0, comma));
      if (item.empty())
        return false;
      for (const char c : item)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') ||
              kSymbols.find(c) != std::string_view::npos))
          return false;
      if (comma == std::string_view::npos)
        return true;
      text.remove_prefix(comma + 1);
    }
  }

  std::expected<void, MudError>
  normalizeCharacters(std::vector<Character> &characters) {
    std::set<std::string, std::less<>> seen;
    for (auto &c : characters) {
      c.name = std::string(trimAscii(c.name));
      if (c.name.empty())
        return std::unexpected(MudError::EmptyCharacterName);
      for (const char ch : c.name)
        if (static_cast<unsigned char>(ch) < 0x20 || ch == 0x7F)
          return std::unexpected(MudError::BadCharacterName);
      if (!seen.insert(foldForSearch(c.name)).second)
        return std::unexpected(MudError::DuplicateCharacterName);
    }
    return {};
  }

  const Character *findCharacter(const Mud &mud, std::string_view name) {
    const std::string key = foldForSearch(trimAscii(name));
    for (const auto &c : mud.characters)
      if (foldForSearch(c.name) == key)
        return &c;
    return nullptr;
  }

  bool isReservedDeviceName(std::string_view id) {
    std::string lower(id);
    for (char &c : lower)
      if (c >= 'A' && c <= 'Z')
        c = static_cast<char>(c + 32);
    if (lower == "con" || lower == "prn" || lower == "aux" || lower == "nul")
      return true;
    return lower.size() == 4 &&
           (lower.starts_with("com") || lower.starts_with("lpt")) &&
           lower[3] >= '1' && lower[3] <= '9';
  }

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
    for (int n = 2; isReservedDeviceName(id) || taken(id); ++n)
      id = base + "-" + std::to_string(n);
    return id;
  }

  MudLibrary::MudLibrary(fs::path dir) : dir_(std::move(dir)) {}

  std::vector<ConfigProblem> MudLibrary::load() {
    muds_.clear();
    reserved_.clear();
    removed_.reset();
    std::vector<ConfigProblem> problems;
    const auto listingFailed = [&](const std::error_code &ec) {
      problems.push_back({.file  = dir_,
                          .code  = ProblemCode::FolderUnreadable,
                          .error = ec});
    };
    std::vector<fs::path>  files;
    std::error_code        ec;
    fs::directory_iterator it(dir_, ec);
    if (ec == std::errc::no_such_file_or_directory)
      ec.clear();  // nothing saved yet
    for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
      std::error_code typeEc;
      if (it->is_regular_file(typeEc) && it->path().extension() == ".toml")
        files.push_back(it->path());
    }
    if (ec)
      listingFailed(ec);
    // Sorted, so the same file wins every time two share a name.
    std::ranges::sort(files);
    for (const auto &file : files) {
      const auto parsed = readToml(file);
      if (parsed && !*parsed)
        continue;  // removed between listing and reading
      auto mud = parsed ? mudFrom(**parsed, file)
                        : std::expected<Mud, ConfigProblem>(
                              std::unexpected(parsed.error()));
      if (mud) {
        if (const Mud *same = findByName(mud->name)) {
          const toml::node *name = (**parsed).get("name");
          const int line = name ? static_cast<int>(name->source().begin.line) : 1;
          mud = std::unexpected(ConfigProblem{.file   = file,
                                              .line   = line,
                                              .code   = ProblemCode::DuplicateName,
                                              .detail = same->name});
        }
      }
      if (!mud) {
        problems.push_back(mud.error());
        reserved_.insert(pathToUtf8(file.stem()));
        continue;
      }
      muds_.push_back(std::move(*mud));
    }
    sort();
    std::ranges::stable_sort(problems, {}, &ConfigProblem::file);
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
    if (const auto ok = normalize(mud); !ok)
      return std::unexpected(ok.error());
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
    Mud next = mud;
    if (const auto ok = normalize(next); !ok)
      return std::unexpected(ok.error());
    if (nameTaken(next.name, next.id))
      return std::unexpected(MudError::DuplicateName);
    if (!write(next))
      return std::unexpected(MudError::WriteFailed);
    *it = std::move(next);
    sort();
    return {};
  }

  std::expected<void, MudError>
  MudLibrary::markConnected(std::string_view id, std::string_view character,
                            std::chrono::system_clock::time_point when) {
    const auto it = std::ranges::find(muds_, id, &Mud::id);
    if (it == muds_.end())
      return std::unexpected(MudError::NotFound);
    Mud next           = *it;
    next.lastConnected = std::chrono::floor<std::chrono::seconds>(when);
    next.lastCharacter = std::string(character);
    if (!write(next))
      return std::unexpected(MudError::WriteFailed);
    *it = std::move(next);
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
    // One try: a failed undo is not kept, so its id is free again.
    Mud mud = std::move(*removed_);
    removed_.reset();
    if (nameTaken(mud.name, {}))
      return std::unexpected(MudError::DuplicateName);
    if (taken(mud.id))
      mud.id = makeMudId(mud.name, [this](std::string_view id) { return taken(id); });
    if (!write(mud))
      return std::unexpected(MudError::WriteFailed);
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
    if (removed_ && removed_->id == id)
      return true;  // kept for undo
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
