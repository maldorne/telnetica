#include <doctest/doctest.h>

#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>

#include "core/config/files.hpp"
#include "core/config/known_hosts.hpp"
#include "core/log/debug_log.hpp"
#include "core/log/session_log.hpp"
#include "core/session/engine.hpp"
#include "support/temp_dir.hpp"
#include "testmud/server.hpp"
#include "testmud/websocket_server.hpp"
#ifdef TELNETICA_TLS
#include "testmud/tls_server.hpp"
#endif

using namespace std::chrono_literals;
using telnetica::Failure;
using telnetica::SessionState;
using telnetica::StyledLine;
namespace asio = boost::asio;

namespace {

  // Collects what a session reports so a test can wait for it.
  class Recorder final : public telnetica::SessionListener {
  public:
    struct Seen {
      std::string                                     text;  // committed lines
      std::vector<StyledLine>                         lines;
      StyledLine                                      partial;
      std::vector<std::pair<SessionState, Failure>>   states;
      std::vector<telnetica::NetworkError>            errors;
      std::vector<bool>                               echoes;
      std::vector<std::string>                        encodings;
      std::vector<telnetica::net::CertificateInfo>    certificates;
    };

    void linesAppended(std::vector<StyledLine> lines) override {
      update([&](Seen &s) {
        for (const auto &l : lines) {
          s.text += l.text + "\n";
          s.lines.push_back(l);
        }
      });
    }

    void partialLineChanged(StyledLine line) override {
      update([&](Seen &s) { s.partial = std::move(line); });
    }

    void stateChanged(SessionState state, Failure failure,
                      telnetica::NetworkError error) override {
      update([&](Seen &s) {
        s.states.emplace_back(state, failure);
        s.errors.push_back(error);
      });
    }

    void echoModeChanged(bool hidden) override {
      update([&](Seen &s) { s.echoes.push_back(hidden); });
    }

    void encodingChanged(std::string id) override {
      update([&](Seen &s) { s.encodings.push_back(std::move(id)); });
    }

    void certificateNeedsTrust(telnetica::net::CertificateInfo c) override {
      update([&](Seen &s) { s.certificates.push_back(std::move(c)); });
    }

    bool waitFor(const std::function<bool(const Seen &)> &done,
                 std::chrono::milliseconds timeout = 5s) {
      std::unique_lock lock(mutex_);
      return changed_.wait_for(lock, timeout, [&] { return done(seen_); });
    }

    Seen snapshot() {
      std::lock_guard lock(mutex_);
      return seen_;
    }

  private:
    template <typename F>
    void update(F f) {
      std::lock_guard lock(mutex_);
      f(seen_);
      changed_.notify_all();
    }

    std::mutex              mutex_;
    std::condition_variable changed_;
    Seen                    seen_;
  };

  // The test MUD on ephemeral ports (telnet, and TLS when built), on its own
  // thread.
  class TestMud {
  public:
    TestMud()
        : server_(io_, asio::ip::make_address("127.0.0.1"), 0),
          login_(io_, asio::ip::make_address("127.0.0.1"), 0,
                 testmud::Greeting::Login),
          plainLogin_(io_, asio::ip::make_address("127.0.0.1"), 0,
                      testmud::Greeting::LoginWithoutEcho),
#ifdef TELNETICA_TLS
          tls_(io_, asio::ip::make_address("127.0.0.1"), 0),
          ws_(io_, asio::ip::make_address("127.0.0.1"), 0, tls_.context()),
#else
          ws_(io_, asio::ip::make_address("127.0.0.1"), 0),
#endif
          thread_([this] { io_.run(); }) {
    }

    ~TestMud() {
      io_.stop();
      thread_.join();
    }

    std::uint16_t port() const {
      return server_.port();
    }

    std::uint16_t wsPort() const {
      return ws_.port();
    }

    // A login before the menu, the password asked with the echo off.
    std::uint16_t loginPort() const {
      return login_.port();
    }

    // The same, with the echo left on.
    std::uint16_t plainLoginPort() const {
      return plainLogin_.port();
    }

#ifdef TELNETICA_TLS
    std::uint16_t tlsPort() const {
      return tls_.port();
    }
    const std::string &tlsFingerprint() const {
      return tls_.fingerprint();
    }
#endif

  private:
    asio::io_context io_;
    testmud::Server  server_;
    testmud::Server  login_;
    testmud::Server  plainLogin_;
#ifdef TELNETICA_TLS
    testmud::TlsServer tls_;
#endif
    testmud::WebSocketServer ws_;
    std::thread              thread_;
  };

  bool contains(const std::string &text, std::string_view part) {
    return text.find(part) != std::string::npos;
  }

  auto has(std::string_view part) {
    return [part](const Recorder::Seen &s) { return contains(s.text, part); };
  }

  auto lastState(SessionState state, Failure failure = Failure::None) {
    return [=](const Recorder::Seen &s) {
      return !s.states.empty() &&
             s.states.back() == std::pair{state, failure};
    };
  }

