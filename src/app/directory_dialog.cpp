#include "app/directory_dialog.hpp"

#include <chrono>
#include <utility>

#include <wx/activityindicator.h>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/dataview.h>
#include <wx/datetime.h>
#include <wx/hyperlink.h>
#include <wx/sizer.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>
#include <wx/windowptr.h>

#include "app/platform.hpp"
#include "app/sheets.hpp"
#include "app/text.hpp"
#include "core/encoding/encoding.hpp"
#include "core/log/debug_log.hpp"
#include "core/net/transport_kind.hpp"

namespace telnetica::app {

  namespace {

    constexpr int kDetailsWidth = 260;

    // Why the directory could not be updated, as the end of a sentence.
    wxString reasonText(const directory::State &state) {
      using directory::DocumentError;
      using directory::FetchError;
      if (state.documentError) {
        switch (*state.documentError) {
        case DocumentError::NotJson:
        case DocumentError::BadShape:
          return tr("what was received is not a MUD directory");
        case DocumentError::NewerSchema:
          return tr("it needs a newer version of Telnetica");
        }
      }
      switch (state.error) {
      case FetchError::Certificate:
        return tr("the server's certificate could not be verified");
      case FetchError::Timeout:
        return tr("the server took too long to answer");
      case FetchError::TooLarge:
        return tr("it is larger than a directory can be");
      case FetchError::TooManyRedirects:
      case FetchError::BadRedirect:
        return tr("the server sent it somewhere else");
      case FetchError::BadStatus:
        return tr("the server answered with an error");
      case FetchError::None:
      case FetchError::Network:
      case FetchError::Cancelled:
        break;
      }
      return tr("the server could not be reached");
    }

    // Where Add and Connect go: "host:port", the path for WebSocket, and
    // the connection type when it is not telnet.
    wxString addressText(const config::Mud &mud) {
      wxString where = wxString::Format("%s:%u", fromUtf8(mud.host),
                                        static_cast<unsigned>(mud.port));
      if (isWebSocket(mud.transport) && mud.path != "/")
        where += fromUtf8(mud.path);
      if (mud.transport == TransportKind::Tls)
        where += wxString::FromUTF8(" · TLS");
      else if (isWebSocket(mud.transport))
        where +=
            wxString::FromUTF8(" · ") + fromUtf8(transportId(mud.transport));
      return where;
    }

    wxString joined(const std::vector<std::string> &tags) {
      wxString out;
      for (const auto &tag : tags)
        out += (out.empty() ? "" : ", ") + fromUtf8(tag);
      return out;
    }

  }  // namespace

