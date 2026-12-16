#include "app/translations.hpp"

#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/translation.h>
#include <wx/uilocale.h>

#include "core/log/debug_log.hpp"

namespace telnetica::app {

  void setUpTranslations(const std::string &language) {
    wxUILocale::UseDefault();
    // Inside the bundle: Contents/Resources/locale/<lang>/LC_MESSAGES/.
    wxFileTranslationsLoader::AddCatalogLookupPathPrefix(
        wxStandardPaths::Get().GetResourcesDir() + "/locale");
    // Windows and Linux builds: beside the executable.
    wxFileTranslationsLoader::AddCatalogLookupPathPrefix(
        wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath() + "/locale");
    auto *translations = new wxTranslations;
    wxTranslations::Set(translations);  // takes ownership
    if (!language.empty())
      translations->SetLanguage(wxString::FromUTF8(language));
    // Both report success for English, which needs no catalog: the strings
    // in the code are English.
    const wxString chosen =
        language.empty()
            ? translations->GetBestTranslation("telnetica", wxLANGUAGE_ENGLISH_US)
            : wxString::FromUTF8(language);
    const auto missing = [&chosen](const char *catalog) {
      log::write("app", std::string("no ") + catalog + " catalog for language " +
                            (chosen.empty() ? std::string("(none)")
                                            : std::string(chosen.utf8_str())));
    };
    if (!translations->AddStdCatalog())
      missing("wxstd");
    if (!translations->AddCatalog("telnetica", wxLANGUAGE_ENGLISH_US))
      missing("telnetica");
  }

}  // namespace telnetica::app
