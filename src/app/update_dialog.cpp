#include "app/update_dialog.hpp"

#include <utility>

#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include "app/app_icon.hpp"
#include "app/platform.hpp"
#include "app/text.hpp"
#include "core/update/version.hpp"

namespace telnetica::app {

  UpdateDialog::UpdateDialog(wxWindow *parent, const update::Release &release,
                             const std::string &currentVersion, bool dark,
                             std::function<void()> onSkip)
      : wxDialog(parent, wxID_ANY, tr("Software Update")), tag_(release.tag) {
    setAppIcon(this);
    auto *heading = new wxStaticText(
        this, wxID_ANY, tr("A new version of Telnetica is available"));
    heading->SetFont(heading->GetFont().Bold());
    const wxString available = wxString::Format(
        // TRANSLATORS: the first %s is the new version, the second the one
        // running, as in "Telnetica 0.2.0 is available — you have 0.1.1."
        tr("Telnetica %s is available — you have %s."),
        fromUtf8(update::toString(release.version)), fromUtf8(currentVersion));
    auto *text = new wxStaticText(this, wxID_ANY, available);

    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->Add(heading, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    outer->AddSpacer(8);
    outer->Add(text, wxSizerFlags().Border(wxLEFT | wxRIGHT, 20));
    if (!release.notes.empty()) {
      auto *notesLabel = new wxStaticText(this, wxID_ANY, tr("Release notes:"));
      auto *notes      = new wxTextCtrl(
          this, wxID_ANY, fromUtf8(release.notes), wxDefaultPosition,
          wxSize(FromDIP(480), FromDIP(200)), wxTE_MULTILINE | wxTE_READONLY);
      setAccessibleLabel(notes, tr("Release notes"));
      outer->AddSpacer(16);
      outer->Add(notesLabel, wxSizerFlags().Border(wxLEFT | wxRIGHT, 20));
      outer->AddSpacer(6);
      outer->Add(notes, wxSizerFlags(1).Expand().Border(wxLEFT | wxRIGHT, 20));
    }

    auto *skip     = new wxButton(this, wxID_ANY, tr("Skip This Version"));
    auto *later    = new wxButton(this, wxID_CANCEL, tr("Remind Me Later"));
    auto *download = new wxButton(this, wxID_OK, tr("Download"));
    setAccessibleLabel(skip, tr("Skip This Version"));
    setAccessibleLabel(later, tr("Remind Me Later"));
    setAccessibleLabel(download, tr("Download"));
    download->SetDefault();
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(skip, wxSizerFlags().CenterVertical());
    buttons->AddStretchSpacer();
    buttons->Add(later, wxSizerFlags().CenterVertical());
    buttons->Add(download, wxSizerFlags().CenterVertical().Border(wxLEFT, 8));
    outer->Add(buttons, wxSizerFlags().Expand().Border(wxALL, 20));
    SetSizerAndFit(outer);
    SetEscapeId(wxID_CANCEL);
    SetAffirmativeId(wxID_OK);
    setDarkAppearance(this, dark);
    CentreOnParent();

    skip->Bind(wxEVT_BUTTON,
               [this, onSkip = std::move(onSkip)](wxCommandEvent &) {
                 if (onSkip)
                   onSkip();
                 Destroy();
               });
    later->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Destroy(); });
    download->Bind(wxEVT_BUTTON,
                   [this, url = fromUtf8(release.url)](wxCommandEvent &) {
                     wxLaunchDefaultBrowser(url);
                     Destroy();
                   });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) { Destroy(); });
    download->SetFocus();
  }

}  // namespace telnetica::app