  DirectoryDialog::DirectoryDialog(wxWindow                           *parent,
                                   std::shared_ptr<directory::Fetcher> fetcher,
                                   std::filesystem::path cacheFile,
                                   config::MudLibrary   &muds,
                                   std::string           defaultEncoding,
                                   std::optional<bool>   dark)
      : wxDialog(parent, wxID_ANY, tr("MUD Directory"), wxDefaultPosition,
                 wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
        muds_(muds), defaultEncoding_(std::move(defaultEncoding)),
        loader_(std::make_unique<directory::Loader>(std::move(cacheFile),
                                                    std::move(fetcher))) {
    auto *heading = new wxStaticText(this, wxID_ANY, tr("MUD Directory"));
    heading->SetFont(heading->GetFont().Bold());

    search_ = new wxSearchCtrl(this, wxID_ANY, "", wxDefaultPosition,
                               wxDefaultSize, wxTE_PROCESS_ENTER);
    // TRANSLATORS: the hint in the directory's search field.
    search_->SetDescriptiveText(
        tr("Search by name, tag, language or description"));
    setAccessibleLabel(search_, tr("Search the directory"));

    spinner_    = new wxActivityIndicator(this, wxID_ANY);
    statusText_ = new wxStaticText(this, wxID_ANY, "");

    list_ = new wxDataViewListCtrl(this, wxID_ANY, wxDefaultPosition,
                                   wxSize(FromDIP(480), FromDIP(260)),
                                   wxDV_SINGLE | wxDV_ROW_LINES);
    list_->AppendTextColumn(tr("Name"), wxDATAVIEW_CELL_INERT, FromDIP(160));
    // TRANSLATORS: a column of the MUD directory: the MUD's language.
    list_->AppendTextColumn(tr("Language"), wxDATAVIEW_CELL_INERT, FromDIP(70));
    // TRANSLATORS: a column of the MUD directory: words that describe the
    // MUD (fantasy, roleplay, ...).
    list_->AppendTextColumn(tr("Tags"), wxDATAVIEW_CELL_INERT, FromDIP(240));
    setAccessibleLabel(list_, tr("MUDs in the directory"));

    name_ = new wxStaticText(this, wxID_ANY, "");
    name_->SetFont(name_->GetFont().Bold());
    description_   = new wxStaticText(this, wxID_ANY, "");
    addressLabel_  = new wxStaticText(this, wxID_ANY, tr("Address"));
    address_       = new wxStaticText(this, wxID_ANY, "");
    encodingLabel_ = new wxStaticText(this, wxID_ANY, tr("Encoding"));
    encoding_      = new wxStaticText(this, wxID_ANY, "");
    // TRANSLATORS: the MUD's web site, in the directory's details.
    websiteLabel_ = new wxStaticText(this, wxID_ANY, tr("Website"));
    website_      = new wxHyperlinkCtrl(this, wxID_ANY, " ", " ");
    for (wxStaticText *label : {addressLabel_, encodingLabel_, websiteLabel_})
      label->SetForegroundColour(secondaryText());

    notice_ = new wxStaticText(this, wxID_ANY, "");

    auto *details = new wxBoxSizer(wxVERTICAL);
    details->Add(name_, wxSizerFlags().Border(wxBOTTOM, 6));
    details->Add(description_, wxSizerFlags().Border(wxBOTTOM, 14));
    for (auto [label, value] :
         {std::pair<wxStaticText *, wxWindow *>{addressLabel_, address_},
          {encodingLabel_, encoding_},
          {websiteLabel_, website_}}) {
      details->Add(label);
      details->Add(value, wxSizerFlags().Border(wxBOTTOM, 10));
    }
    details->SetMinSize(wxSize(FromDIP(kDetailsWidth), -1));

    auto *body = new wxBoxSizer(wxHORIZONTAL);
    body->Add(list_, wxSizerFlags(1).Expand());
    body->Add(details, wxSizerFlags().Border(wxLEFT, 20));

    auto *statusRow = new wxBoxSizer(wxHORIZONTAL);
    statusRow->Add(spinner_,
                   wxSizerFlags().CenterVertical().Border(wxRIGHT, 8));
    statusRow->Add(statusText_, wxSizerFlags(1).CenterVertical());

    // Add on the left, apart; Close and Connect where a sheet's buttons go.
    add_ = new wxButton(this, wxID_ANY, tr("Add to Saved MUDs"));
    setAccessibleLabel(add_, tr("Add to Saved MUDs"));
    auto *close = new wxButton(this, wxID_CANCEL, tr("Close"));
    connect_    = new wxButton(this, wxID_OK, tr("Connect"));
    connect_->SetDefault();
    setAccessibleLabel(connect_, tr("Connect"));
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(add_);
    buttons->AddStretchSpacer();
    buttons->Add(close, wxSizerFlags().Border(wxRIGHT, 8));
    buttons->Add(connect_);

    auto *outer = new wxBoxSizer(wxVERTICAL);
    outer->Add(heading, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    outer->Add(search_,
               wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxTOP, 20));
    outer->Add(statusRow,
               wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxTOP, 10));
    outer->Add(body,
               wxSizerFlags(1).Expand().Border(wxLEFT | wxRIGHT | wxTOP, 10));
    outer->Add(notice_, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 10));
    outer->Add(buttons, wxSizerFlags().Expand().Border(wxALL, 20));
    SetSizerAndFit(outer);
    applyAppearance(this, dark);

