#pragma once

#include <vector>

#include "core/config/mud.hpp"
#include "core/config/paths.hpp"
#include "core/config/problem.hpp"
#include "core/config/settings.hpp"
#include "core/session/engine.hpp"

namespace telnetica::app {

  // What the window needs from the application. Everything here lives as
  // long as the app.
  struct AppContext {
    Engine                             &engine;
    config::Paths                       paths;
    config::SettingsStore              &settings;
    config::MudLibrary                 &muds;
    std::vector<config::ConfigProblem>  problems;  // found at start, shown once
  };

}  // namespace telnetica::app
