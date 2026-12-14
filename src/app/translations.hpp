#pragma once

#include <string>

namespace telnetica::app {

  // Loads the interface catalogs. `language` is "en", "es", or empty to
  // follow the system's preferred languages. Call once, before any window.
  void setUpTranslations(const std::string &language);

}  // namespace telnetica::app
