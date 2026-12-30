#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/config/mud.hpp"

namespace telnetica::secrets {

  enum class SecretError : std::uint8_t {
    Unavailable,  // no password store on this system
    Denied,       // the user or the system refused access
    Failed        // anything else; the debug log says what
  };

  // Where the characters' passwords are kept: the system's keychain, never
  // a file of ours. A password is found by the MUD's id and the character's
  // name, as typed (the account "<mud id>/<character>"). Used on the UI
  // thread only.
  class SecretStore {
  public:
    virtual ~SecretStore() = default;

    // False when this system has no store (a Linux without libsecret): the
    // calls below then fail with Unavailable.
    virtual bool available() const = 0;

    // The password, or nothing when none is kept.
    virtual std::expected<std::optional<std::string>, SecretError>
    get(std::string_view mudId, std::string_view character) = 0;

    // Whether a password is kept, without reading it (so the system does
    // not ask the user for it).
    virtual std::expected<bool, SecretError> has(std::string_view mudId,
                                                 std::string_view character);

    // Keeps `password`, replacing any kept before.
    virtual std::expected<void, SecretError> set(std::string_view mudId,
                                                 std::string_view character,
                                                 std::string_view password) = 0;

    // Forgets the password; nothing kept is no error.
    virtual std::expected<void, SecretError>
    remove(std::string_view mudId, std::string_view character) = 0;
  };

  // The account a password is kept under: "<mud id>/<character>". MUD ids
  // have no '/', so the two parts never mix.
  std::string account(std::string_view mudId, std::string_view character);

  // In memory only, for the tests and the demo scenes.
  class MemorySecretStore final : public SecretStore {
  public:
    bool available() const override {
      return true;
    }
    std::expected<std::optional<std::string>, SecretError>
    get(std::string_view mudId, std::string_view character) override;
    std::expected<void, SecretError> set(std::string_view mudId,
                                         std::string_view character,
                                         std::string_view password) override;
    std::expected<void, SecretError>
    remove(std::string_view mudId, std::string_view character) override;

    std::size_t size() const {
      return secrets_.size();
    }

  private:
    std::map<std::string, std::string, std::less<>> secrets_;
  };

  // A store that keeps nothing: available() is false.
  class NoSecretStore final : public SecretStore {
  public:
    bool available() const override {
      return false;
    }
    std::expected<std::optional<std::string>, SecretError>
    get(std::string_view, std::string_view) override {
      return std::unexpected(SecretError::Unavailable);
    }
    std::expected<void, SecretError> set(std::string_view, std::string_view,
                                         std::string_view) override {
      return std::unexpected(SecretError::Unavailable);
    }
    std::expected<void, SecretError> remove(std::string_view,
                                            std::string_view) override {
      return std::unexpected(SecretError::Unavailable);
    }
  };

  // Moves a kept password from one character (or MUD) to another; nothing
  // kept is no error. Used when a character is renamed or a MUD restored
  // under another id.
  std::expected<void, SecretError> move(SecretStore     &store,
                                        std::string_view fromMud,
                                        std::string_view fromCharacter,
                                        std::string_view toMud,
                                        std::string_view toCharacter);

  // Forgets the passwords of every character of `mud`. Returns the first
  // error, after trying them all.
  std::expected<void, SecretError> removeAll(SecretStore       &store,
                                             const config::Mud &mud);

  // A change to one character in the Characters sheet. `original` is the
  // name it was saved with (empty for a new one).
  struct CharacterEdit {
    enum class Password : std::uint8_t {
      Keep,
      Set,
      Forget
    };
    std::string       original;
    config::Character character;
    Password          password = Password::Keep;
    std::string       newPassword;  // for Set
  };

  struct EditResult {
    // Saving the MUD failed: nothing was changed. Empty when it was saved.
    std::optional<config::MudError> mudError;
    // The MUD was saved but some passwords could not be stored, moved or
    // forgotten: the characters' names.
    std::vector<std::string> passwordFailures;
  };

  // Saves `edits` as the characters of the MUD `mudId` (in their order);
  // characters saved before and not in `edits` are removed. Then the
  // passwords follow: kept, set or forgotten as asked, moved with a
  // rename, forgotten with a removal.
  EditResult applyCharacterEdits(config::MudLibrary &muds, SecretStore &store,
                                 std::string_view                  mudId,
                                 const std::vector<CharacterEdit> &edits);

}  // namespace telnetica::secrets
