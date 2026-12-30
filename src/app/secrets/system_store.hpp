#pragma once

#include <memory>

#include "core/secrets/secret_store.hpp"

namespace telnetica::app {

  // The system's password store: the login keychain on macOS (service
  // "org.maldorne.telnetica", account "<mud id>/<character>"), Credential
  // Manager on Windows (target "telnetica:<mud id>/<character>"), the Secret
  // Service through libsecret on Linux (schema
  // "org.maldorne.telnetica.Password"). A build without libsecret gets a
  // store that is not available.
  std::unique_ptr<secrets::SecretStore> makeSystemSecretStore();

}  // namespace telnetica::app
