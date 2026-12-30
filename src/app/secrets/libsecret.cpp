// Linux and other systems: the Secret Service (GNOME Keyring, KWallet)
// through libsecret, when the build found it; otherwise no store.
#if !defined(__APPLE__) && !defined(_WIN32)

#include "app/secrets/system_store.hpp"

#ifdef TELNETICA_LIBSECRET

#include <algorithm>
#include <string>

#include <libsecret/secret.h>

#include "core/log/debug_log.hpp"

namespace telnetica::app {

  namespace {

    using secrets::SecretError;

    const SecretSchema *schema() {
      static const SecretSchema s = [] {
        SecretSchema made{};
        made.name          = "org.maldorne.telnetica.Password";
        made.flags         = SECRET_SCHEMA_NONE;
        made.attributes[0] = {"mud", SECRET_SCHEMA_ATTRIBUTE_STRING};
        made.attributes[1] = {"character", SECRET_SCHEMA_ATTRIBUTE_STRING};
        return made;
      }();
      return &s;
    }

    SecretError errorFor(GError *error, const char *what) {
      log::write("secrets",
                 std::string("secret service ") + what +
                     " failed: " + (error ? error->message : "unknown error"));
      const bool denied =
          error && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
      if (error)
        g_error_free(error);
      return denied ? SecretError::Denied : SecretError::Failed;
    }

    class LibsecretStore final : public secrets::SecretStore {
    public:
      bool available() const override {
        return true;
      }

      std::expected<std::optional<std::string>, SecretError>
      get(std::string_view mudId, std::string_view character) override {
        const std::string mud(mudId);
        const std::string who(character);
        GError           *error    = nullptr;
        gchar            *password = secret_password_lookup_sync(
            schema(), nullptr, &error, "mud", mud.c_str(), "character",
            who.c_str(), static_cast<char *>(nullptr));
        if (error)
          return std::unexpected(errorFor(error, "lookup"));
        if (!password)
          return std::optional<std::string>();
        std::string out(password);
        secret_password_free(password);
        return std::optional<std::string>(std::move(out));
      }

      std::expected<void, SecretError> set(std::string_view mudId,
                                           std::string_view character,
                                           std::string_view password) override {
        const std::string mud(mudId);
        const std::string who(character);
        const std::string label =
            "Telnetica (" + secrets::account(mudId, character) + ")";
        std::string secret(password);
        GError     *error = nullptr;
        const bool  ok    = secret_password_store_sync(
            schema(), SECRET_COLLECTION_DEFAULT, label.c_str(), secret.c_str(),
            nullptr, &error, "mud", mud.c_str(), "character", who.c_str(),
            static_cast<char *>(nullptr));
        std::fill(secret.begin(), secret.end(), '\0');
        if (!ok || error)
          return std::unexpected(errorFor(error, "store"));
        return {};
      }

      std::expected<void, SecretError>
      remove(std::string_view mudId, std::string_view character) override {
        const std::string mud(mudId);
        const std::string who(character);
        GError           *error = nullptr;
        // False with no error: there was nothing to forget.
        secret_password_clear_sync(schema(), nullptr, &error, "mud",
                                   mud.c_str(), "character", who.c_str(),
                                   static_cast<char *>(nullptr));
        if (error)
          return std::unexpected(errorFor(error, "clear"));
        return {};
      }
    };

  }  // namespace

  std::unique_ptr<secrets::SecretStore> makeSystemSecretStore() {
    return std::make_unique<LibsecretStore>();
  }

}  // namespace telnetica::app

#else

namespace telnetica::app {

  std::unique_ptr<secrets::SecretStore> makeSystemSecretStore() {
    return std::make_unique<secrets::NoSecretStore>();
  }

}  // namespace telnetica::app

#endif
#endif