  // A connected session and the pieces it needs, torn down in order.
  struct Fixture {
    TestMud                              mud;
    telnetica::Engine                    engine;
    std::shared_ptr<Recorder>            recorder = std::make_shared<Recorder>();
    std::shared_ptr<telnetica::Session>  session  = engine.createSession(recorder);

    explicit Fixture(std::string encoding = "utf-8") {
      telnetica::ConnectOptions o;
      o.host     = "127.0.0.1";
      o.port     = mud.port();
      o.encoding = std::move(encoding);
      session->connect(o);
      REQUIRE(recorder->waitFor(has("Telnetica test MUD")));
      REQUIRE(recorder->waitFor(
          [](const auto &s) { return s.partial.text == "> "; }));
    }

    ~Fixture() {
      session->disconnect();
      // Whatever ended it: the server may have closed it already.
      recorder->waitFor([](const Recorder::Seen &s) {
        return !s.states.empty() &&
               s.states.back().first == SessionState::Disconnected;
      });
    }
  };

}  // namespace

TEST_CASE("the session connects and shows the menu and prompt") {
  Fixture f;
  const auto seen = f.recorder->snapshot();
  CHECK(seen.states.front().first == SessionState::Connecting);
  CHECK((seen.partial.flags & StyledLine::Prompt) != 0);
}

// Connecting over a live session reports the old one's end before the new
// one starts, so the player reads them in that order.
TEST_CASE("connecting again ends the live connection before the new one starts") {
  Fixture f;
  telnetica::ConnectOptions o;
  o.host = "127.0.0.1";
  o.port = f.mud.port();
  f.session->connect(o);
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return s.states.size() >= 5; }));
  const auto states = f.recorder->snapshot().states;
  using enum SessionState;
  CHECK(states[0].first == Connecting);
  CHECK(states[1].first == Connected);
  CHECK(states[2] == std::pair{Disconnected, Failure::None});
  CHECK(states[3].first == Connecting);
  CHECK(states[4].first == Connected);
}

TEST_CASE("sent commands are echoed after the prompt") {
  Fixture f;
  f.session->sendInput("help");
  CHECK(f.recorder->waitFor(has("> help\n")));
  CHECK(f.recorder->waitFor(has("Scenarios:")));
}

TEST_CASE("password mode hides input, sends it whole, then ends") {
  Fixture f;
  f.session->sendInput("echo");
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return !s.echoes.empty() && s.echoes.back(); }));
  f.session->sendInput("secret;x", telnetica::InputKind::Password);
  CHECK(f.recorder->waitFor(has("Password accepted (8 characters).")));
  CHECK(f.recorder->waitFor(
      [](const auto &s) { return s.echoes.size() == 2 && !s.echoes.back(); }));
  CHECK_FALSE(contains(f.recorder->snapshot().text, "secret"));
}

// The input line follows the server's echo mode a moment late; the kind it
// gives is what decides, so a line is sent the way it was kept.
TEST_CASE("a line is sent as the input line typed it, whatever the echo mode") {
  Fixture f;
  f.session->sendInput("help", telnetica::InputKind::Password);
  CHECK(f.recorder->waitFor(has("Scenarios:")));
  CHECK_FALSE(contains(f.recorder->snapshot().text, "> help"));

  f.session->sendInput("echo");
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return !s.echoes.empty() && s.echoes.back(); }));
  // Typed before the input line hid itself: a command, split and echoed.
  f.session->sendInput("ab;cd");
  CHECK(f.recorder->waitFor(has("Password: ab\ncd\n")));
}

TEST_CASE("GA and EOR end prompts") {
  Fixture f;
  f.session->sendInput("prompt");
  CHECK(f.recorder->waitFor(has("HP 100> \n")));
  CHECK(f.recorder->waitFor(has("Mana 50> \n")));
}

TEST_CASE("a server that closes mid-line ends the session cleanly") {
  Fixture f;
  f.session->sendInput("disconnect");
  REQUIRE(f.recorder->waitFor(
      lastState(SessionState::Disconnected, Failure::ClosedByServer)));
  const auto seen = f.recorder->snapshot();
  CHECK(contains(seen.text, "Line 5 before the cut."));
  CHECK(seen.partial.text == "This sentence is cut in the mid");
}

TEST_CASE("text arrives in the chosen encoding") {
  Fixture f("koi8-r");
  f.session->sendInput("encodings koi8-r");
  CHECK(f.recorder->waitFor(has(
      "Русский: Съешь же ещё этих мягких французских булок.")));
}

TEST_CASE("windows-1251 text containing byte 255 survives IAC escaping") {
  Fixture f("windows-1251");
  f.session->sendInput("encodings windows-1251");
  // 'я' is 0xFF in windows-1251.
  CHECK(f.recorder->waitFor(has("Съешь же ещё этих мягких")));
}

TEST_CASE("unusual negotiation is survived and the text keeps flowing") {
  Fixture f;
  f.session->sendInput("telnet");
  CHECK(f.recorder->waitFor(has("Text after the malformed subnegotiation.")));
  CHECK(f.recorder->waitFor(has("Text after an unknown command.")));
  CHECK(f.recorder->waitFor(
      has("Client answers: TTYPE accepted, GMCP refused, NAWS accepted.")));
}

