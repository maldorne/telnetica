#include "app/settings_window.hpp"

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

#include <wx/app.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/clipbrd.h>
#include <wx/dataview.h>
#include <wx/fontenum.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/preferences.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "app/agent_service.hpp"
#include "app/output_view.hpp"
#include "app/platform.hpp"
#include "app/text.hpp"
#include "app/theme.hpp"
#include "app/theme_editor.hpp"
#include "core/encoding/encoding.hpp"
#include "core/mcp/server.hpp"
#include "core/model/number_field.hpp"

namespace telnetica::app {

  namespace {

    // A short note under a control: smaller, in the secondary colour.
    wxStaticText *note(wxWindow *parent, const wxString &text) {
      auto *n = new wxStaticText(parent, wxID_ANY, text);
      n->SetForegroundColour(secondaryText());
      n->SetFont(n->GetFont().Smaller());
      return n;
    }

    // A page's controls, kept in step with changes made elsewhere.
    class Page : public wxPanel {
    public:
      Page(wxWindow *parent, config::SettingsStore &settings)
          : wxPanel(parent), settings_(settings) {
        error_ = new wxStaticText(this, wxID_ANY, tr("Could not save settings."));
        error_->Hide();
        token_ = settings_.subscribe([this](const config::Settings &s) { show(s); });
      }
      ~Page() override {
        settings_.unsubscribe(token_);
        for (const auto &field : numbers_)
          field->closed = true;
      }

    protected:
      virtual void show(const config::Settings &s) = 0;

      void change(const std::function<void(config::Settings &)> &f) {
        const bool saved = settings_.update(f);
        if (saved == !error_->IsShown())
          return;
        error_->Show(!saved);
        Layout();
        if (!saved)
          announce(this, error_->GetLabel());
      }

      // Where "Could not save settings." appears; it keeps its space while
      // hidden, so the page never has to grow.
      void addError(wxSizer *sizer, int border) {
        sizer->Add(error_, wxSizerFlags()
                               .ReserveSpaceEvenIfHidden()
                               .Border(wxLEFT | wxRIGHT | wxBOTTOM, border));
      }

      // A number field and what the user has typed in it.
      struct NumberField {
        wxSpinCtrl *spin = nullptr;
        wxWindow   *text = nullptr;  // where the keys go
        bool        edited   = false;  // typed, pasted, cut or undone, not yet applied
        bool        settling = false;  // we are putting a value there ourselves
        bool        closed   = false;  // the page is going away

        void set(int value) {
          settling = true;
          spin->SetValue(value);
          settling = false;
        }
      };

      // A number field: the arrows reach the store at once; a typed value
      // (also paste, cut and undo) reaches it on Enter or on leaving the
      // field, never one digit at a time.
      NumberField *numberField(wxSpinCtrl *spin, const wxString &label,
                               std::function<void(int)> apply) {
        // The handlers share the field, so it outlives the page while the
        // controls are torn down.
        auto  shared = std::make_shared<NumberField>();
        auto *field  = shared.get();
        numbers_.push_back(shared);
        field->spin = spin;
        field->text = spin;
        setAccessibleLabel(spin, label);
#ifndef wxHAS_NATIVE_SPINCTRL
        // The generic control (macOS) keeps the focus in a text field of its
        // own, which is what the screen reader names and what gets the keys.
        field->text = spin->GetText();
        setAccessibleLabel(field->text, label);
#endif
        field->text->Bind(wxEVT_TEXT, [field = shared](wxCommandEvent &e) {
          if (!field->settling)
            field->edited = true;
          e.Skip();
        });
        // Applies what is typed; something that is not a number goes back
        // to the value in use.
        auto commit = [field = shared, apply] {
          wxSpinCtrl *spin  = field->spin;
          const auto  value = parseClamped(spin->GetTextValue().utf8_string(),
                                           spin->GetMin(), spin->GetMax());
          const int   n     = value ? static_cast<int>(*value) : spin->GetValue();
          field->edited = false;
          field->set(n);
          if (value)
            apply(n);
        };
        field->text->Bind(wxEVT_TEXT_ENTER, [commit](wxCommandEvent &) { commit(); });
        field->text->Bind(wxEVT_KILL_FOCUS, [field = shared, commit](wxFocusEvent &e) {
          if (field->edited && !field->closed)
            commit();
          e.Skip();
        });
        spin->Bind(wxEVT_SPINCTRL, [field = shared, apply](wxSpinEvent &) {
          field->edited = false;
          apply(field->spin->GetValue());
        });
        return field;
      }

      // Puts a value in a number field unless the user is in the middle of
      // typing one there.
      static void showNumber(NumberField *field, int value) {
        if (field->edited && wxWindow::FindFocus() == field->text)
          return;
        field->set(value);
      }

      // A label and its control in a two-column grid, label right-aligned.
      static void row(wxFlexGridSizer *grid, wxWindow *label, wxWindow *control) {
        grid->Add(label, wxSizerFlags().CenterVertical().Right());
        grid->Add(control, wxSizerFlags().CenterVertical());
      }

      config::SettingsStore &settings_;

    private:
      wxStaticText                              *error_ = nullptr;
      int                                        token_ = 0;
      std::vector<std::shared_ptr<NumberField>> numbers_;
    };

