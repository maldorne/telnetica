#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/config/files.hpp"
#include "core/config/mud.hpp"
#include "core/secrets/secret_store.hpp"
#include "support/temp_dir.hpp"

using namespace telnetica;
using secrets::CharacterEdit;
using Password = CharacterEdit::Password;

namespace {

  std::optional<std::string> kept(secrets::SecretStore &store,
                                  std::string_view mud, std::string_view who) {
    const auto got = store.get(mud, who);
    REQUIRE(got);
    return *got;
  }

  // A library in a temporary folder with one MUD, "m", and its characters.
  struct Library {
    test_support::TempDir      dir;
    config::MudLibrary         muds{dir.path()};
    secrets::MemorySecretStore store;
    std::string                id;

    explicit Library(std::vector<config::Character> characters) {
      muds.load();
      id = *muds.add(
          {.name = "M", .host = "h", .characters = std::move(characters)});
    }

    CharacterEdit same(std::string name, Password p = Password::Keep,
                       std::string password = {}) {
      return {.original    = name,
              .character   = {.name = name},
              .password    = p,
              .newPassword = std::move(password)};
    }
  };

}  // namespace

TEST_CASE("passwords are kept by MUD id and character name") {
  CHECK(secrets::account("maldorne", "Zoe") == "maldorne/Zoe");
  secrets::MemorySecretStore store;
  CHECK_FALSE(kept(store, "m", "Zoe"));
  CHECK(store.has("m", "Zoe") == false);
  REQUIRE(store.set("m", "Zoe", "pw"));
  CHECK(kept(store, "m", "Zoe") == "pw");
  CHECK(store.has("m", "Zoe") == true);
  CHECK_FALSE(kept(store, "other", "Zoe"));
  REQUIRE(store.set("m", "Zoe", "new"));
  CHECK(kept(store, "m", "Zoe") == "new");
  REQUIRE(store.remove("m", "Zoe"));
  CHECK_FALSE(kept(store, "m", "Zoe"));
  CHECK(store.remove("m", "Zoe"));  // nothing kept is no error
}

TEST_CASE("a store that keeps nothing says so") {
  secrets::NoSecretStore none;
  CHECK_FALSE(none.available());
  CHECK(none.get("m", "Zoe").error() == secrets::SecretError::Unavailable);
  CHECK(none.has("m", "Zoe").error() == secrets::SecretError::Unavailable);
}

TEST_CASE("a password moves with its character, and with its MUD") {
  secrets::MemorySecretStore store;
  REQUIRE(store.set("m", "Zoe", "pw"));
  REQUIRE(secrets::move(store, "m", "Zoe", "m", "Zoë"));
  CHECK_FALSE(kept(store, "m", "Zoe"));
  CHECK(kept(store, "m", "Zoë") == "pw");
  REQUIRE(secrets::move(store, "m", "Zoë", "m-2", "Zoë"));
  CHECK(kept(store, "m-2", "Zoë") == "pw");
  CHECK(store.size() == 1);
  CHECK(secrets::move(store, "m", "Nobody", "m", "Somebody"));
  CHECK(store.size() == 1);
}

TEST_CASE("forgetting a MUD's passwords forgets every character's") {
  secrets::MemorySecretStore store;
  REQUIRE(store.set("m", "Zoe", "1"));
  REQUIRE(store.set("m", "Ana", "2"));
  REQUIRE(store.set("other", "Zoe", "3"));
  const config::Mud mud{.id         = "m",
                        .characters = {{.name = "Zoe"}, {.name = "Ana"}}};
  REQUIRE(secrets::removeAll(store, mud));
  CHECK(store.size() == 1);
  CHECK(kept(store, "other", "Zoe") == "3");
}

