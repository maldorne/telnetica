#include "app/settings_window.hpp"

#include <algorithm>
#include <functional>
#include <vector>

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/fontenum.h>
#include <wx/panel.h>
#include <wx/preferences.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include "app/output_view.hpp"
#include "app/platform.hpp"
#include "app/text.hpp"
#include "app/theme.hpp"
#include "core/encoding/encoding.hpp"
#include "core/text/ansi.hpp"
#include "core/text/line_builder.hpp"

namespace telnetica::app {

  namespace {

    // A page's controls, kept in step with changes made elsewhere.
    class Page : public wxPanel {
    public:
      Page(wxWindow *parent, config::SettingsStore &settings)
          : wxPanel(parent), settings_(settings) {
        token_ = settings_.subscribe([this](const config::Settings &s) { show(s); });
      }
      ~Page() override {
        settings_.unsubscribe(token_);
      }

    protected:
      virtual void show(const config::Settings &s) = 0;

      void change(const std::function<void(config::Settings &)> &f) {
        settings_.update(f);
      }

      // A label and its control in a two-column grid, label right-aligned.
      static void row(wxFlexGridSizer *grid, wxWindow *label, wxWindow *control) {
        grid->Add(label, wxSizerFlags().CenterVertical().Right());
        grid->Add(control, wxSizerFlags().CenterVertical());
      }

      static wxStaticText *note(wxWindow *parent, const wxString &text) {
        auto *n = new wxStaticText(parent, wxID_ANY, text);
        n->SetForegroundColour(secondaryText());
        n->SetFont(n->GetFont().Smaller());
        return n;
      }

      config::SettingsStore &settings_;

    private:
      int token_ = 0;
    };

    class GeneralPanel final : public Page {
    public:
      GeneralPanel(wxWindow *parent, config::SettingsStore &settings)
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
            wxSP_ARROW_KEYS, static_cast<int>(config::kMinScrollback),
            static_cast<int>(config::kMaxScrollback),
            static_cast<int>(config::kDefaultScrollback));
        scrollback_->SetIncrement(1000);
        setAccessibleLabel(scrollback_, tr("Scrollback lines"));
        auto *lines = new wxStaticText(this, wxID_ANY, tr("lines"));