TEST_CASE("the client answers NAWS, TTYPE, CHARSET and EOR") {
  Fixture f;
  f.session->setWindowSize(100, 30);
  f.session->sendInput("telnet-options");
  CHECK(f.recorder->waitFor(has("NAWS: 100x30, 1 report\n")));
  CHECK(f.recorder->waitFor(
      has("TTYPE: TELNETICA, XTERM-TRUECOLOR, MTTS 269, MTTS 269\n")));
  CHECK(f.recorder->waitFor(has("CHARSET: accepted UTF-8\n")));
  CHECK(f.recorder->waitFor(has("EOR: accepted\n")));
  // Already UTF-8: no switch to report.
  CHECK(f.recorder->snapshot().encodings.empty());
}

TEST_CASE("NAWS is sent again when the size changes, and only then") {
  Fixture f;
  f.session->setWindowSize(100, 30);
  f.session->sendInput("telnet-options");
  REQUIRE(f.recorder->waitFor(has("NAWS: 100x30, 1 report\n")));
  f.session->setWindowSize(100, 30);
  f.session->setWindowSize(90, 20);
  f.session->sendInput("telnet-options");
  CHECK(f.recorder->waitFor(has("NAWS: 90x20, 2 reports\n")));
}

TEST_CASE("a CHARSET request switches the encoding") {
  Fixture f("iso-8859-1");
  f.session->sendInput("telnet-options x-unknown KOI8-R utf-8");
  CHECK(f.recorder->waitFor(has("CHARSET: accepted KOI8-R\n")));
  // Asked before the switch: no UTF-8 bit.
  CHECK(f.recorder->waitFor(has("MTTS 265, MTTS 265\n")));
  CHECK(f.recorder->waitFor(
      has("Русский: Съешь же ещё этих мягких французских булок.")));
  CHECK(f.recorder->snapshot().encodings == std::vector<std::string>{"koi8-r"});
  // Typed text goes out in the new encoding too.
  f.session->sendInput("say Привет");
  CHECK(f.recorder->waitFor(has("You say: Привет\n")));
}

TEST_CASE("a CHARSET request can switch to a multi-byte encoding") {
  Fixture f;
  f.session->sendInput("telnet-options GB2312");
  CHECK(f.recorder->waitFor(has("CHARSET: accepted GB2312\n")));
  CHECK(f.recorder->waitFor(has("中文: 我能吞下玻璃而不傷身體。")));
  CHECK(f.recorder->snapshot().encodings == std::vector<std::string>{"gbk"});
  f.session->sendInput("say 你好");
  CHECK(f.recorder->waitFor(has("You say: 你好\n")));
}

TEST_CASE("ISO-2022-JP text and commands go through the telnet layer") {
  Fixture f;
  f.session->sendInput("telnet-options ISO-2022-JP");
  CHECK(f.recorder->waitFor(has("CHARSET: accepted ISO-2022-JP\n")));
  CHECK(f.recorder->waitFor(
      has("日本語: いろはにほへと ちりぬるを わかよたれそ")));
  f.session->sendInput("say 日本 ¥100");
  CHECK(f.recorder->waitFor(has("You say: 日本 ¥100\n")));
}

TEST_CASE("a CHARSET request with nothing known is rejected") {
  Fixture f;
  f.session->sendInput("telnet-options x-unknown x-other");
  CHECK(f.recorder->waitFor(has("CHARSET: rejected\n")));
  CHECK(f.recorder->snapshot().encodings.empty());
}

TEST_CASE(
    "MCCP2 text is inflated, and plain text follows the end of the stream") {
  Fixture f;
  // The start, the page, the end and plain text come in one write: one
  // read cut three ways.
  f.session->sendInput("compress");
  CHECK(f.recorder->waitFor(has("Compression on (MCCP2).\n")));
  CHECK(f.recorder->waitFor(has("Compressed line 01: The quick brown fox")));
  CHECK(f.recorder->waitFor(has(
      "Compressed line 40: The quick brown fox jumps over the lazy dog.\n")));
  CHECK(f.recorder->waitFor(has("Compression off: this line came plain.")));
  // Again, with the option already on.
  f.session->sendInput("compress");
  CHECK(f.recorder->waitFor([](const Recorder::Seen &s) {
    std::size_t n = 0;
    for (auto at = s.text.find("Compression off"); at != std::string::npos;
         at      = s.text.find("Compression off", at + 1))
      ++n;
    return n == 2;
  }));
  f.session->sendInput("say after");
  CHECK(f.recorder->waitFor(has("You say: after\n")));
}

TEST_CASE("MCCP2 survives its start and stream cut across many reads") {
  Fixture f;
  f.session->sendInput("compress split");
  CHECK(f.recorder->waitFor(
      has("Compressed line 40: The quick brown fox jumps over the lazy dog.\n"),
      10s));
  CHECK(f.recorder->waitFor(has("Compression off: this line came plain.")));
  f.session->sendInput("say after");
  CHECK(f.recorder->waitFor(has("You say: after\n")));
}

