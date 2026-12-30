// macOS: the user's login keychain, generic passwords.
#ifdef __APPLE__

#include <string>

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

#include "app/secrets/system_store.hpp"
#include "core/log/debug_log.hpp"

namespace telnetica::app {

  namespace {

    using secrets::SecretError;

    constexpr const char *kService = "org.maldorne.telnetica";

    // Owns a Core Foundation object.
    template <typename T>
    class Cf {
    public:
      explicit Cf(T ref = nullptr) : ref_(ref) {}
      ~Cf() {
        if (ref_)
          CFRelease(ref_);
      }
      Cf(const Cf &)            = delete;
      Cf &operator=(const Cf &) = delete;
      T   get() const {
        return ref_;
      }
      T *out() {
        return &ref_;
      }

    private:
      T ref_;
    };

    CFStringRef cfString(std::string_view text) {
      return CFStringCreateWithBytes(
          nullptr, reinterpret_cast<const UInt8 *>(text.data()),
          static_cast<CFIndex>(text.size()), kCFStringEncodingUTF8, false);
    }

    // The query that finds one password.
    CFMutableDictionaryRef query(std::string_view mudId,
                                 std::string_view character) {
      CFMutableDictionaryRef q =
          CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                    &kCFTypeDictionaryValueCallBacks);
      const Cf<CFStringRef> service(cfString(kService));
      const Cf<CFStringRef> account(
          cfString(secrets::account(mudId, character)));
      CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
      CFDictionarySetValue(q, kSecAttrService, service.get());
      CFDictionarySetValue(q, kSecAttrAccount, account.get());
      return q;
    }

    SecretError errorFor(OSStatus status, const char *what) {
      log::write("secrets", std::string("keychain ") + what +
                                " failed: " + std::to_string(status));
      switch (status) {
      case errSecUserCanceled:
      case errSecAuthFailed:
      case errSecInteractionNotAllowed:
        return SecretError::Denied;
      case errSecNotAvailable:
      case errSecNoSuchKeychain:
        return SecretError::Unavailable;
      default:
        return SecretError::Failed;
      }
    }

    class KeychainStore final : public secrets::SecretStore {
    public:
      bool available() const override {
        return true;
      }

      std::expected<std::optional<std::string>, SecretError>
      get(std::string_view mudId, std::string_view character) override {
        Cf<CFMutableDictionaryRef> q(query(mudId, character));
        CFDictionarySetValue(q.get(), kSecReturnData, kCFBooleanTrue);
        CFDictionarySetValue(q.get(), kSecMatchLimit, kSecMatchLimitOne);
        Cf<CFTypeRef>  result;
        const OSStatus status = SecItemCopyMatching(q.get(), result.out());
        if (status == errSecItemNotFound)
          return std::optional<std::string>();
        if (status != errSecSuccess)
          return std::unexpected(errorFor(status, "read"));
        if (!result.get() || CFGetTypeID(result.get()) != CFDataGetTypeID())
          return std::unexpected(SecretError::Failed);
        const auto data = static_cast<CFDataRef>(result.get());
        return std::optional<std::string>(
            std::string(reinterpret_cast<const char *>(CFDataGetBytePtr(data)),
                        static_cast<std::size_t>(CFDataGetLength(data))));
      }

      // Asks for no data, so the system does not ask the user.
      std::expected<bool, SecretError>
      has(std::string_view mudId, std::string_view character) override {
        Cf<CFMutableDictionaryRef> q(query(mudId, character));
        CFDictionarySetValue(q.get(), kSecMatchLimit, kSecMatchLimitOne);
        const OSStatus status = SecItemCopyMatching(q.get(), nullptr);
        if (status == errSecItemNotFound)
          return false;
        if (status != errSecSuccess)
          return std::unexpected(errorFor(status, "lookup"));
        return true;
      }

      std::expected<void, SecretError> set(std::string_view mudId,
                                           std::string_view character,
                                           std::string_view password) override {
        const Cf<CFDataRef>        data(CFDataCreate(
            nullptr, reinterpret_cast<const UInt8 *>(password.data()),
            static_cast<CFIndex>(password.size())));
        Cf<CFMutableDictionaryRef> q(query(mudId, character));
        Cf<CFMutableDictionaryRef> change(CFDictionaryCreateMutable(
            nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks));
        CFDictionarySetValue(change.get(), kSecValueData, data.get());
        OSStatus status = SecItemUpdate(q.get(), change.get());
        if (status == errSecItemNotFound) {
          // What Keychain Access shows for it.
          const Cf<CFStringRef> label(cfString(
              "Telnetica (" + secrets::account(mudId, character) + ")"));
          CFDictionarySetValue(q.get(), kSecAttrLabel, label.get());
          CFDictionarySetValue(q.get(), kSecValueData, data.get());
          status = SecItemAdd(q.get(), nullptr);
        }
        if (status != errSecSuccess)
          return std::unexpected(errorFor(status, "write"));
        return {};
      }

      std::expected<void, SecretError>
      remove(std::string_view mudId, std::string_view character) override {
        const Cf<CFMutableDictionaryRef> q(query(mudId, character));
        const OSStatus                   status = SecItemDelete(q.get());
        if (status != errSecSuccess && status != errSecItemNotFound)
          return std::unexpected(errorFor(status, "delete"));
        return {};
      }
    };

  }  // namespace

  std::unique_ptr<secrets::SecretStore> makeSystemSecretStore() {
    return std::make_unique<KeychainStore>();
  }

}  // namespace telnetica::app

#endif