    class GeneralPanel final : public Page {
    public:
      GeneralPanel(wxWindow *parent, config::SettingsStore &settings,
                   std::function<void()> showLogsFolder)
          : Page(parent, settings) {
        auto *languageLabel = new wxStaticText(this, wxID_ANY, tr("Language:"));
        language_ = new wxChoice(this, wxID_ANY);
        language_->Append(tr("System default"));
        language_->Append("English");                       // names in their own language
        language_->Append(wxString::FromUTF8("Español"));
        setAccessibleLabel(language_, tr("Language"));
        auto *restart = note(this, tr("Applies after restarting Telnetica"));

        auto *encodingLabel = new wxStaticText(this, wxID_ANY, tr("Default encoding:"));
        encoding_ = new wxChoice(this, wxID_ANY);
        for (const auto &info : encoding::encodings())
          encoding_->Append(fromUtf8(info.displayName));
        setAccessibleLabel(encoding_, tr("Default encoding"));

        auto *scrollbackLabel = new wxStaticText(this, wxID_ANY, tr("Scrollback:"));
        scrollback_ = new wxSpinCtrl(
            this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
            wxSP_ARROW_KEYS | wxTE_PROCESS_ENTER, static_cast<int>(config::kMinScrollback),
            static_cast<int>(config::kMaxScrollback),
            static_cast<int>(config::kDefaultScrollback));
        scrollback_->SetIncrement(1000);
        scrollbackField_ = numberField(scrollback_, tr("Scrollback lines"), [this](int n) {
          change([n](config::Settings &s) { s.scrollbackLines = static_cast<std::size_t>(n); });
        });
        auto *lines = new wxStaticText(this, wxID_ANY, tr("lines"));

        echo_ = new wxCheckBox(this, wxID_ANY, tr("Show sent commands in the output"));
        setAccessibleLabel(echo_, tr("Show sent commands in the output"));
        auto *nextConnection = note(this, tr("Applies to the next connection"));

        auto *loggingLabel = new wxStaticText(this, wxID_ANY, tr("Logging:"));
        log_ = new wxCheckBox(this, wxID_ANY, tr("Log every session"));
        setAccessibleLabel(log_, tr("Log every session"));
        auto *logsNote = note(this, tr("Plain text files in the logs folder"));
        auto *showFolder =
            new wxButton(this, wxID_ANY, tr("Show Folder"), wxDefaultPosition,
                         wxDefaultSize, wxBU_EXACTFIT);
        showFolder->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
        setAccessibleLabel(showFolder, tr("Show Logs Folder"));

        auto *updatesLabel = new wxStaticText(this, wxID_ANY, tr("Updates:"));
        updates_ =
            new wxCheckBox(this, wxID_ANY, tr("Check for updates at startup"));
        setAccessibleLabel(updates_, tr("Check for updates at startup"));
        auto *updatesNote = note(
            this, tr("Asks GitHub once a day whether a newer version is out"));

        auto *grid = new wxFlexGridSizer(2, wxSize(10, 10));
        row(grid, languageLabel, language_);
        grid->AddSpacer(0);
        grid->Add(restart);
        row(grid, encodingLabel, encoding_);
        auto *scroll = new wxBoxSizer(wxHORIZONTAL);
        scroll->Add(scrollback_, wxSizerFlags().CenterVertical());
        scroll->Add(lines, wxSizerFlags().CenterVertical().Border(wxLEFT, 6));
        grid->Add(scrollbackLabel, wxSizerFlags().CenterVertical().Right());
        grid->Add(scroll);
        grid->AddSpacer(0);
        grid->Add(echo_);
        grid->AddSpacer(0);
        grid->Add(nextConnection);
        row(grid, loggingLabel, log_);
        auto *logsNoteRow = new wxBoxSizer(wxHORIZONTAL);
        logsNoteRow->Add(logsNote, wxSizerFlags().CenterVertical());
        logsNoteRow->Add(showFolder,
                         wxSizerFlags().CenterVertical().Border(wxLEFT, 8));
        grid->AddSpacer(0);
        grid->Add(logsNoteRow);
        row(grid, updatesLabel, updates_);
        grid->AddSpacer(0);
        grid->Add(updatesNote);
        auto *outer = new wxBoxSizer(wxVERTICAL);
        outer->Add(grid, wxSizerFlags().Border(wxALL, 20));
        addError(outer, 20);
        SetSizerAndFit(outer);

        language_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
          const int i = language_->GetSelection();
          change([i](config::Settings &s) { s.language = i == 1 ? "en" : i == 2 ? "es" : ""; });
        });
        encoding_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
          const int i = encoding_->GetSelection();
          if (i == wxNOT_FOUND)
            return;
          const std::string id(encoding::encodings()[static_cast<std::size_t>(i)].id);
          change([&id](config::Settings &s) { s.defaultEncoding = id; });
        });
        echo_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
          const bool on = echo_->GetValue();
          change([on](config::Settings &s) { s.localEcho = on; });
        });
        log_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
          const bool on = log_->GetValue();
          change([on](config::Settings &s) { s.logSessions = on; });
        });
        updates_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
          const bool on = updates_->GetValue();
          change([on](config::Settings &s) { s.checkUpdates = on; });
        });
        showFolder->Bind(wxEVT_BUTTON,
                         [show = std::move(showLogsFolder)](wxCommandEvent &) {
                           if (show)
                             show();
                         });
        show(settings_.get());
      }

    private:
      void show(const config::Settings &s) override {
        language_->SetSelection(s.language == "en" ? 1 : s.language == "es" ? 2 : 0);
        const auto  all  = encoding::encodings();
        const auto *info = encoding::findEncoding(s.defaultEncoding);
        encoding_->SetSelection(info ? static_cast<int>(info - all.data()) : 0);
        showNumber(scrollbackField_, static_cast<int>(s.scrollbackLines));
        echo_->SetValue(s.localEcho);
        log_->SetValue(s.logSessions);
        updates_->SetValue(s.checkUpdates);
      }

      wxChoice   *language_;
      wxChoice   *encoding_;
      wxSpinCtrl  *scrollback_;
      NumberField *scrollbackField_ = nullptr;
      wxCheckBox  *echo_;
      wxCheckBox  *log_;
      wxCheckBox  *updates_;
    };

    class AppearancePanel final : public Page {
    public:
      AppearancePanel(wxWindow *parent, config::SettingsStore &settings,
                      config::ThemeLibrary &themes)
          : Page(parent, settings), themes_(themes) {
        auto *presetLabel = new wxStaticText(this, wxID_ANY, tr("Theme:"));
        preset_ = new wxChoice(this, wxID_ANY);
        setAccessibleLabel(preset_, tr("Theme"));
        fillPresets();
        // Built-ins are duplicated, never edited: Edit and Delete are for
        // the user's own themes.
        const auto smallButton = [this](const wxString &label,
                                        const wxString &spoken) {
          auto *b = new wxButton(this, wxID_ANY, label, wxDefaultPosition,
                                 wxDefaultSize, wxBU_EXACTFIT);
          b->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
          setAccessibleLabel(b, spoken);
          return b;
        };
        duplicate_ = smallButton(tr("Duplicate…"), tr("Duplicate Theme…"));
        edit_      = smallButton(tr("Edit…"), tr("Edit Theme…"));
        delete_    = smallButton(tr("Delete"), tr("Delete Theme"));

        auto *fontLabel = new wxStaticText(this, wxID_ANY, tr("Font:"));
        font_ = new wxChoice(this, wxID_ANY);
        font_->Append(wxString::Format(tr("Default (%s)"), defaultGameFontFamily()));
        wxArrayString faces = wxFontEnumerator::GetFacenames(wxFONTENCODING_SYSTEM, true);
        faces.Sort();
        for (const auto &face : faces)
          if (!face.StartsWith(".") && (faces_.empty() || faces_.back() != face)) {
            faces_.push_back(face);
            font_->Append(face);
          }
        setAccessibleLabel(font_, tr("Font"));

        auto *sizeLabel = new wxStaticText(this, wxID_ANY, tr("Size:"));
        size_ = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                               wxDefaultSize, wxSP_ARROW_KEYS | wxTE_PROCESS_ENTER,
                               config::kMinFontSize,
                               config::kMaxFontSize, config::kDefaultFontSize);
        sizeField_ = numberField(size_, tr("Font size"), [this](int points) {
          change([points](config::Settings &s) { s.fontSize = points; });
        });
        auto *points = new wxStaticText(this, wxID_ANY, tr("points"));

        // Checked as the system has it until changed here; then Telnetica
        // keeps its own choice, and the button goes back to the system's.
        auto *contrastLabel = new wxStaticText(this, wxID_ANY, tr("Contrast:"));
        contrast_ = new wxCheckBox(this, wxID_ANY, tr("Increase contrast"));
        setAccessibleLabel(contrast_, tr("Increase contrast"));
        contrastNote_ = note(this, wxString());
        followSystem_ = new wxButton(this, wxID_ANY, tr("Use System Setting"),
                                     wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        followSystem_->SetWindowVariant(wxWINDOW_VARIANT_SMALL);

        const auto &s = settings_.get();
        preview_      = new OutputView(this, themeFor(s, themes_, true),
                                       makeGameFont(s.fontFamily, s.fontSize),
                                       tr("Preview"));
        preview_->SetMinSize(FromDIP(wxSize(460, 170)));
        preview_->setAnnounce(false);  // sample text, never read aloud as news
        preview_->appendLines(themeSampleLines());
        preview_->appendSystem(tr("Connected."));

        auto *grid = new wxFlexGridSizer(2, wxSize(10, 10));
        row(grid, presetLabel, preset_);
        auto *themeButtons = new wxBoxSizer(wxHORIZONTAL);
        themeButtons->Add(duplicate_, wxSizerFlags().CenterVertical());
        themeButtons->Add(edit_,
                          wxSizerFlags().CenterVertical().Border(wxLEFT, 6));
        themeButtons->Add(delete_,
                          wxSizerFlags().CenterVertical().Border(wxLEFT, 6));
        grid->AddSpacer(0);
        grid->Add(themeButtons);
        row(grid, fontLabel, font_);
        auto *sizeRow = new wxBoxSizer(wxHORIZONTAL);
        sizeRow->Add(size_, wxSizerFlags().CenterVertical());
        sizeRow->Add(points, wxSizerFlags().CenterVertical().Border(wxLEFT, 6));
        grid->Add(sizeLabel, wxSizerFlags().CenterVertical().Right());
        grid->Add(sizeRow);
        row(grid, contrastLabel, contrast_);
        auto *contrastNoteRow = new wxBoxSizer(wxHORIZONTAL);
        contrastNoteRow->Add(contrastNote_, wxSizerFlags().CenterVertical());
        contrastNoteRow->Add(followSystem_, wxSizerFlags().CenterVertical().Border(wxLEFT, 8));
        grid->AddSpacer(0);
        grid->Add(contrastNoteRow);
        auto *outer = new wxBoxSizer(wxVERTICAL);
        outer->Add(grid, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
        outer->Add(preview_, wxSizerFlags(1).Expand().Border(wxALL, 20));
        addError(outer, 20);
        SetSizerAndFit(outer);

        preset_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
          const int i = preset_->GetSelection();
          if (i == wxNOT_FOUND)
            return;
          const std::string id = entries_[static_cast<std::size_t>(i)].id;
          change([&id](config::Settings &s) { s.preset = id; });
        });
        duplicate_->Bind(wxEVT_BUTTON,
                         [this](wxCommandEvent &) { duplicateTheme(); });
        edit_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { editSelected(); });
        delete_->Bind(wxEVT_BUTTON,
                      [this](wxCommandEvent &) { deleteSelected(); });
        // A theme saved, added or deleted: the list and preview follow.
        themesToken_ = themes_.subscribe([this] {
          fillPresets();
          show(settings_.get());
        });
        font_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
          const int         i      = font_->GetSelection();
          const std::string family = i <= 0 ? std::string()
                                            : faces_[static_cast<std::size_t>(i - 1)].utf8_string();
          change([&family](config::Settings &s) { s.fontFamily = family; });
        });
        contrast_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
          const bool on = contrast_->GetValue();
          change([on](config::Settings &s) {
            s.contrast = on ? config::Contrast::On : config::Contrast::Off;
          });
        });
        followSystem_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
          change([](config::Settings &s) { s.contrast = config::Contrast::System; });
          contrast_->SetFocus();  // the button is about to hide
        });
        // The checkbox and preview follow the system's contrast while the
        // setting does.
        displayToken_ = watchDisplayOptions([this] { show(settings_.get()); });
        show(settings_.get());
      }
      ~AppearancePanel() override {
        unwatchDisplayOptions(displayToken_);
        themes_.unsubscribe(themesToken_);
      }

    private:
      void fillPresets() {
        entries_ = presetEntries(themes_);
        preset_->Clear();
        for (const auto &e : entries_)
          preset_->Append(e.label);
      }

      // The entry of the theme chosen in Settings, or null.
      const PresetEntry *chosen() const {
        const int i = preset_->GetSelection();
        return i >= 0 && i < static_cast<int>(entries_.size())
                   ? &entries_[static_cast<std::size_t>(i)]
                   : nullptr;
      }

      wxFont gameFont() const {
        const auto &s = settings_.get();
        return makeGameFont(s.fontFamily, s.fontSize);
      }

      // A new user theme from the chosen one, opened in the editor; it
      // becomes the theme once saved.
      void duplicateTheme() {
        const PresetEntry *from = chosen();
        if (!from)
          return;
        const auto preset = themes_.preset(from->id);
        if (!preset)
          return;
        // TRANSLATORS: the name proposed for a copy of a theme, e.g. "Night
        // copy".
        const wxString base = wxString::Format(tr("%s copy"), from->label);
        wxString       name = base;
        for (int n = 2; themes_.nameTaken(name.utf8_string()); ++n)
          name = wxString::Format("%s %d", base, n);
        editTheme(this, themes_,
                  config::userThemeFrom(*preset, name.utf8_string()),
                  gameFont(), increasedContrastNow(settings_.get()),
                  [this](const std::string &id) {
                    change([&id](config::Settings &s) { s.preset = id; });
                  });
      }

      void editSelected() {
        const PresetEntry *entry = chosen();
        const auto        *theme =
            entry && entry->user ? themes_.find(entry->id) : nullptr;
        if (!theme)
          return;
        editTheme(this, themes_, *theme, gameFont(),
                  increasedContrastNow(settings_.get()), nullptr);
      }

      // Asks first; the theme in use falls back to the system's default.
      void deleteSelected() {
        const PresetEntry *entry = chosen();
        if (!entry || !entry->user)
          return;
        const std::string id    = entry->id;
        const wxString    label = entry->label;
        wxMessageDialog   ask(
            this, wxString::Format(tr("Delete the theme %s?"), label),
            tr("Delete Theme"), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
        ask.SetExtendedMessage(
            tr("MUDs that use it go back to the theme chosen here."));
        ask.SetYesNoLabels(tr("Delete"), tr("Cancel"));
        if (ask.ShowModal() != wxID_YES)
          return;
        const bool inUse = settings_.get().preset == id;
        if (!themes_.remove(id)) {
          announce(this, wxString::Format(tr("Could not delete %s."), label));
          return;
        }
        if (inUse) {
          const bool dark = wxSystemSettings::GetAppearance().IsDark();
          change([dark](config::Settings &s) {
            s.preset = std::string(config::defaultPreset(dark).id);
          });
        }
        announce(this, wxString::Format(tr("Deleted %s"), label));
        preset_->SetFocus();
      }

      void show(const config::Settings &s) override {
        const auto at = std::ranges::find(entries_, s.preset, &PresetEntry::id);
        preset_->SetSelection(
            at == entries_.end() ? 0 : static_cast<int>(at - entries_.begin()));
        const PresetEntry *entry = chosen();
        edit_->Enable(entry && entry->user);
        delete_->Enable(entry && entry->user);
        const auto it = std::ranges::find(faces_, fromUtf8(s.fontFamily));
        font_->SetSelection(s.fontFamily.empty() || it == faces_.end()
                                ? 0
                                : static_cast<int>(it - faces_.begin()) + 1);
        showNumber(sizeField_, s.fontSize);
        contrast_->SetValue(increasedContrastNow(s));
        const bool following = s.contrast == config::Contrast::System;
#ifdef __WXOSX__
        contrastNote_->SetLabel(following ? tr("Follows the macOS setting")
                                          : tr("Set for Telnetica"));
#else
        contrastNote_->SetLabel(following ? tr("Follows the system setting")
                                          : tr("Set for Telnetica"));
#endif
        followSystem_->Show(!following);
        Layout();
        preview_->setAppearance(themeFor(s, themes_, true),
                                makeGameFont(s.fontFamily, s.fontSize));
      }

      config::ThemeLibrary    &themes_;
      std::vector<PresetEntry> entries_;
      int                      themesToken_ = 0;
      wxButton                *duplicate_;
      wxButton                *edit_;
      wxButton                *delete_;
      wxChoice             *preset_;
      wxChoice             *font_;
      std::vector<wxString> faces_;
      wxSpinCtrl           *size_;
      NumberField          *sizeField_ = nullptr;
      wxCheckBox           *contrast_;
      wxStaticText         *contrastNote_;
      wxButton             *followSystem_;
      OutputView           *preview_;
      int                   displayToken_ = 0;
    };

    class AccessibilityPanel final : public Page {
    public:
      AccessibilityPanel(wxWindow *parent, config::SettingsStore &settings)
          : Page(parent, settings) {
#ifdef __WXOSX__
        auto *readerLabel = new wxStaticText(this, wxID_ANY, tr("VoiceOver:"));
        announce_ = new wxCheckBox(this, wxID_ANY, tr("Announce new lines with VoiceOver"));
        setAccessibleLabel(announce_, tr("Announce new lines with VoiceOver"));
#else
        auto *readerLabel = new wxStaticText(this, wxID_ANY, tr("Screen reader:"));
        announce_ = new wxCheckBox(this, wxID_ANY, tr("Announce new lines with the screen reader"));
        setAccessibleLabel(announce_, tr("Announce new lines with the screen reader"));
#endif
        auto *hint = note(this, tr("New game text is read aloud as it arrives"));


        // The General page's layout: labels right-aligned in the first
        // column, each note under its control, one 20 px margin around.
        auto *grid = new wxFlexGridSizer(2, wxSize(10, 10));
        row(grid, readerLabel, announce_);
        grid->AddSpacer(0);
        grid->Add(hint);
        auto *outer = new wxBoxSizer(wxVERTICAL);
        outer->Add(grid, wxSizerFlags().Border(wxALL, 20));
        addError(outer, 20);
        SetSizerAndFit(outer);
        announce_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
          const bool on = announce_->GetValue();
          change([on](config::Settings &s) { s.announceLines = on; });
        });
        show(settings_.get());
      }

    private:
      void show(const config::Settings &s) override {
        announce_->SetValue(s.announceLines);
      }

      wxCheckBox *announce_;
    };

    // AI agents (MCP): off by default. Turning it on the first time warns
    // that many MUDs forbid automated play. The token and what a client
    // needs to connect are shown to copy.
    class AgentsPanel final : public Page {
    public:
      AgentsPanel(wxWindow *parent, config::SettingsStore &settings,
                  AgentService &agents)
          : Page(parent, settings), agents_(agents) {
        auto *enableLabel = new wxStaticText(this, wxID_ANY, tr("AI agents:"));
        enable_ =
            new wxCheckBox(this, wxID_ANY, tr("Let AI agents use Telnetica"));
        setAccessibleLabel(enable_, tr("Let AI agents use Telnetica"));
        auto *what = note(this, tr("Agents on this computer that have the "
                                   "token can connect, send commands and "
                                   "read the output, in this window. They "
                                   "never see passwords"));
        what->Wrap(FromDIP(490));

        auto *portLabel = new wxStaticText(this, wxID_ANY, tr("Port:"));
        port_           = new wxSpinCtrl(
            this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
            wxSP_ARROW_KEYS | wxTE_PROCESS_ENTER, config::kMinAgentPort,
            config::kMaxAgentPort, config::kDefaultAgentPort);
        portField_ = numberField(port_, tr("Port"), [this](int n) {
          change([n](config::Settings &s) { s.agentPort = n; });
        });
        state_     = note(this, wxString());

        auto *addressLabel = new wxStaticText(this, wxID_ANY, tr("Address:"));
        address_           = readOnly(FromDIP(wxSize(490, -1)));
        setAccessibleLabel(address_, tr("Address"));

        auto *tokenLabel = new wxStaticText(this, wxID_ANY, tr("Token:"));
        token_           = readOnly(FromDIP(wxSize(490, -1)));
        setAccessibleLabel(token_, tr("Token"));
        auto *copyToken = smallButton(tr("Copy"), tr("Copy Token"));
        auto *regenerate =
            smallButton(tr("Regenerate…"), tr("Regenerate Token…"));

        // TRANSLATORS: the label of a command to copy into Claude Code, a
        // product name.
        auto *claudeLabel =
            new wxStaticText(this, wxID_ANY, tr("Claude Code:"));
        claude_ =
            new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                           FromDIP(wxSize(490, 64)),
                           wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
        setAccessibleLabel(claude_, tr("Command for Claude Code"));
        auto *copyClaude = smallButton(tr("Copy"), tr("Copy Command"));
        auto *others     = note(this, tr("Other clients: the address, with the "
                                         "header Authorization: Bearer and the "
                                         "token"));
        others->Wrap(FromDIP(490));

        auto *grid = new wxFlexGridSizer(2, wxSize(10, 10));
        row(grid, enableLabel, enable_);
        grid->AddSpacer(0);
        grid->Add(what);
        auto *portRow = new wxBoxSizer(wxHORIZONTAL);
        portRow->Add(port_, wxSizerFlags().CenterVertical());
        portRow->Add(state_, wxSizerFlags().CenterVertical().Border(wxLEFT, 8));
        grid->Add(portLabel, wxSizerFlags().CenterVertical().Right());
        grid->Add(portRow);
        row(grid, addressLabel, address_);
        // The buttons under the field, as under the command: the whole
        // token shows.
        auto *tokenButtons = new wxBoxSizer(wxHORIZONTAL);
        tokenButtons->Add(copyToken, wxSizerFlags().CenterVertical());
        tokenButtons->Add(regenerate,
                          wxSizerFlags().CenterVertical().Border(wxLEFT, 6));
        auto *tokenRow = new wxBoxSizer(wxVERTICAL);
        tokenRow->Add(token_);
        tokenRow->Add(tokenButtons, wxSizerFlags().Border(wxTOP, 6));
        grid->Add(tokenLabel, wxSizerFlags().Top().Right().Border(wxTOP, 3));
        grid->Add(tokenRow);
        grid->Add(claudeLabel, wxSizerFlags().Top().Right().Border(wxTOP, 3));
        auto *claudeRow = new wxBoxSizer(wxVERTICAL);
        claudeRow->Add(claude_);
        claudeRow->Add(copyClaude, wxSizerFlags().Border(wxTOP, 6));
        grid->Add(claudeRow);
        grid->AddSpacer(0);
        grid->Add(others);
        auto *outer = new wxBoxSizer(wxVERTICAL);
        outer->Add(grid, wxSizerFlags().Border(wxALL, 20));
        addError(outer, 20);
        SetSizerAndFit(outer);

        enable_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) { toggle(); });
        copyToken->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
          copy(token_->GetValue(), tr("Copied the token"));
        });
        copyClaude->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
          copy(claude_->GetValue(), tr("Copied the command"));
        });
        regenerate->Bind(wxEVT_BUTTON,
                         [this](wxCommandEvent &) { regenerateToken(); });
        agentsToken_ = agents_.subscribe([this] { show(settings_.get()); });
        show(settings_.get());
      }
      ~AgentsPanel() override {
        if (!agentsAlive_.expired())
          agents_.unsubscribe(agentsToken_);
      }

    private:
      wxTextCtrl *readOnly(wxSize size) {
        auto *text = new wxTextCtrl(this, wxID_ANY, wxEmptyString,
                                    wxDefaultPosition, size, wxTE_READONLY);
        return text;
      }

      wxButton *smallButton(const wxString &label, const wxString &spoken) {
        auto *b = new wxButton(this, wxID_ANY, label, wxDefaultPosition,
                               wxDefaultSize, wxBU_EXACTFIT);
        b->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
        setAccessibleLabel(b, spoken);
        return b;
      }

      void copy(const wxString &text, const wxString &done) {
        if (text.empty() || !wxTheClipboard->Open())
          return;
        wxTheClipboard->SetData(new wxTextDataObject(text));
        wxTheClipboard->Close();
        announce(this, done);
      }

      // The first time, a warning to accept before agents are let in.
      void toggle() {
        const bool on = enable_->GetValue();
        if (on && !settings_.get().agentsNoticeShown) {
          wxMessageDialog ask(this, tr("Let AI agents use Telnetica?"),
                              tr("AI Agents"),
                              wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
          ask.SetExtendedMessage(
              tr("Many MUDs forbid automated play: bots, scripts or programs "
                 "that play for you. Read the rules of each MUD before you "
                 "let an agent play there; breaking them can get your "
                 "characters banned.\n\nEverything an agent does shows in "
                 "the window, and agents never see passwords."));
          ask.SetYesNoLabels(tr("Turn On"), tr("Cancel"));
          if (ask.ShowModal() != wxID_YES) {
            enable_->SetValue(false);
            return;
          }
        }
        change([on](config::Settings &s) {
          s.agentsEnabled = on;
          if (on)
            s.agentsNoticeShown = true;
        });
      }

      void regenerateToken() {
        wxMessageDialog ask(this, tr("Make a new token?"), tr("AI Agents"),
                            wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
        ask.SetExtendedMessage(tr("Agents set up with the current token will "
                                  "be refused until they are given the new "
                                  "one."));
        ask.SetYesNoLabels(tr("Make New Token"), tr("Cancel"));
        if (ask.ShowModal() != wxID_YES)
          return;
        if (agents_.regenerateToken())
          announce(this, tr("Made a new token"));
        else
          announce(this, tr("Could not save a new token."));
        show(settings_.get());
      }

      void show(const config::Settings &s) override {
        enable_->SetValue(s.agentsEnabled);
        showNumber(portField_, s.agentPort);
        const wxString url = wxString::Format(
            "http://127.0.0.1:%d%s", s.agentPort, fromUtf8(mcp::kEndpoint));
        address_->ChangeValue(url);
        const wxString token = fromUtf8(agents_.token());
        token_->ChangeValue(token);
        claude_->ChangeValue("claude mcp add --transport http telnetica " +
                             url + " --header \"Authorization: Bearer " +
                             token + "\"");
        wxString state;
        if (token.empty())
          state = tr("Could not read or save the token, so agents cannot "
                     "connect.");
        else if (!s.agentsEnabled)
          state = tr("Off");
        else
          switch (agents_.problem()) {
          case AgentService::Problem::None:
            state = agents_.running() ? tr("Listening on this computer only")
                                      : wxString();
            break;
          case AgentService::Problem::PortInUse:
            state = wxString::Format(tr("Port %d is in use by another "
                                        "program. Choose another one."),
                                     agents_.port());
            break;
          case AgentService::Problem::Network:
            state = wxString::Format(tr("Could not listen on port %d: "
                                        "network error %d."),
                                     agents_.port(), agents_.networkError());
            break;
          case AgentService::Problem::Token:
            state = tr("Could not read or save the token, so agents cannot "
                       "connect.");
            break;
          }
        if (state != state_->GetLabel()) {
          state_->SetLabel(state);
          Layout();
          if (agents_.problem() != AgentService::Problem::None)
            announce(this, state);
        }
      }

      AgentService            &agents_;
      std::weak_ptr<const int> agentsAlive_ = agents_.lifetime();
      int                      agentsToken_ = 0;
      wxCheckBox   *enable_;
      wxSpinCtrl   *port_;
      NumberField  *portField_ = nullptr;
      wxStaticText *state_;
      wxTextCtrl   *address_;
      wxTextCtrl   *token_;
      wxTextCtrl   *claude_;
    };

    // The servers whose certificate was trusted on first use, with Remove:
    // the way to accept a server's new key.
    class ConnectionsPanel final : public wxPanel {
    public:
      ConnectionsPanel(wxWindow                           *parent,
                       std::shared_ptr<config::KnownHosts> hosts)
          : wxPanel(parent), hosts_(std::move(hosts)) {
        auto *heading =
            new wxStaticText(this, wxID_ANY, tr("Trusted certificates"));
        list_ = new wxDataViewListCtrl(this, wxID_ANY, wxDefaultPosition,
                                       FromDIP(wxSize(460, 160)),
                                       wxDV_SINGLE | wxDV_ROW_LINES);
        list_->AppendTextColumn(tr("Server"), wxDATAVIEW_CELL_INERT,
                                FromDIP(190));
        list_->AppendTextColumn(tr("Trusted on"), wxDATAVIEW_CELL_INERT,
                                FromDIP(90));
        list_->AppendTextColumn(tr("Fingerprint"), wxDATAVIEW_CELL_INERT,
                                FromDIP(160));
        setAccessibleLabel(list_, tr("Trusted certificates"));
        empty_  = note(this, tr("None yet"));
        remove_ = new wxButton(this, wxID_ANY, tr("Remove"));
        setAccessibleLabel(remove_, tr("Remove the selected certificate"));
        auto *hint = note(
            this, tr("Certificates you trusted the first time you connected. "
                     "Remove one to be asked again"));
        hint->Wrap(FromDIP(460));
        auto *buttons = new wxBoxSizer(wxHORIZONTAL);
        buttons->Add(empty_, wxSizerFlags().CenterVertical());
        buttons->AddStretchSpacer();
        buttons->Add(remove_);
        auto *outer = new wxBoxSizer(wxVERTICAL);
        outer->Add(heading,
                   wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
        outer->Add(list_, wxSizerFlags(1)
                              .Expand()
                              .Border(wxLEFT | wxRIGHT | wxTOP, 20)
                              .Border(wxTOP, 8));
        outer->Add(buttons, wxSizerFlags()
                                .Expand()
                                .Border(wxLEFT | wxRIGHT | wxTOP, 20)
                                .Border(wxTOP, 8));
        outer->Add(hint, wxSizerFlags().Border(wxALL, 20));
        SetSizerAndFit(outer);

        list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,
                    [this](wxDataViewEvent &) {
                      remove_->Enable(list_->GetSelectedRow() != wxNOT_FOUND);
                    });
        remove_->Bind(wxEVT_BUTTON,
                      [this](wxCommandEvent &) { removeSelected(); });
        list_->Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent &e) {
          if (e.GetModifiers() == wxMOD_NONE &&
              (e.GetKeyCode() == WXK_DELETE || e.GetKeyCode() == WXK_BACK)) {
            removeSelected();
            return;
          }
          e.Skip();
        });
        // Pins are added on the engine thread; the list follows on this one.
        if (hosts_)
          token_ =
              hosts_->subscribe([this, alive = std::weak_ptr<int>(alive_)] {
                wxTheApp->CallAfter([this, alive] {
                  if (!alive.expired())
                    refresh();
                });
              });
        refresh();
      }
      ~ConnectionsPanel() override {
        if (hosts_)
          hosts_->unsubscribe(token_);
      }

    private:
      void refresh() {
        const int keep = list_->GetSelectedRow();
        list_->DeleteAllItems();
        shown_ = hosts_ ? hosts_->all() : std::vector<config::KnownHost>{};
        for (const auto &h : shown_) {
          wxVector<wxVariant> row;
          const wxString      host = h.host.find(':') != std::string::npos
                                         ? "[" + fromUtf8(h.host) + "]"  // IPv6
                                         : fromUtf8(h.host);
          row.push_back(wxVariant(
              wxString::Format("%s:%u", host, static_cast<unsigned>(h.port))));
          row.push_back(wxVariant(fromUtf8(h.firstSeen)));
          // The start is enough to tell keys apart at a glance.
          row.push_back(wxVariant(fromUtf8(h.fingerprint.substr(0, 23)) +
                                  wxString::FromUTF8("…")));
          list_->AppendItem(row);
        }
        empty_->Show(shown_.empty());
        if (keep != wxNOT_FOUND && !shown_.empty())
          list_->SelectRow(static_cast<unsigned>(
              std::min<int>(keep, static_cast<int>(shown_.size()) - 1)));
        remove_->Enable(list_->GetSelectedRow() != wxNOT_FOUND);
        Layout();
      }

      void removeSelected() {
        const int row = list_->GetSelectedRow();
        if (!hosts_ || row == wxNOT_FOUND ||
            row >= static_cast<int>(shown_.size()))
          return;
        const auto &h    = shown_[static_cast<std::size_t>(row)];
        const auto  host = h.host;
        const auto  port = h.port;
        if (!hosts_->remove(host, port) && hosts_->find(host, port))
          announce(this, tr("Could not save settings."));
        else
          announce(this, wxString::Format(tr("Removed %s:%u"), fromUtf8(host),
                                          static_cast<unsigned>(port)));
        refresh();
      }

      std::shared_ptr<config::KnownHosts> hosts_;
      std::shared_ptr<int>                alive_ = std::make_shared<int>(0);
      int                                 token_ = 0;
      std::vector<config::KnownHost>      shown_;
      wxDataViewListCtrl                 *list_;
      wxStaticText                       *empty_;
      wxButton                           *remove_;
    };

    class ConnectionsPage final : public wxPreferencesPage {
    public:
      explicit ConnectionsPage(std::shared_ptr<config::KnownHosts> hosts)
          : hosts_(std::move(hosts)) {}
      wxString GetName() const override {
        return tr("Connections");
      }
      wxBitmapBundle GetIcon() const override {
        return systemSymbol("lock");
      }
      wxWindow *CreateWindow(wxWindow *parent) override {
        return new ConnectionsPanel(parent, hosts_);
      }

    private:
      std::shared_ptr<config::KnownHosts> hosts_;
    };

    class GeneralPage final : public wxStockPreferencesPage {
    public:
      GeneralPage(config::SettingsStore &s,
                  std::function<void()>  showLogsFolder)
          : wxStockPreferencesPage(Kind_General), settings_(s),
            showLogsFolder_(std::move(showLogsFolder)) {}
      wxWindow *CreateWindow(wxWindow *parent) override {
        return new GeneralPanel(parent, settings_, showLogsFolder_);
      }

    private:
      config::SettingsStore &settings_;
      std::function<void()>  showLogsFolder_;
    };

    class AppearancePage final : public wxPreferencesPage {
    public:
      AppearancePage(config::SettingsStore &s, config::ThemeLibrary &themes)
          : settings_(s), themes_(themes) {}
      wxString GetName() const override {
        return tr("Appearance");
      }
      wxBitmapBundle GetIcon() const override {
        return systemSymbol("paintpalette");
      }
      wxWindow *CreateWindow(wxWindow *parent) override {
        return new AppearancePanel(parent, settings_, themes_);
      }

    private:
      config::SettingsStore &settings_;
      config::ThemeLibrary  &themes_;
    };

    class AgentsPage final : public wxPreferencesPage {
    public:
      AgentsPage(config::SettingsStore &s, AgentService &agents)
          : settings_(s), agents_(agents) {}
      wxString GetName() const override {
        return tr("Agents");
      }
      wxBitmapBundle GetIcon() const override {
        return systemSymbol("sparkles");
      }
      wxWindow *CreateWindow(wxWindow *parent) override {
        return new AgentsPanel(parent, settings_, agents_);
      }

    private:
      config::SettingsStore &settings_;
      AgentService          &agents_;
    };

    class AccessibilityPage final : public wxPreferencesPage {
    public:
      explicit AccessibilityPage(config::SettingsStore &s) : settings_(s) {}
      wxString GetName() const override {
        return tr("Accessibility");
      }
      wxBitmapBundle GetIcon() const override {
        return systemSymbol("accessibility");
      }
      wxWindow *CreateWindow(wxWindow *parent) override {
        return new AccessibilityPanel(parent, settings_);
      }

    private:
      config::SettingsStore &settings_;
    };

  }  // namespace

  SettingsWindow::SettingsWindow(config::SettingsStore              &settings,
                                 config::ThemeLibrary               &themes,
                                 std::shared_ptr<config::KnownHosts> knownHosts,
                                 AgentService                       &agents,
                                 std::function<void()> showLogsFolder)
      : editor_(std::make_unique<wxPreferencesEditor>(tr("Settings"))) {
    // The editor owns its pages.
    editor_->AddPage(new GeneralPage(settings, std::move(showLogsFolder)));
    editor_->AddPage(new AppearancePage(settings, themes));
    editor_->AddPage(new ConnectionsPage(std::move(knownHosts)));
    editor_->AddPage(new AgentsPage(settings, agents));
    editor_->AddPage(new AccessibilityPage(settings));
  }

  SettingsWindow::~SettingsWindow() = default;

  void SettingsWindow::show(wxWindow *parent) {
    editor_->Show(parent);
  }

  void SettingsWindow::dismiss() {
    editor_->Dismiss();
  }

}  // namespace telnetica::app
