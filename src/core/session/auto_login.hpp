#pragma once

#include <cstdint>
#include <string_view>

namespace telnetica {

  // Whether a prompt asks for a password: it has the word "password",
  // "contraseña" or "clave" in it, in any case, with or without accents.
  // Whole words only: "Passwords:" and "Clave:" count, "enclave" does not.
  bool asksForPassword(std::string_view prompt);

  // Logs a character in, one step per prompt: the name at the first prompt,
  // the password at the next one if the server has turned its echo off or
  // the prompt asks for a password. Each step happens at most once;
  // anything else stops it (a prompt that is not the one expected, the
  // user typing, a disconnect), and the user goes on by hand. Pure: the
  // session tells it what happens and sends what it says.
  class AutoLogin {
  public:
    enum class State : std::uint8_t {
      WaitingForName,
      WaitingForPassword,
      Done,
      Stopped
    };
    enum class Action : std::uint8_t {
      None,
      SendName,
      SendPassword
    };

    // Without a password, the name is all it sends.
    explicit AutoLogin(bool hasPassword);

    // A prompt arrived: a line ended by GA or EOR, or a partial line that
    // stayed unchanged for a moment.
    Action prompt(std::string_view text);
    // The server turned its echo off (true) or on again.
    void echoChanged(bool off);
    // The user typed a line, or the connection ended.
    void stop();

    State state() const {
      return state_;
    }
    bool active() const {
      return state_ == State::WaitingForName ||
             state_ == State::WaitingForPassword;
    }

  private:
    State state_;
    bool  hasPassword_;
    bool  echoOff_ = false;
  };

}  // namespace telnetica
