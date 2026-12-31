#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "core/config/problem.hpp"
#include "core/net/transport_kind.hpp"

namespace telnetica::config {

  // A character the player logs in with on a saved MUD. Its password, when
  // it has one, is kept by a secrets::SecretStore, never in the MUD's file.
  struct Character {
    std::string name{};
    bool        autoLogin = true;  // log in on connecting with it
    bool        operator==(const Character &) const = default;
  };

  // A saved MUD. `id` names its file (muds/<id>.toml) and never changes,
  // even when the MUD is renamed. Passwords are never part of it.
  struct Mud {
    std::string   id{};
    std::string   name{};
    std::string   host{};
    std::uint16_t port     = 4000;
    TransportKind transport = TransportKind::Telnet;
    // WebSocket only (saved for wss and ws): the request target, and the
    // subprotocol offered, none when empty.
    std::string   path = "/";
    std::string   subprotocol{};
    std::string   encoding = "utf-8";
    std::string   preset{};  // its theme while connected; empty: the global one
    std::string   notes{};
    // In the order the player keeps them; names unique ignoring case and
    // accents.
    std::vector<Character> characters{};
    // The last time a connection to it got through, and with which of its
    // characters (empty: none). Never set: it was never connected.
    std::optional<std::chrono::system_clock::time_point> lastConnected{};
    std::string                                          lastCharacter{};
    bool operator==(const Mud &) const = default;
  };

  enum class MudError : std::uint8_t {
    EmptyName,
    MissingHost,
    BadHost,
    BadPort,
    BadPath,
    DuplicateName,
    EmptyCharacterName,
    BadCharacterName,  // control characters: it is sent to the MUD
    DuplicateCharacterName,
    NotFound,
    WriteFailed
  };

  // The rules a MUD's address must meet, the same when loading and saving:
  // a host that is not blank and a port from 1 to 65535. Surrounding spaces
  // are ignored; a host with spaces, control characters, '@', '/' or '\\'
  // inside (a user name, a path or a URL) is BadHost. IPv6 literals, with or
  // without brackets, and non-ASCII names are accepted.
  std::expected<void, MudError> checkAddress(std::string_view host,
                                             std::int64_t     port);

  // A WebSocket request target as it is sent and saved: "/" when blank, and
  // a '/' put in front when missing; bytes outside ASCII are
  // percent-encoded. Nothing when it has spaces, control characters or a
  // '#'.
  std::optional<std::string> normalizePath(std::string_view path);

  // Whether `text` can be offered as WebSocket subprotocols: empty, or HTTP
  // tokens separated by commas (and spaces).
  bool isSubprotocolList(std::string_view text);

  // Trims the characters' names and checks them: not empty, no control
  // characters, unique ignoring case and accents. `add` and `update` check
  // the same way.
  std::expected<void, MudError>
  normalizeCharacters(std::vector<Character> &characters);

  // The character of `mud` called `name` (ignoring case and accents), or
  // null.
  const Character *findCharacter(const Mud &mud, std::string_view name);

  // True for names Windows keeps for devices (con, prn, aux, nul, com1-9,
  // lpt1-9), ignoring case. They are never used as ids, on any platform.
  bool isReservedDeviceName(std::string_view id);

  // Lower-case ASCII letters, digits and single dashes, from any name:
  // "Ñandú MUD!" -> "nandu-mud". May be empty.
  std::string slugify(std::string_view text);

  // A file name for a new MUD called `name`: its slug ("mud" when empty),
  // with -2, -3, ... added until `taken` says no and it is not a Windows
  // device name.
  std::string makeMudId(std::string_view                             name,
                        const std::function<bool(std::string_view)> &taken);

  // The saved MUDs in one directory, sorted by name ignoring case and
  // accents. Names are unique the same way. The last removed MUD can be
  // restored until the next removal, and its id stays reserved until then.
  class MudLibrary {
  public:
    explicit MudLibrary(std::filesystem::path dir);

    // Reads every *.toml file, in file name order. Files that cannot be used,
    // or whose name is already used by an earlier file, are reported, left
    // out of the list, and their ids kept so nothing overwrites them. A
    // folder that cannot be listed is reported too (line 0); a missing one
    // is an empty library.
    std::vector<ConfigProblem> load();

    const std::vector<Mud> &muds() const {
      return muds_;
    }

    const Mud *find(std::string_view id) const;
    const Mud *findByName(std::string_view name) const;

    // Saves a new MUD (its `id` is ignored) and returns the id given to it.
    // Name and host are trimmed; name, host and port are checked as loading
    // checks them, and nothing is written when they fail.
    std::expected<std::string, MudError> add(Mud mud);

    // Saves changes to the MUD with the same id, checked as `add` does.
    std::expected<void, MudError> update(const Mud &mud);

    // Records a connection that got through: only `lastConnected` and
    // `lastCharacter` change.
    std::expected<void, MudError>
    markConnected(std::string_view id, std::string_view character,
                  std::chrono::system_clock::time_point when);

    std::expected<void, MudError> remove(std::string_view id);

    bool canUndo() const {
      return removed_.has_value();
    }

    // The MUD undoRemove would restore, or null.
    const Mud *lastRemoved() const {
      return removed_ ? &*removed_ : nullptr;
    }

    // Restores the last removed MUD with its own id (a new one only if a
    // file took it meanwhile); returns the id. Tried once: after a failure
    // there is nothing left to undo.
    std::expected<std::string, MudError> undoRemove();

  private:
    std::filesystem::path fileFor(std::string_view id) const;
    bool                  taken(std::string_view id) const;
    bool                  nameTaken(std::string_view name,
                                    std::string_view exceptId) const;
    bool                  write(const Mud &mud) const;
    void                  sort();

    std::filesystem::path              dir_;
    std::vector<Mud>                   muds_;
    std::set<std::string, std::less<>> reserved_;
    std::optional<Mud>                 removed_;
  };

}  // namespace telnetica::config
