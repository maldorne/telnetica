#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <wx/dialog.h>

#include "core/config/mud.hpp"
#include "core/directory/loader.hpp"

class wxActivityIndicator;
class wxButton;
class wxDataViewListCtrl;
class wxHyperlinkCtrl;
class wxSearchCtrl;
class wxStaticText;

namespace telnetica::app {

  // The shared MUD directory, as a sheet on the window: a search field, the
  // list of MUDs (name, language, tags) with the selected one's details
  // beside it (description, address, encoding, website), and Add to Saved
  // MUDs, Close and Connect. Opening it loads the directory (fetched at
  // most once a day; see directory::load) while a native activity
  // indicator spins; a directory not published yet, an offline copy and a
  // failure each say so in the status line over the list.
  class DirectoryDialog : public wxDialog {
  public:
    DirectoryDialog(wxWindow                           *parent,
                    std::shared_ptr<directory::Fetcher> fetcher,
                    std::filesystem::path cacheFile, config::MudLibrary &muds,
                    std::string defaultEncoding, std::optional<bool> dark);
    ~DirectoryDialog() override;

    // After Connect: the MUD to connect to, as Add would save it.
    const std::optional<config::Mud> &chosen() const {
      return chosen_;
    }

    // A MUD was added to the saved ones; `id` is its id.
    std::function<void(const std::string &id)> onAdded;

  private:
    void                    loaded(directory::State state);
    void                    filter();
    void                    showDetails();
    const directory::Entry *selected() const;
    void                    setStatus(const wxString &text, bool busy);
    void                    add();
    void                    connect();
    void                    onKey(wxKeyEvent &event);

    config::MudLibrary                &muds_;
    std::string                        defaultEncoding_;
    std::unique_ptr<directory::Loader> loader_;
    std::shared_ptr<bool>              alive_ = std::make_shared<bool>(true);
    std::vector<directory::Entry>      entries_;
    std::vector<std::size_t>           shown_;   // rows: indexes in entries_
    wxString                           status_;  // the state's own line
    wxString                           shownStatus_;  // the line shown now
    std::optional<config::Mud>         chosen_;
    wxSearchCtrl                      *search_;
    wxActivityIndicator               *spinner_;
    wxStaticText                      *statusText_;
    wxDataViewListCtrl                *list_;
    wxStaticText                      *name_;
    wxStaticText                      *description_;
    wxStaticText                      *addressLabel_;
    wxStaticText                      *address_;
    wxStaticText                      *encodingLabel_;
    wxStaticText                      *encoding_;
    wxStaticText                      *websiteLabel_;
    wxHyperlinkCtrl                   *website_;
    wxStaticText                      *notice_;
    wxButton                          *add_;
    wxButton                          *connect_;
  };

  // Opens the sheet on `parent`; `connect` is called with the MUD chosen
  // when the user presses Connect. `dark`: the appearance; empty for the
  // system's (see applyAppearance).
  void browseDirectory(wxWindow                           *parent,
                       std::shared_ptr<directory::Fetcher> fetcher,
                       std::filesystem::path               cacheFile,
                       config::MudLibrary &muds, std::string defaultEncoding,
                       std::optional<bool>                         dark,
                       std::function<void(const std::string &id)>  added,
                       std::function<void(const config::Mud &mud)> connect);

}  // namespace telnetica::app
