#include "app/translations.hpp"

#include <wx/stdpaths.h>
#include <wx/translation.h>
#include <wx/uilocale.h>

namespace telnetica::app {

  void setUpTranslations(const std::string &language) {
    wxUILocale::UseDefault();
    // Inside the bundle: Contents/Resources/locale/<lang>/LC_MESSAGES/.
    wxFileTranslationsLoader::AddCatalogLookupPathPrefix(
        wxStandardPaths::Get().GetResourcesDir() + "/locale");
    auto *translations = new wxTranslations;
    wxTranslations::Set(translations);  // takes ownership
    if (!language.empty())
      translations->SetLanguage(wxString::FromUTF8(language));
    translations->AddStdCatalog();
    // Strings in the code are English: no catalog is needed for English.
    translations->AddCatalog("telnetica", wxLANGUAGE_ENGLISH_US);
  }

}  // namespace telnetica::app