TEST_CASE("a corrupted MCCP2 stream ends the connection") {
  Fixture f;
  f.session->sendInput("compress broken");
  CHECK(f.recorder->waitFor(
      lastState(SessionState::Disconnected, Failure::Compression)));
}

TEST_CASE("with MCCP3 on, what the client sends is compressed") {
  Fixture f;
  f.session->sendInput("compress-input");
  REQUIRE(f.recorder->waitFor([](const Recorder::Seen &s) {
    return s.partial.text.ends_with("Type a line: ");
  }));
  f.session->sendInput("hello through zlib");
  CHECK(f.recorder->waitFor(has("You sent: hello through zlib\n")));
  CHECK(f.recorder->waitFor(has(" bytes compressed, ")));
  // It stays on for the rest of the connection.
  f.session->sendInput("say still compressed");
  CHECK(f.recorder->waitFor(has("You say: still compressed\n")));
}

TEST_CASE("a flood arrives complete") {
  Fixture f;
  f.session->sendInput("flood 5000");
  CHECK(f.recorder->waitFor(has("Line 005000 "), 20s));
}

TEST_CASE("a refused connection is reported") {
  std::uint16_t port;
  {
    asio::io_context        io;
    asio::ip::tcp::acceptor probe(
        io, asio::ip::tcp::endpoint(asio::ip::make_address("127.0.0.1"), 0));
    port = probe.local_endpoint().port();
  }
  telnetica::Engine engine;
  auto              recorder = std::make_shared<Recorder>();
  auto              session  = engine.createSession(recorder);
  telnetica::ConnectOptions o;
  o.host = "127.0.0.1";
  o.port = port;
  session->connect(o);
  REQUIRE(recorder->waitFor(
      lastState(SessionState::Disconnected, Failure::Refused)));
  const auto error = recorder->snapshot().errors.back();
  CHECK(error.system);
  CHECK(error.code != 0);
}

TEST_CASE("an unknown host is reported") {
  telnetica::Engine engine;
  auto              recorder = std::make_shared<Recorder>();
  auto              session  = engine.createSession(recorder);
  telnetica::ConnectOptions o;
  o.host = "no-such-host.invalid";
  o.port = 4000;
  session->connect(o);
  CHECK(recorder->waitFor(
      lastState(SessionState::Disconnected, Failure::HostNotFound), 15s));
}

namespace {

  class LogCapture final : public telnetica::log::Sink {
  public:
    void write(std::string_view line) override {
      std::lock_guard lock(mutex_);
      lines_.emplace_back(line);
    }
    std::vector<std::string> lines() {
      std::lock_guard lock(mutex_);
      return lines_;
    }

  private:
    std::mutex               mutex_;
    std::vector<std::string> lines_;
  };

}  // namespace

TEST_CASE("the debug log gets the compression ratio at disconnect") {
  auto sink = std::make_shared<LogCapture>();
  telnetica::log::setSink(sink);
  {
    Fixture f;
    f.session->sendInput("compress");
    REQUIRE(f.recorder->waitFor(has("Compression off")));
    f.session->sendInput("compress-input");
    REQUIRE(f.recorder->waitFor([](const Recorder::Seen &s) {
      return s.partial.text.ends_with("Type a line: ");
    }));
    f.session->sendInput("look");
    REQUIRE(f.recorder->waitFor(has("You sent: look\n")));
  }
  telnetica::log::setSink(nullptr);
  bool mccp2 = false;
  bool mccp3 = false;
  for (const auto &l : sink->lines()) {
    mccp2 = mccp2 || contains(l, "telnet: mccp2 received: ");
    mccp3 = mccp3 || contains(l, "telnet: mccp3 sent: ");
  }
  CHECK(mccp2);
  CHECK(mccp3);
}

TEST_CASE("the debug log records the connection but never what is typed") {
  auto sink = std::make_shared<LogCapture>();
  telnetica::log::setSink(sink);
  {
    Fixture f;
    f.session->sendInput("echo");
    REQUIRE(f.recorder->waitFor(
        [](const auto &s) { return !s.echoes.empty() && s.echoes.back(); }));
    f.session->sendInput("secret;x", telnetica::InputKind::Password);
    REQUIRE(f.recorder->waitFor(has("Password accepted (8 characters).")));
  }
  telnetica::log::setSink(nullptr);
  const auto lines = sink->lines();
  const auto any   = [&lines](std::string_view part) {
    for (const auto &l : lines)
      if (contains(l, part))
        return true;
    return false;
  };
  CHECK(any("session: connected to 127.0.0.1:"));
  CHECK(any("telnet: remote option 1 on"));
  CHECK(any("session: disconnected from 127.0.0.1:"));
  CHECK_FALSE(any("secret"));
  CHECK_FALSE(any("Password accepted"));
}

