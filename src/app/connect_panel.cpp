#include "app/connect_panel.hpp"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/valtext.h>

#include "app/text.hpp"
#include "core/encoding/encoding.hpp"

namespace telnetica::app {

  ConnectPanel::ConnectPanel(wxWindow *parent) : wxPanel(parent) {
    auto *heading = new wxStaticText(this, wxID_ANY, tr("Connect to a MUD"));
    heading->SetFont(heading->GetFont().Scaled(1.4f).Bold());

    host_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                           wxSize(260, -1), wxTE_PROCESS_ENTER);
    host_->SetHint("mud.example.org");
    port_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                           wxSize(90, -1), wxTE_PROCESS_ENTER,
                           wxTextValidator(wxFILTER_DIGITS));
    port_->SetHint("4000");
    encoding_ = new wxChoice(this, wxID_ANY);
    for (const auto &info : encoding::encodings())
      encoding_->Append(fromUtf8(info.displayName));
    encoding_->SetSelection(0);  // UTF-8, first in the manifest

    error_ = new wxStaticText(this, wxID_ANY, "");
    error_->Hide();
    auto *connect = new wxButton(this, wxID_OK, tr("Connect"));
    connect->SetDefault();

    auto *grid = new wxFlexGridSizer(2, wxSize(12, 10));
    grid->AddGrowableCol(1);
    const auto label = [this](const char *text) {
      return new wxStaticText(this, wxID_ANY, tr(text));
    };
    grid->Add(label("Host"), wxSizerFlags().CenterVertical().Right());
    grid->Add(host_, wxSizerFlags().Expand());
    grid->Add(label("Port"), wxSizerFlags().CenterVertical().Right());
    grid->Add(port_);
    grid->Add(label("Encoding"), wxSizerFlags().CenterVertical().Right());
    grid->Add(encoding_, wxSizerFlags().Expand());

    auto *column = new wxBoxSizer(wxVERTICAL);
    column->Add(heading, wxSizerFlags().Border(wxBOTTOM, 18));
    column->Add(grid, wxSizerFlags().Expand());
    column->Add(error_, wxSizerFlags().Border(wxTOP, 10));
    column->Add(connect, wxSizerFlags().Right().Border(wxTOP, 18));

    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->AddStretchSpacer(2);
    outer->Add(column, wxSizerFlags().Center());
    outer->AddStretchSpacer(3);
    SetSizer(outer);

    Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { submit(); }, wxID_OK);
    host_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { submit(); });
    port_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { submit(); });
  }

  void ConnectPanel::focus() {
    host_->SetFocus();
  }

  void ConnectPanel::showError(const wxString &message) {
    error_->SetLabel(message);
    error_->Show();
    Layout();
  }

  void ConnectPanel::submit() {
    const std::string host =
        host_->GetValue().Strip(wxString::both).utf8_string();
    unsigned long port = 0;
    if (host.empty()) {
      showError(tr("Enter the host name or address of the MUD."));
      host_->SetFocus();
      return;
    }
    if (!port_->GetValue().ToULong(&port) || port == 0 || port > 65535) {
      showError(tr("Enter a port between 1 and 65535."));
      port_->SetFocus();
      return;
    }
    error_->Hide();
    Layout();
    ConnectOptions options;
    options.host = host;
    options.port = static_cast<std::uint16_t>(port);
    options.encoding = std::string(
        encoding::encodings()[static_cast<std::size_t>(
                                  encoding_->GetSelection())]
            .id);
    if (onConnect)
      onConnect(options);
  }

}  // namespace telnetica::app