    search_->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { filter(); });
    search_->Bind(wxEVT_SEARCH, [this](wxCommandEvent &) {
      if (!shown_.empty())
        list_->SetFocus();
    });
    list_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,
                [this](wxDataViewEvent &) { showDetails(); });
    list_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,
                [this](wxDataViewEvent &) { connect(); });
    add_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { add(); });
    connect_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { connect(); });
    Bind(wxEVT_CHAR_HOOK, &DirectoryDialog::onKey, this);

    showDetails();
    notice_->Hide();
    setStatus(tr("Loading the directory…"), true);
    search_->SetFocus();

    // The answer comes on the loader's thread; it is shown on this one, if
    // the sheet is still open.
    loader_->start([alive = std::weak_ptr<bool>(alive_),
                    this](directory::State state) {
      wxTheApp->CallAfter([alive, this, state = std::move(state)]() mutable {
        if (!alive.expired())
          loaded(std::move(state));
      });
    });
  }

  DirectoryDialog::~DirectoryDialog() {
    alive_.reset();
    loader_.reset();  // cancels a fetch still running, and waits for it
  }

  // Spoken when it changes, not at every key typed in the search field.
  void DirectoryDialog::setStatus(const wxString &text, bool busy) {
    const bool changed = text != shownStatus_;
    shownStatus_       = text;
    statusText_->SetLabel(text);
    statusText_->Wrap(GetClientSize().x > 0 ? GetClientSize().x - FromDIP(60)
                                            : -1);
    if (busy) {
      spinner_->Show();
      spinner_->Start();
    } else {
      spinner_->Stop();
      spinner_->Hide();
    }
    statusText_->Show(!text.empty());
    Layout();
    if (changed && !text.empty())
      announce(this, text);
  }

  void DirectoryDialog::loaded(directory::State state) {
    using directory::Status;
    entries_ = std::move(state.directory.muds);
    switch (state.status) {
    case Status::Current:
      status_ =
          entries_.empty() ? tr("The directory has no MUDs yet.") : wxString();
      break;
    case Status::NotPublished:
      status_ = tr("The directory has not been published yet.");
      break;
    case Status::Offline: {
      const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                               state.fetched->time_since_epoch())
                               .count();
      // TRANSLATORS: %s is a date. The directory could not be fetched again,
      // so the copy kept from that day is shown.
      status_ = wxString::Format(
          tr("Could not update the directory (%s). "
             "Showing the copy from %s."),
          reasonText(state),
          wxDateTime(static_cast<time_t>(seconds)).FormatDate());
      break;
    }
    case Status::Failed:
      // TRANSLATORS: %s says why, e.g. "the server could not be reached".
      status_ = wxString::Format(tr("Could not load the directory: %s."),
                                 reasonText(state));
      break;
    case Status::Unavailable:
      status_ = tr("This copy of Telnetica was built without TLS, so it "
                   "cannot fetch the directory.");
      break;
    }
    filter();
    if (status_.empty() && !entries_.empty())
      announce(this,
               wxString::Format(trn("%u MUD in the directory",
                                    "%u MUDs in the directory",
                                    static_cast<unsigned>(entries_.size())),
                                static_cast<unsigned>(entries_.size())));
  }

  void DirectoryDialog::filter() {
    const directory::Entry *before = selected();
    const std::string       keep   = before ? before->name : std::string();
    const std::string       query  = search_->GetValue().utf8_string();
    list_->DeleteAllItems();
    shown_.clear();
    int select = 0;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
      const auto &e = entries_[i];
      if (!directory::matches(e, query))
        continue;
      if (e.name == keep)
        select = static_cast<int>(shown_.size());
      wxVector<wxVariant> row;
      row.push_back(wxVariant(fromUtf8(e.name)));
      row.push_back(wxVariant(fromUtf8(e.language)));
      row.push_back(wxVariant(joined(e.tags)));
      list_->AppendItem(row);
      shown_.push_back(i);
    }
    if (!shown_.empty())
      list_->SelectRow(static_cast<unsigned>(select));
    // The state's own line, or, with MUDs to search, why none shows.
    if (!status_.empty() || entries_.empty())
      setStatus(status_, false);
    else if (shown_.empty())
      // TRANSLATORS: %s is what was typed in the directory's search field.
      setStatus(
          wxString::Format(tr("No MUDs match “%s”."), search_->GetValue()),
          false);
    else
      setStatus(wxString(), false);
    showDetails();
  }

  const directory::Entry *DirectoryDialog::selected() const {
    const int row = list_->GetSelectedRow();
    if (row == wxNOT_FOUND || row >= static_cast<int>(shown_.size()))
      return nullptr;
    return &entries_[shown_[static_cast<std::size_t>(row)]];
  }

  void DirectoryDialog::showDetails() {
    const directory::Entry *e = selected();
    add_->Enable(e != nullptr);
    connect_->Enable(e != nullptr);
    for (wxWindow *w : std::initializer_list<wxWindow *>{
             name_, description_, addressLabel_, address_, encodingLabel_,
             encoding_, websiteLabel_, website_})
      w->Show(e != nullptr);
    if (!e) {
      Layout();
      return;
    }
    const config::Mud mud = directory::mudFor(*e, defaultEncoding_);
    name_->SetLabel(fromUtf8(e->name));
    description_->SetLabel(fromUtf8(e->description));
    description_->Wrap(FromDIP(kDetailsWidth));
    description_->Show(!e->description.empty());
    address_->SetLabel(addressText(mud));
    const auto *info = encoding::findEncoding(mud.encoding);
    encoding_->SetLabel(info ? fromUtf8(info->displayName)
                             : fromUtf8(mud.encoding));
    const bool site = !e->website.empty();
    websiteLabel_->Show(site);
    website_->Show(site);
    if (site) {
      website_->SetLabel(fromUtf8(e->website));
      website_->SetURL(fromUtf8(e->website));
    }
    Layout();
  }

  void DirectoryDialog::add() {
    const directory::Entry *e = selected();
    if (!e)
      return;
    const config::Mud mud  = directory::mudFor(*e, defaultEncoding_);
    const wxString    name = fromUtf8(mud.name);
    const auto        id   = muds_.add(mud);
    wxString          text;
    if (id) {
      // TRANSLATORS: %s is the name of a MUD from the directory.
      text = wxString::Format(tr("Added %s to your saved MUDs."), name);
      log::write("directory", "added " + mud.name);
      if (onAdded)
        onAdded(*id);
    } else if (id.error() == config::MudError::DuplicateName) {
      text = wxString::Format(
          tr("You already have a saved MUD named %s: rename it to add this "
             "one."),
          name);
    } else {
      text = wxString::Format(tr("Could not save %s."), name);
    }
    notice_->SetLabel(text);
    notice_->Wrap(GetClientSize().x - FromDIP(40));
    notice_->Show();
    Layout();
    announce(this, text);
  }

  void DirectoryDialog::connect() {
    const directory::Entry *e = selected();
    if (!e)
      return;
    chosen_ = directory::mudFor(*e, defaultEncoding_);
    EndModal(wxID_OK);
  }

  // Down in the search field goes to the list, as Enter does; Enter in the
  // list connects.
  void DirectoryDialog::onKey(wxKeyEvent &event) {
    wxWindow  *focused = wxWindow::FindFocus();
    const auto within  = [focused](wxWindow *w) {
      return focused && (focused == w || w->IsDescendant(focused));
    };
    const int  key   = event.GetKeyCode();
    const bool plain = event.GetModifiers() == wxMOD_NONE;
    if (plain && key == WXK_DOWN && within(search_) && !shown_.empty()) {
      list_->SetFocus();
      return;
    }
    if (plain && (key == WXK_RETURN || key == WXK_NUMPAD_ENTER) &&
        within(list_)) {
      connect();
      return;
    }
    event.Skip();
  }

  void browseDirectory(wxWindow                           *parent,
                       std::shared_ptr<directory::Fetcher> fetcher,
                       std::filesystem::path               cacheFile,
                       config::MudLibrary &muds, std::string defaultEncoding,
                       std::optional<bool>                         dark,
                       std::function<void(const std::string &id)>  added,
                       std::function<void(const config::Mud &mud)> connect) {
    const wxWindowPtr<DirectoryDialog> dialog(
        new DirectoryDialog(parent, std::move(fetcher), std::move(cacheFile),
                            muds, std::move(defaultEncoding), dark));
    dialog->onAdded = std::move(added);
    dialog->ShowWindowModalThenDo(
        [dialog, connect = std::move(connect)](int code) {
          if (code == wxID_OK && dialog->chosen() && connect &&
              !beingDestroyed(dialog.get()))
            connect(*dialog->chosen());
        });
  }

}  // namespace telnetica::app