TEST_CASE(
    "a session log has the prompts and sent commands but never a password") {
  test_support::TempDir   dir;
  std::vector<StyledLine> lines;
  {
    Fixture f;
    f.session->sendInput("help");
    REQUIRE(f.recorder->waitFor(has("Scenarios:")));
    f.session->sendInput("echo");
    REQUIRE(f.recorder->waitFor(
        [](const auto &s) { return !s.echoes.empty() && s.echoes.back(); }));
    f.session->sendInput("secret", telnetica::InputKind::Password);
    REQUIRE(f.recorder->waitFor(has("Password accepted (6 characters).")));
    lines = f.recorder->snapshot().lines;
  }
  telnetica::log::SessionLog log;
  REQUIRE(log.open(dir / "a.txt"));
  for (const auto &line : lines)
    log.append(line);
  REQUIRE(log.close());
  const auto text = telnetica::config::readFile(dir / "a.txt").value_or("");
  CHECK(contains(text, "Telnetica test MUD"));
  CHECK(contains(text, "\n> help\n"));
  CHECK(contains(text, "\n> echo\n"));
  CHECK(contains(text, "Password accepted (6 characters)."));
  CHECK_FALSE(contains(text, "secret"));
  CHECK_FALSE(contains(text, "\x1b"));
  CHECK_FALSE(contains(text, "\r"));
}

#ifdef TELNETICA_TLS

namespace {

  using telnetica::net::CertificateProblem;

  // A session to the test MUD's TLS port, pinning in a known_hosts file of
  // its own.
  struct TlsFixture {
    test_support::TempDir                          dir;
    std::shared_ptr<telnetica::config::KnownHosts> hosts =
        std::make_shared<telnetica::config::KnownHosts>(dir /
                                                        "known_hosts.toml");
    TestMud                             mud;
    telnetica::Engine                   engine;
    std::shared_ptr<Recorder>           recorder = std::make_shared<Recorder>();
    std::shared_ptr<telnetica::Session> session =
        engine.createSession(recorder);

    TlsFixture() {
      hosts->load();
    }

    ~TlsFixture() {
      session->disconnect();
      recorder->waitFor([](const Recorder::Seen &s) {
        return !s.states.empty() &&
               s.states.back().first == SessionState::Disconnected;
      });
    }

    void connect(std::uint16_t port = 0) {
      telnetica::ConnectOptions o;
      o.host       = "127.0.0.1";
      o.port       = port ? port : mud.tlsPort();
      o.transport  = telnetica::TransportKind::Tls;
      o.knownHosts = hosts;
      session->connect(o);
    }

    std::size_t count(SessionState state) {
      std::size_t n = 0;
      for (const auto &s : recorder->snapshot().states)
        n += s.first == state;
      return n;
    }
  };

  auto connections(std::size_t n) {
    return [n](const Recorder::Seen &s) {
      std::size_t connected = 0;
      for (const auto &state : s.states)
        connected += state.first == SessionState::Connected;
      return connected == n;
    };
  }

}  // namespace

TEST_CASE(
    "a self-signed certificate is asked about once, then its key is pinned") {
  TlsFixture f;
  f.connect();
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return s.certificates.size() == 1; }));
  const auto  seen = f.recorder->snapshot();
  const auto &c    = seen.certificates[0];
  CHECK(c.host == "127.0.0.1");
  CHECK(c.port == f.mud.tlsPort());
  CHECK(c.fingerprint == f.mud.tlsFingerprint());
  CHECK(c.subject == "Telnetica test MUD");
  CHECK(c.issuer == "Telnetica test MUD");
  CHECK(c.validFrom.size() == 10);
  CHECK(c.validUntil > c.validFrom);
  CHECK(c.problems == std::vector{CertificateProblem::SelfSigned});
  // Waiting: nothing read before the answer.
  CHECK(seen.states.back().first == SessionState::Connecting);
  CHECK(seen.text.empty());

  f.session->trustCertificate(f.recorder->snapshot().certificates.back(), true);
  REQUIRE(f.recorder->waitFor(has("Telnetica test MUD")));
  const auto pin = f.hosts->find("127.0.0.1", f.mud.tlsPort());
  REQUIRE(pin);
  CHECK(pin->fingerprint == f.mud.tlsFingerprint());
  f.session->sendInput("say over TLS");
  CHECK(f.recorder->waitFor(has("You say: over TLS\n")));

  // Pinned: the next connection goes straight in.
  f.connect();
  REQUIRE(f.recorder->waitFor(connections(2)));
  CHECK(f.recorder->snapshot().certificates.size() == 1);
}

TEST_CASE("a certificate not trusted ends the attempt and pins nothing") {
  TlsFixture f;
  f.connect();
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return !s.certificates.empty(); }));
  f.session->trustCertificate(f.recorder->snapshot().certificates.back(),
                              false);
  CHECK(f.recorder->waitFor(
      lastState(SessionState::Disconnected, Failure::CertificateRejected)));
  CHECK_FALSE(f.hosts->find("127.0.0.1", f.mud.tlsPort()));
  CHECK(f.count(SessionState::Connected) == 0);
  // A late answer changes nothing.
  f.session->trustCertificate(f.recorder->snapshot().certificates.back(), true);
  CHECK_FALSE(f.recorder->waitFor(connections(1), 300ms));
}

