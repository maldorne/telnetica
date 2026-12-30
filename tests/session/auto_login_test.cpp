#include <doctest/doctest.h>

#include "core/session/auto_login.hpp"

using telnetica::asksForPassword;
using telnetica::AutoLogin;
using Action = AutoLogin::Action;
using State  = AutoLogin::State;

TEST_CASE("password prompts are told by their words") {
  CHECK(asksForPassword("Password: "));
  CHECK(asksForPassword("Enter your PASSWORD>"));
  CHECK(asksForPassword("Passwords must match. Password again:"));
  CHECK(asksForPassword("Contraseña: "));
  CHECK(asksForPassword("CONTRASEÑA:"));
  CHECK(asksForPassword("Contrasena:"));
  CHECK(asksForPassword("Introduce tu clave: "));
  CHECK(asksForPassword("Clave"));
  CHECK_FALSE(asksForPassword("By what name are you known? "));
  CHECK_FALSE(asksForPassword("The enclave gates open."));
  CHECK_FALSE(asksForPassword("passwordless> "));
  CHECK_FALSE(asksForPassword("> "));
  CHECK_FALSE(asksForPassword(""));
}

TEST_CASE("auto-login sends the name, then the password when echo is off") {
  AutoLogin login(true);
  CHECK(login.state() == State::WaitingForName);
  CHECK(login.prompt("By what name are you known? ") == Action::SendName);
  login.echoChanged(true);
  CHECK(login.prompt("Pass: ") == Action::SendPassword);
  CHECK(login.state() == State::Done);
  CHECK_FALSE(login.active());
  CHECK(login.prompt("Password: ") == Action::None);
}

TEST_CASE("auto-login sends the password when the prompt asks for it") {
  AutoLogin login(true);
  CHECK(login.prompt("Name: ") == Action::SendName);
  CHECK(login.prompt("Contraseña: ") == Action::SendPassword);
  CHECK(login.state() == State::Done);
}

TEST_CASE("each step happens once; anything unexpected stops it") {
  SUBCASE("a second name prompt") {
    AutoLogin login(true);
    CHECK(login.prompt("Name: ") == Action::SendName);
    CHECK(login.prompt("No such player. Name: ") == Action::None);
    CHECK(login.state() == State::Stopped);
    CHECK(login.prompt("Password: ") == Action::None);
  }
  SUBCASE("a password asked first") {
    AutoLogin login(true);
    CHECK(login.prompt("Password: ") == Action::None);
    CHECK(login.state() == State::Stopped);
  }
  SUBCASE("echo off at the first prompt") {
    AutoLogin login(true);
    login.echoChanged(true);
    CHECK(login.prompt("Name: ") == Action::None);
    CHECK(login.state() == State::Stopped);
  }
  SUBCASE("the user typing") {
    AutoLogin login(true);
    CHECK(login.prompt("Name: ") == Action::SendName);
    login.stop();
    CHECK(login.prompt("Password: ") == Action::None);
    CHECK(login.state() == State::Stopped);
  }
}

TEST_CASE("without a password only the name is sent") {
  AutoLogin login(false);
  CHECK(login.prompt("Name: ") == Action::SendName);
  CHECK(login.state() == State::Done);
  CHECK(login.prompt("Password: ") == Action::None);
  login.stop();
  CHECK(login.state() == State::Done);  // finished is not stopped
}
