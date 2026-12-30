#include "core/secrets/secret_store.hpp"

#include <algorithm>
#include <set>

#include "core/log/debug_log.hpp"

namespace telnetica::secrets {

  std::expected<bool, SecretError>
  SecretStore::has(std::string_view mudId, std::string_view character) {
    const auto password = get(mudId, character);
    if (!password)
      return std::unexpected(password.error());
    return password->has_value();
  }

  std::string account(std::string_view mudId, std::string_view character) {
    std::string out(mudId);
    out += '/';
    out += character;
    return out;
  }

  std::expected<std::optional<std::string>, SecretError>
  MemorySecretStore::get(std::string_view mudId, std::string_view character) {
    const auto it = secrets_.find(account(mudId, character));
    if (it == secrets_.end())
      return std::optional<std::string>();
    return std::optional<std::string>(it->second);
  }

  std::expected<void, SecretError>
  MemorySecretStore::set(std::string_view mudId, std::string_view character,
                         std::string_view password) {
    secrets_.insert_or_assign(account(mudId, character), std::string(password));
    return {};
  }

  std::expected<void, SecretError>
  MemorySecretStore::remove(std::string_view mudId,
                            std::string_view character) {
    secrets_.erase(account(mudId, character));
    return {};
  }

  std::expected<void, SecretError> move(SecretStore     &store,
                                        std::string_view fromMud,
                                        std::string_view fromCharacter,
                                        std::string_view toMud,
                                        std::string_view toCharacter) {
    if (fromMud == toMud && fromCharacter == toCharacter)
      return {};
    const auto password = store.get(fromMud, fromCharacter);
    if (!password)
      return std::unexpected(password.error());
    if (!*password)
      return {};
    if (const auto set = store.set(toMud, toCharacter, **password); !set)
      return set;
    return store.remove(fromMud, fromCharacter);
  }

  std::expected<void, SecretError> removeAll(SecretStore       &store,
                                             const config::Mud &mud) {
    std::expected<void, SecretError> result;
    for (const auto &c : mud.characters)
      if (const auto done = store.remove(mud.id, c.name); !done && result)
        result = done;
    return result;
  }

  EditResult applyCharacterEdits(config::MudLibrary &muds, SecretStore &store,
                                 std::string_view                  mudId,
                                 const std::vector<CharacterEdit> &edits) {
    using Password = CharacterEdit::Password;
    EditResult         result;
    const config::Mud *saved = muds.find(mudId);
    if (!saved) {
      result.mudError = config::MudError::NotFound;
      return result;
    }
    const std::vector<config::Character> before = saved->characters;
    config::Mud                          next   = *saved;
    next.characters.clear();
    for (const auto &e : edits)
      next.characters.push_back(e.character);
    if (const auto done = muds.update(next); !done) {
      result.mudError = done.error();
      return result;
    }
    const config::Mud &now = *muds.find(mudId);  // names trimmed
    if (!store.available())
      return result;

    const auto failed = [&result](const std::string &name) {
      if (std::ranges::find(result.passwordFailures, name) ==
          result.passwordFailures.end())
        result.passwordFailures.push_back(name);
    };
    // Read first, then forget, then store: a swap of two names, or a new
    // character named like a removed one, comes out right.
    struct Carry {
      std::size_t index;
      std::string password;
    };
    std::vector<Carry>    carried;
    std::set<std::string> forget;  // saved names whose password goes
    for (std::size_t i = 0; i < edits.size(); ++i) {
      const auto       &e    = edits[i];
      const std::string name = now.characters[i].name;
      if (e.original.empty() || e.original == name) {
        if (e.password == Password::Forget && !e.original.empty())
          forget.insert(e.original);
        continue;
      }
      forget.insert(e.original);
      if (e.password != Password::Keep)
        continue;
      const auto password = store.get(mudId, e.original);
      if (!password) {
        failed(name);
        forget.erase(e.original);  // not lost: left where it was
        continue;
      }
      if (*password)
        carried.push_back({i, **password});
    }
    for (const auto &c : before) {
      const bool kept = std::ranges::any_of(
          edits, [&c](const CharacterEdit &e) { return e.original == c.name; });
      if (!kept)
        forget.insert(c.name);
    }
    for (const auto &name : forget)
      if (!store.remove(mudId, name)) {
        log::write("secrets", "a password could not be forgotten");
        failed(name);
      }
    for (const auto &carry : carried)
      if (!store.set(mudId, now.characters[carry.index].name, carry.password))
        failed(now.characters[carry.index].name);
    for (std::size_t i = 0; i < edits.size(); ++i) {
      const auto &name = now.characters[i].name;
      if (edits[i].password == Password::Set &&
          !store.set(mudId, name, edits[i].newPassword))
        failed(name);
    }
    return result;
  }

}  // namespace telnetica::secrets