TEST_CASE("a pinned server with another key is refused without asking") {
  TlsFixture  f;
  std::string other;
  for (int i = 0; i < 32; ++i)
    other += i ? ":00" : "00";
  f.hosts->add(
      {.host = "127.0.0.1", .port = f.mud.tlsPort(), .fingerprint = other});
  f.connect();
  CHECK(f.recorder->waitFor(
      lastState(SessionState::Disconnected, Failure::CertificateChanged)));
  CHECK(f.recorder->snapshot().certificates.empty());
  CHECK(f.hosts->find("127.0.0.1", f.mud.tlsPort())->fingerprint == other);
}

TEST_CASE("TLS to a plain telnet port fails its handshake") {
  TlsFixture f;
  f.connect(f.mud.port());
  CHECK(f.recorder->waitFor(
      lastState(SessionState::Disconnected, Failure::TlsHandshake)));
}

TEST_CASE("over TLS the MTTS bitmask has the TLS bit") {
  TlsFixture f;
  f.connect();
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return !s.certificates.empty(); }));
  f.session->trustCertificate(f.recorder->snapshot().certificates.back(), true);
  REQUIRE(f.recorder->waitFor(has("Telnetica test MUD")));
  f.session->sendInput("telnet-options");
  CHECK(f.recorder->waitFor(
      has("TTYPE: TELNETICA, XTERM-TRUECOLOR, MTTS 2317, MTTS 2317\n")));
  CHECK(f.recorder->waitFor(has("NAWS: ")));
}

#endif

namespace {

  // A session to the test MUD's WebSocket port.
  struct WsFixture {
    test_support::TempDir                          dir;
    std::shared_ptr<telnetica::config::KnownHosts> hosts =
        std::make_shared<telnetica::config::KnownHosts>(dir /
                                                        "known_hosts.toml");
    TestMud                             mud;
    telnetica::Engine                   engine;
    std::shared_ptr<Recorder>           recorder = std::make_shared<Recorder>();
    std::shared_ptr<telnetica::Session> session =
        engine.createSession(recorder);

    WsFixture() {
      hosts->load();
    }

    ~WsFixture() {
      session->disconnect();
      recorder->waitFor([](const Recorder::Seen &s) {
        return !s.states.empty() &&
               s.states.back().first == SessionState::Disconnected;
      });
    }

    void connect(telnetica::TransportKind kind, std::string path = "/",
                 std::uint16_t port = 0, std::string subprotocol = {}) {
      telnetica::ConnectOptions o;
      o.host        = "127.0.0.1";
      o.port        = port ? port : mud.wsPort();
      o.transport   = kind;
      o.path        = std::move(path);
      o.subprotocol = std::move(subprotocol);
      o.knownHosts  = hosts;
      session->connect(o);
    }
  };

}  // namespace

TEST_CASE("over plain WebSocket the session plays as over telnet") {
  WsFixture f;
  f.connect(telnetica::TransportKind::Ws);
  REQUIRE(f.recorder->waitFor(has("Telnetica test MUD")));
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return s.partial.text == "> "; }));
  f.session->sendInput("say over WebSocket");
  CHECK(f.recorder->waitFor(has("You say: over WebSocket\n")));
  // No TLS bit for ws.
  f.session->sendInput("telnet-options");
  CHECK(f.recorder->waitFor(
      has("TTYPE: TELNETICA, XTERM-TRUECOLOR, MTTS 269, MTTS 269\n")));
  CHECK(f.recorder->waitFor(has("NAWS: ")));
  CHECK(f.recorder->snapshot().certificates.empty());
  // The user's goodbye is the close handshake, and an orderly end.
  f.session->disconnect();
  CHECK(f.recorder->waitFor(lastState(SessionState::Disconnected)));
}

TEST_CASE("a WebSocket path and subprotocol reach the server") {
  WsFixture f;
  f.connect(telnetica::TransportKind::Ws, "/ws?client=telnetica", 0, "telnet");
  CHECK(f.recorder->waitFor(has("Telnetica test MUD")));
}

TEST_CASE("the server quitting over WebSocket is an orderly close") {
  WsFixture f;
  f.connect(telnetica::TransportKind::Ws);
  REQUIRE(f.recorder->waitFor(has("Telnetica test MUD")));
  f.session->sendInput("quit");
  CHECK(f.recorder->waitFor(
      lastState(SessionState::Disconnected, Failure::ClosedByServer)));
}

