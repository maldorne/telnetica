#include <memory>

#include <wx/app.h>

#include "app/main_frame.hpp"
#include "core/session/engine.hpp"

class TelneticaApp : public wxApp {
public:
  bool OnInit() override {
    if (!wxApp::OnInit())
      return false;
    SetAppName("Telnetica");
    SetAppDisplayName("Telnetica");
    engine_     = std::make_unique<telnetica::Engine>();
    auto *frame = new telnetica::app::MainFrame(*engine_);
    frame->Show();
    return true;
  }

  int OnExit() override {
    engine_.reset();  // windows are gone; stop the engine thread
    return wxApp::OnExit();
  }

private:
  std::unique_ptr<telnetica::Engine> engine_;
};

wxIMPLEMENT_APP(TelneticaApp);