TEST_CASE("edits save the characters and set, keep and forget passwords") {
  Library lib({{.name = "Zoe"}, {.name = "Ana"}, {.name = "Gone"}});
  REQUIRE(lib.store.set(lib.id, "Zoe", "z"));
  REQUIRE(lib.store.set(lib.id, "Ana", "a"));
  REQUIRE(lib.store.set(lib.id, "Gone", "g"));
  const auto result = secrets::applyCharacterEdits(
      lib.muds, lib.store, lib.id,
      {lib.same("Zoe"),
       lib.same("Ana", Password::Forget),
       {.character   = {.name = " New ", .autoLogin = false},
        .password    = Password::Set,
        .newPassword = "n"}});
  CHECK_FALSE(result.mudError);
  CHECK(result.passwordFailures.empty());
  const auto &chars = lib.muds.find(lib.id)->characters;
  REQUIRE(chars.size() == 3);
  CHECK(chars[2] == config::Character{.name = "New", .autoLogin = false});
  CHECK(kept(lib.store, lib.id, "Zoe") == "z");
  CHECK_FALSE(kept(lib.store, lib.id, "Ana"));
  CHECK_FALSE(kept(lib.store, lib.id, "Gone"));
  CHECK(kept(lib.store, lib.id, "New") == "n");
}

TEST_CASE("a renamed character keeps its password, even in a swap") {
  Library lib({{.name = "Zoe"}, {.name = "Ana"}});
  REQUIRE(lib.store.set(lib.id, "Zoe", "z"));
  REQUIRE(lib.store.set(lib.id, "Ana", "a"));
  const auto result = secrets::applyCharacterEdits(
      lib.muds, lib.store, lib.id,
      {{.original = "Zoe", .character = {.name = "Ana"}},
       {.original = "Ana", .character = {.name = "Zoe"}}});
  CHECK_FALSE(result.mudError);
  CHECK(kept(lib.store, lib.id, "Ana") == "z");
  CHECK(kept(lib.store, lib.id, "Zoe") == "a");
  CHECK(lib.store.size() == 2);
}

TEST_CASE("a renamed character with a new password drops the old one") {
  Library lib({{.name = "Zoe"}});
  REQUIRE(lib.store.set(lib.id, "Zoe", "old"));
  secrets::applyCharacterEdits(lib.muds, lib.store, lib.id,
                               {{.original    = "Zoe",
                                 .character   = {.name = "Zoë"},
                                 .password    = Password::Set,
                                 .newPassword = "new"}});
  CHECK_FALSE(kept(lib.store, lib.id, "Zoe"));
  CHECK(kept(lib.store, lib.id, "Zoë") == "new");
}

TEST_CASE(
    "a new character named like a removed one starts without its password") {
  Library lib({{.name = "Zoe"}});
  REQUIRE(lib.store.set(lib.id, "Zoe", "old"));
  secrets::applyCharacterEdits(lib.muds, lib.store, lib.id,
                               {{.character = {.name = "Zoe"}}});
  CHECK_FALSE(kept(lib.store, lib.id, "Zoe"));
}

TEST_CASE("edits with bad names change nothing") {
  Library lib({{.name = "Zoe"}});
  REQUIRE(lib.store.set(lib.id, "Zoe", "z"));
  const auto result = secrets::applyCharacterEdits(
      lib.muds, lib.store, lib.id,
      {lib.same("Zoe", Password::Forget), {.character = {.name = "zoe"}}});
  CHECK(result.mudError == config::MudError::DuplicateCharacterName);
  CHECK(lib.muds.find(lib.id)->characters.size() == 1);
  CHECK(kept(lib.store, lib.id, "Zoe") == "z");
  CHECK(
      secrets::applyCharacterEdits(lib.muds, lib.store, "nope", {}).mudError ==
      config::MudError::NotFound);
}

TEST_CASE("without a password store the characters are still saved") {
  Library                lib({});
  secrets::NoSecretStore none;
  const auto             result =
      secrets::applyCharacterEdits(lib.muds, none, lib.id,
                                   {{.character   = {.name = "Zoe"},
                                     .password    = Password::Set,
                                     .newPassword = "pw"}});
  CHECK_FALSE(result.mudError);
  CHECK(lib.muds.find(lib.id)->characters.size() == 1);
}