TEST_CASE("WebSocket handshake refusals are told apart") {
  SUBCASE("a path with nothing there") {
    WsFixture f;
    f.connect(telnetica::TransportKind::Ws, "/nothing");
    CHECK(f.recorder->waitFor(
        lastState(SessionState::Disconnected, Failure::WebSocketNotFound)));
  }
  SUBCASE("a path the server forbids") {
    WsFixture f;
    f.connect(telnetica::TransportKind::Ws, "/forbidden");
    CHECK(f.recorder->waitFor(
        lastState(SessionState::Disconnected, Failure::WebSocketForbidden)));
  }
  SUBCASE("a telnet port") {
    WsFixture f;
    f.connect(telnetica::TransportKind::Ws, "/", f.mud.port());
    CHECK(f.recorder->waitFor(
        lastState(SessionState::Disconnected, Failure::NotWebSocket)));
  }
}

#ifdef TELNETICA_TLS

TEST_CASE("over wss the certificate is trusted on first use, as over TLS") {
  WsFixture f;
  f.connect(telnetica::TransportKind::Wss);
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return s.certificates.size() == 1; }));
  const auto  seen = f.recorder->snapshot();
  const auto &c    = seen.certificates[0];
  CHECK(c.port == f.mud.wsPort());
  CHECK(c.fingerprint == f.mud.tlsFingerprint());
  CHECK(c.problems == std::vector{CertificateProblem::SelfSigned});
  CHECK(seen.states.back().first == SessionState::Connecting);
  CHECK(seen.text.empty());

  f.session->trustCertificate(f.recorder->snapshot().certificates.back(), true);
  REQUIRE(f.recorder->waitFor(has("Telnetica test MUD")));
  REQUIRE(f.hosts->find("127.0.0.1", f.mud.wsPort()));
  f.session->sendInput("telnet-options");
  CHECK(f.recorder->waitFor(
      has("TTYPE: TELNETICA, XTERM-TRUECOLOR, MTTS 2317, MTTS 2317\n")));

  // Pinned: the next connection goes straight in.
  f.connect(telnetica::TransportKind::Wss);
  REQUIRE(f.recorder->waitFor(connections(2)));
  CHECK(f.recorder->snapshot().certificates.size() == 1);
}

TEST_CASE("wss refused by the user, or to a telnet port, does not connect") {
  SUBCASE("not trusted") {
    WsFixture f;
    f.connect(telnetica::TransportKind::Wss);
    REQUIRE(f.recorder->waitFor(
        [](const auto &s) { return !s.certificates.empty(); }));
    f.session->trustCertificate(f.recorder->snapshot().certificates.back(),
                                false);
    CHECK(f.recorder->waitFor(
        lastState(SessionState::Disconnected, Failure::CertificateRejected)));
    CHECK_FALSE(f.hosts->find("127.0.0.1", f.mud.wsPort()));
  }
  SUBCASE("a telnet port") {
    WsFixture f;
    f.connect(telnetica::TransportKind::Wss, "/", f.mud.port());
    CHECK(f.recorder->waitFor(
        lastState(SessionState::Disconnected, Failure::TlsHandshake)));
  }
}

TEST_CASE("over wss nothing is sent before the certificate is trusted") {
  // The server answers the upgrade request to /forbidden with 403: a
  // request sent before the trust decision would end the attempt that way.
  SUBCASE("a new certificate is asked about before the upgrade") {
    WsFixture f;
    f.connect(telnetica::TransportKind::Wss, "/forbidden?secret=1");
    REQUIRE(f.recorder->waitFor(
        [](const auto &s) { return !s.certificates.empty(); }, 2s));
    CHECK_FALSE(f.recorder->waitFor(
        lastState(SessionState::Disconnected, Failure::WebSocketForbidden),
        300ms));
    f.session->trustCertificate(f.recorder->snapshot().certificates.back(),
                                true);
    CHECK(f.recorder->waitFor(
        lastState(SessionState::Disconnected, Failure::WebSocketForbidden)));
  }
  SUBCASE("a changed key is refused before the upgrade") {
    WsFixture   f;
    std::string other;
    for (int i = 0; i < 32; ++i)
      other += i ? ":00" : "00";
    f.hosts->add(
        {.host = "127.0.0.1", .port = f.mud.wsPort(), .fingerprint = other});
    f.connect(telnetica::TransportKind::Wss, "/forbidden?secret=1");
    CHECK(f.recorder->waitFor(
        lastState(SessionState::Disconnected, Failure::CertificateChanged)));
  }
}

TEST_CASE("a late trust answer never trusts another connection's certificate") {
  WsFixture f;
  // Asked about the TLS port's certificate...
  telnetica::ConnectOptions o;
  o.host       = "127.0.0.1";
  o.port       = f.mud.tlsPort();
  o.transport  = telnetica::TransportKind::Tls;
  o.knownHosts = f.hosts;
  f.session->connect(o);
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return s.certificates.size() == 1; }));
  const auto first = f.recorder->snapshot().certificates[0];
  // ...then another connection is asked for before the answer.
  f.connect(telnetica::TransportKind::Wss);
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return s.certificates.size() == 2; }));
  const auto second = f.recorder->snapshot().certificates[1];
  REQUIRE(second.port == f.mud.wsPort());

  // The answer about the first one is not taken for the second.
  f.session->trustCertificate(first, true);
  CHECK_FALSE(f.recorder->waitFor(has("Telnetica test MUD"), 300ms));
  CHECK_FALSE(f.hosts->find("127.0.0.1", f.mud.wsPort()));
  CHECK_FALSE(f.hosts->find("127.0.0.1", f.mud.tlsPort()));

  f.session->trustCertificate(second, true);
  CHECK(f.recorder->waitFor(has("Telnetica test MUD")));
  CHECK(f.hosts->find("127.0.0.1", f.mud.wsPort()));
}

