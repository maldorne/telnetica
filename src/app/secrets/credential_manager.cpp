// Windows: Credential Manager, generic credentials.
#ifdef _WIN32

#include <string>

#include <windows.h>
// After windows.h, which it needs.
#include <wincred.h>

#include "app/secrets/system_store.hpp"
#include "core/log/debug_log.hpp"

namespace telnetica::app {

  namespace {

    using secrets::SecretError;

    std::wstring wide(std::string_view utf8) {
      if (utf8.empty())
        return {};
      const int n = MultiByteToWideChar(
          CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
      std::wstring out(static_cast<std::size_t>(n), L'\0');
      MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                          static_cast<int>(utf8.size()), out.data(), n);
      return out;
    }

    std::wstring target(std::string_view mudId, std::string_view character) {
      return wide("telnetica:" + secrets::account(mudId, character));
    }

    SecretError errorFor(DWORD error, const char *what) {
      log::write("secrets", std::string("credential ") + what +
                                " failed: " + std::to_string(error));
      return error == ERROR_ACCESS_DENIED           ? SecretError::Denied
             : error == ERROR_NO_SUCH_LOGON_SESSION ? SecretError::Unavailable
                                                    : SecretError::Failed;
    }

    class CredentialStore final : public secrets::SecretStore {
    public:
      bool available() const override {
        return true;
      }

      std::expected<std::optional<std::string>, SecretError>
      get(std::string_view mudId, std::string_view character) override {
        const std::wstring name       = target(mudId, character);
        PCREDENTIALW       credential = nullptr;
        if (!CredReadW(name.c_str(), CRED_TYPE_GENERIC, 0, &credential)) {
          const DWORD error = GetLastError();
          if (error == ERROR_NOT_FOUND)
            return std::optional<std::string>();
          return std::unexpected(errorFor(error, "read"));
        }
        std::string password(
            reinterpret_cast<const char *>(credential->CredentialBlob),
            credential->CredentialBlobSize);
        // The system's copy is wiped before it goes back to the heap.
        SecureZeroMemory(credential->CredentialBlob,
                         credential->CredentialBlobSize);
        CredFree(credential);
        return std::optional<std::string>(std::move(password));
      }

      std::expected<void, SecretError> set(std::string_view mudId,
                                           std::string_view character,
                                           std::string_view password) override {
        std::wstring name = target(mudId, character);
        std::wstring user = wide(character);
        std::string  blob(password);
        CREDENTIALW  credential{};
        credential.Type               = CRED_TYPE_GENERIC;
        credential.TargetName         = name.data();
        credential.UserName           = user.data();
        credential.CredentialBlobSize = static_cast<DWORD>(blob.size());
        credential.CredentialBlob     = reinterpret_cast<LPBYTE>(blob.data());
        credential.Persist            = CRED_PERSIST_LOCAL_MACHINE;
        const bool ok                 = CredWriteW(&credential, 0);
        SecureZeroMemory(blob.data(), blob.size());
        if (!ok)
          return std::unexpected(errorFor(GetLastError(), "write"));
        return {};
      }

      std::expected<void, SecretError>
      remove(std::string_view mudId, std::string_view character) override {
        const std::wstring name = target(mudId, character);
        if (!CredDeleteW(name.c_str(), CRED_TYPE_GENERIC, 0)) {
          const DWORD error = GetLastError();
          if (error != ERROR_NOT_FOUND)
            return std::unexpected(errorFor(error, "delete"));
        }
        return {};
      }
    };

  }  // namespace

  std::unique_ptr<secrets::SecretStore> makeSystemSecretStore() {
    return std::make_unique<CredentialStore>();
  }

}  // namespace telnetica::app

#endif