        echo_ = new wxCheckBox(this, wxID_ANY, tr("Show sent commands in the output"));
        setAccessibleLabel(echo_, tr("Show sent commands in the output"));
        auto *nextConnection = note(this, tr("Applies to the next connection."));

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
        auto *outer = new wxBoxSizer(wxVERTICAL);
        outer->Add(grid, wxSizerFlags().Border(wxALL, 20));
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
        scrollback_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent &) {
          const auto n = static_cast<std::size_t>(scrollback_->GetValue());
          change([n](config::Settings &s) { s.scrollbackLines = n; });
        });
        echo_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
          const bool on = echo_->GetValue();
          change([on](config::Settings &s) { s.localEcho = on; });
        });
        show(settings_.get());
      }

    private:
      void show(const config::Settings &s) override {
        language_->SetSelection(s.language == "en" ? 1 : s.language == "es" ? 2 : 0);
        const auto  all  = encoding::encodings();
        const auto *info = encoding::findEncoding(s.defaultEncoding);
        encoding_->SetSelection(info ? static_cast<int>(info - all.data()) : 0);
        scrollback_->SetValue(static_cast<int>(s.scrollbackLines));
        echo_->SetValue(s.localEcho);
      }

      wxChoice   *language_;
      wxChoice   *encoding_;
      wxSpinCtrl *scrollback_;
      wxCheckBox *echo_;
    };

    // A few lines that show every role a preset colours.
    std::vector<StyledLine> sampleLines() {
      LineBuilder lines;
      AnsiParser  ansi;
      ansi.feed("\x1b[1;37mThe Old Lighthouse\x1b[0m\r\n"
                "Waves break on the \x1b[36mrocks\x1b[0m below. A \x1b[33mbrass lamp\x1b[0m"
                " hangs from a hook.\r\n"
                "\x1b[31mA gull\x1b[0m screeches. \x1b[35mMagic\x1b[0m hums in the"
                " \x1b[34mwater\x1b[0m. Exits: \x1b[32mnorth\x1b[0m, \x1b[32mdown\x1b[0m.\r\n"
                "\x1b[90mgrey \x1b[91mred \x1b[92mgreen \x1b[93myellow \x1b[94mblue"
                " \x1b[95mmagenta \x1b[96mcyan \x1b[97mwhite\x1b[0m\r\n"
                "HP 100/100 > ",
                lines);
      lines.endPrompt();
      lines.echo("look");
      return lines.takeLines();
    }

    class AppearancePanel final : public Page {
    public:
      AppearancePanel(wxWindow *parent, config::SettingsStore &settings)
          : Page(parent, settings) {
        auto *presetLabel = new wxStaticText(this, wxID_ANY, tr("Theme:"));
        preset_ = new wxChoice(this, wxID_ANY);
        for (const auto &p : config::themePresets())
          preset_->Append(presetDisplayName(p.id));
        setAccessibleLabel(preset_, tr("Theme"));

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
                               wxDefaultSize, wxSP_ARROW_KEYS, config::kMinFontSize,
                               config::kMaxFontSize, config::kDefaultFontSize);
        setAccessibleLabel(size_, tr("Font size"));
        auto *points = new wxStaticText(this, wxID_ANY, tr("points"));

        const auto &s       = settings_.get();
        const auto *current = config::findPreset(s.preset);
        preview_ = new OutputView(this, themeFrom(current ? *current : config::defaultPreset(true)),
                                  makeGameFont(s.fontFamily, s.fontSize), tr("Preview"));
        preview_->SetMinSize(FromDIP(wxSize(460, 170)));
        preview_->appendLines(sampleLines());
        preview_->appendSystem(tr("Connected."));

        auto *grid = new wxFlexGridSizer(2, wxSize(10, 10));
        row(grid, presetLabel, preset_);
        row(grid, fontLabel, font_);
        auto *sizeRow = new wxBoxSizer(wxHORIZONTAL);
        sizeRow->Add(size_, wxSizerFlags().CenterVertical());
        sizeRow->Add(points, wxSizerFlags().CenterVertical().Border(wxLEFT, 6));
        grid->Add(sizeLabel, wxSizerFlags().CenterVertical().Right());
        grid->Add(sizeRow);
        auto *outer = new wxBoxSizer(wxVERTICAL);
        outer->Add(grid, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
        outer->Add(preview_, wxSizerFlags(1).Expand().Border(wxALL, 20));
        SetSizerAndFit(outer);

        preset_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
          const int i = preset_->GetSelection();
          if (i == wxNOT_FOUND)
            return;
          const std::string id(config::themePresets()[static_cast<std::size_t>(i)].id);
          change([&id](config::Settings &s) { s.preset = id; });
        });
        font_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
          const int         i      = font_->GetSelection();
          const std::string family = i <= 0 ? std::string()
                                            : faces_[static_cast<std::size_t>(i - 1)].utf8_string();
          change([&family](config::Settings &s) { s.fontFamily = family; });
        });
        size_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent &) {
          const int points = size_->GetValue();
          change([points](config::Settings &s) { s.fontSize = points; });
        });
        show(settings_.get());
      }

    private:
      void show(const config::Settings &s) override {
        const auto presets = config::themePresets();
        const auto *p      = config::findPreset(s.preset);
        preset_->SetSelection(p ? static_cast<int>(p - presets.data()) : 0);
        const auto it = std::ranges::find(faces_, fromUtf8(s.fontFamily));
        font_->SetSelection(s.fontFamily.empty() || it == faces_.end()
                                ? 0
                                : static_cast<int>(it - faces_.begin()) + 1);
        size_->SetValue(s.fontSize);
        preview_->setAppearance(themeFrom(p ? *p : config::defaultPreset(true)),
                                makeGameFont(s.fontFamily, s.fontSize));
      }

      wxChoice             *preset_;
      wxChoice             *font_;
      std::vector<wxString> faces_;
      wxSpinCtrl           *size_;
      OutputView           *preview_;
    };

    class AccessibilityPanel final : public Page {
    public:
      AccessibilityPanel(wxWindow *parent, config::SettingsStore &settings)
          : Page(parent, settings) {
#ifdef __WXOSX__
        announce_ = new wxCheckBox(this, wxID_ANY, tr("Announce new lines with VoiceOver"));
        setAccessibleLabel(announce_, tr("Announce new lines with VoiceOver"));
#else
        announce_ = new wxCheckBox(this, wxID_ANY, tr("Announce new lines with the screen reader"));
        setAccessibleLabel(announce_, tr("Announce new lines with the screen reader"));
#endif
        auto *hint = note(this, tr("New game text is read aloud as it arrives."));
        auto *outer = new wxBoxSizer(wxVERTICAL);
        outer->Add(announce_, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
        outer->Add(hint, wxSizerFlags().Border(wxLEFT, 42).Border(wxBOTTOM, 20));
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

    class GeneralPage final : public wxStockPreferencesPage {
    public:
      explicit GeneralPage(config::SettingsStore &s)
          : wxStockPreferencesPage(Kind_General), settings_(s) {}
      wxWindow *CreateWindow(wxWindow *parent) override {
        return new GeneralPanel(parent, settings_);
      }

    private:
      config::SettingsStore &settings_;
    };

    class AppearancePage final : public wxPreferencesPage {
    public:
      explicit AppearancePage(config::SettingsStore &s) : settings_(s) {}
      wxString GetName() const override {
        return tr("Appearance");
      }
      wxBitmapBundle GetIcon() const override {
        return systemSymbol("paintpalette");
      }
      wxWindow *CreateWindow(wxWindow *parent) override {
        return new AppearancePanel(parent, settings_);
      }

    private:
      config::SettingsStore &settings_;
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

  SettingsWindow::SettingsWindow(config::SettingsStore &settings)
      : editor_(std::make_unique<wxPreferencesEditor>(tr("Settings"))) {
    // The editor owns its pages.
    editor_->AddPage(new GeneralPage(settings));
    editor_->AddPage(new AppearancePage(settings));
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