#endif

namespace {

  // A session connected to one of the test MUD's login ports, logging in as
  // `name` with `password`.
  struct LoginFixture {
    TestMud                             mud;
    telnetica::Engine                   engine;
    std::shared_ptr<Recorder>           recorder = std::make_shared<Recorder>();
    std::shared_ptr<telnetica::Session> session =
        engine.createSession(recorder);

    LoginFixture(bool echoOff, std::string name, std::string password) {
      telnetica::ConnectOptions o;
      o.host  = "127.0.0.1";
      o.port  = echoOff ? mud.loginPort() : mud.plainLoginPort();
      o.login = telnetica::LoginDetails{std::move(name), std::move(password)};
      session->connect(o);
    }

    ~LoginFixture() {
      session->disconnect();
      recorder->waitFor([](const Recorder::Seen &s) {
        return !s.states.empty() &&
               s.states.back().first == SessionState::Disconnected;
      });
    }
  };

}  // namespace

TEST_CASE("auto-login sends the name, then the password once the echo is off") {
  LoginFixture f(true, "Zoe", "s3cret;x");
  REQUIRE(f.recorder->waitFor(
      has("Welcome, Zoe. Your password has 8 characters.\n")));
  CHECK(f.recorder->waitFor(
      [](const auto &s) { return s.partial.text == "> "; }));
  const auto seen = f.recorder->snapshot();
  CHECK(contains(seen.text, "By what name are you known? Zoe\n"));
  CHECK_FALSE(contains(seen.text, "s3cret"));
  CHECK_FALSE(contains(seen.text, telnetica::kMaskedEcho));  // echo was off
  CHECK(seen.echoes == std::vector<bool>{true, false});
}

TEST_CASE(
    "auto-login sends the password at a password prompt with the echo on") {
  LoginFixture f(false, "Zoe", "hunter2");
  REQUIRE(f.recorder->waitFor(
      has("Welcome, Zoe. Your password has 7 characters.\n")));
  const auto seen = f.recorder->snapshot();
  CHECK(contains(seen.text,
                 "Password: " + std::string(telnetica::kMaskedEcho) + "\n"));
  CHECK_FALSE(contains(seen.text, "hunter2"));
  // Sent before the prompt could hide the input line.
  CHECK(seen.echoes.empty());
}

TEST_CASE("a second name prompt stops auto-login") {
  LoginFixture f(true, "nobody", "pw");
  REQUIRE(f.recorder->waitFor(has("There is no one by that name.\n")));
  // The name asked again is left to the user: nothing more is sent.
  REQUIRE(f.recorder->waitFor([](const auto &s) {
    return s.partial.text == "By what name are you known? ";
  }));
  std::this_thread::sleep_for(telnetica::kPromptDelay + 300ms);
  const auto seen = f.recorder->snapshot();
  CHECK(seen.partial.text == "By what name are you known? ");
  CHECK_FALSE(contains(seen.text, "nobody\nThere is no one by that name.\n"
                                  "By what name are you known? nobody"));
  f.session->sendInput("Ana");
  f.session->sendInput("pw", telnetica::InputKind::Password);
  CHECK(f.recorder->waitFor(has("Welcome, Ana.")));
}

TEST_CASE("without a password auto-login sends only the name") {
  LoginFixture f(false, "Zoe", "");
  REQUIRE(f.recorder->waitFor(has("By what name are you known? Zoe\n")));
  // The password prompt, echo on: the input line is asked to hide.
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return !s.echoes.empty() && s.echoes.back(); }));
  CHECK(f.recorder->snapshot().partial.text == "Password: ");
  f.session->sendInput("typed", telnetica::InputKind::Password);
  CHECK(f.recorder->waitFor(has("Your password has 5 characters.")));
  CHECK(f.recorder->waitFor(
      [](const auto &s) { return !s.echoes.empty() && !s.echoes.back(); }));
}

TEST_CASE(
    "a password prompt with the echo on hides the next line, shown masked") {
  Fixture f;
  f.session->sendInput("password-plain");
  REQUIRE(f.recorder->waitFor(
      [](const auto &s) { return !s.echoes.empty() && s.echoes.back(); }));
  f.session->sendInput("hunter2", telnetica::InputKind::Password);
  CHECK(f.recorder->waitFor(has("Password accepted (7 characters).")));
  const auto seen = f.recorder->snapshot();
  CHECK(contains(seen.text,
                 "Password: " + std::string(telnetica::kMaskedEcho) + "\n"));
  CHECK_FALSE(contains(seen.text, "hunter2"));
  CHECK(seen.echoes == std::vector<bool>{true, false});
}
