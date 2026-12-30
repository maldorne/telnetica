#pragma once

#include <memory>
#include <vector>

#include "core/config/known_hosts.hpp"
#include "core/config/mud.hpp"
#include "core/config/paths.hpp"
#include "core/config/problem.hpp"
#include "core/config/settings.hpp"
#include "core/config/user_themes.hpp"
#include "core/directory/fetch.hpp"
#include "core/secrets/secret_store.hpp"
#include "core/session/engine.hpp"

namespace telnetica::app {

  // What the window needs from the application. Everything here lives as
  // long as the app.
  struct AppContext {
    Engine                             &engine;
    config::Paths                       paths;
    config::SettingsStore              &settings;
    config::MudLibrary                 &muds;
    config::ThemeLibrary               &themes;  // the user's own
    // Shared with the sessions, which pin keys on the engine thread.
    std::shared_ptr<config::KnownHosts> knownHosts;
    // The characters' passwords: the system's store, or one in memory for
    // the demo scenes.
    secrets::SecretStore               &secrets;
    std::vector<config::ConfigProblem>  problems;  // found at start, shown once
    // Fetches the MUD directory: over HTTPS, or the demo's fixture; null in
    // a build without TLS.
    std::shared_ptr<directory::Fetcher> directoryFetcher{};
    // Asks GitHub for newer releases; null in a build without TLS.
    std::shared_ptr<directory::Fetcher> updateFetcher{};
    // False in demo scenes and measurements, and with the environment
    // variable TELNETICA_NO_UPDATE_CHECK set: nothing is ever checked.
    bool updateChecks = true;
  };

}  // namespace telnetica::app
