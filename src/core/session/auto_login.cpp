#include "core/session/auto_login.hpp"

#include <array>
#include <string>

#include "core/text/fold.hpp"

namespace telnetica {

  bool asksForPassword(std::string_view prompt) {
    // Folded: lower case and without accents ("contraseña" -> "contrasena").
    static constexpr std::array<std::string_view, 3> kWords = {
        "password", "contrasena", "clave"};
    const std::string folded = foldForSearch(prompt);
    const auto        letter = [](char c) {
      return (c >= 'a' && c <= 'z') || static_cast<unsigned char>(c) >= 0x80;
    };
    std::size_t at = 0;
    while (at < folded.size()) {
      while (at < folded.size() && !letter(folded[at]))
        ++at;
      std::size_t end = at;
      while (end < folded.size() && letter(folded[end]))
        ++end;
      std::string_view word(folded.data() + at, end - at);
      if (word.ends_with('s'))
        word.remove_suffix(1);  // "passwords", "claves"
      for (const auto w : kWords)
        if (word == w)
          return true;
      at = end;
    }
    return false;
  }

  AutoLogin::AutoLogin(bool hasPassword)
      : state_(State::WaitingForName), hasPassword_(hasPassword) {}

  AutoLogin::Action AutoLogin::prompt(std::string_view text) {
    switch (state_) {
    case State::WaitingForName:
      // A password asked before any name: not a login this knows.
      if (echoOff_ || asksForPassword(text)) {
        state_ = State::Stopped;
        return Action::None;
      }
      state_ = hasPassword_ ? State::WaitingForPassword : State::Done;
      return Action::SendName;
    case State::WaitingForPassword:
      if (echoOff_ || asksForPassword(text)) {
        state_ = State::Done;
        return Action::SendPassword;
      }
      // The name again, or a question: the user answers it.
      state_ = State::Stopped;
      return Action::None;
    case State::Done:
    case State::Stopped:
      return Action::None;
    }
    return Action::None;
  }

  void AutoLogin::echoChanged(bool off) {
    echoOff_ = off;
  }

  void AutoLogin::stop() {
    if (active())
      state_ = State::Stopped;
  }

}  // namespace telnetica
