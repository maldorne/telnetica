#include "testmud/connection.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <boost/asio/redirect_error.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/write.hpp>

#include "core/encoding/encoding.hpp"
#include "core/net/compression.hpp"
#include "telnet/parser.hpp"
#include "telnet/payloads.hpp"

namespace testmud {

  namespace asio = boost::asio;
  using asio::ip::tcp;
  using asio::use_awaitable;
  using namespace std::chrono_literals;
  namespace cmd = telnet::cmd;
  namespace opt = telnet::opt;

  namespace {

    constexpr std::string_view menu =
        "Telnetica test MUD\n"
        "Scenarios: ansi, room, echo, prompt, flood [lines], disconnect,\n"
        "           telnet, telnet-options [charsets], encodings [id],\n"
        "           compress [split|broken], compress-input, password-plain,\n"
        "           say <text>, help, quit\n";

    // One line per script the single-byte encodings cover; each encoding
    // shows its own lines and '?' for the rest.
    constexpr std::string_view samples[] = {
        "English: The quick brown fox jumps over the lazy dog.",
        "Español: ¿Dónde está el pingüino? Ñandú, acción, corazón.",
        "Français: Où est l'hôtel ? Ça coûte très cher.",
        "Deutsch: Größe, übermäßig, Fußgänger.",
        "Polski: Zażółć gęślą jaźń.",
        "Русский: Съешь же ещё этих мягких французских булок.",
        "Ελληνικά: Ξεσκεπάζω την ψυχοφθόρα βδελυγμία.",
        "Türkçe: Pijamalı hasta yağız şoföre çabucak güvendi.",
        "中文: 我能吞下玻璃而不傷身體。",
        "日本語: いろはにほへと ちりぬるを わかよたれそ",
        "한국어: 다람쥐 헌 쳇바퀴에 타고파.",
        "Box drawing: ┌──┐ │░▒▓│ └──┘",
    };

    telnet::Policy serverPolicy() {
      telnet::Policy p;
      p.allow(telnet::Side::Local, opt::Echo)
          .allow(telnet::Side::Local, opt::SuppressGoAhead);
      return p;
    }

    // The client's input after its MCCP3 start is compressed: the parser
    // stops there so it can be inflated first.
    telnet::Parser serverParser() {
      telnet::Parser parser(serverPolicy());
      parser.stopAfter(opt::Mccp3);
      return parser;
    }

    // Text as a telnet server must send it: "\n" as CR LF, IAC doubled.
    std::string wire(std::string_view text) {
      std::string out;
      for (const char c : text) {
        if (c == '\n') {
          out += "\r\n";
        } else {
          out.push_back(c);
          if (static_cast<unsigned char>(c) == cmd::Iac)
            out.push_back(c);
        }
      }
      return out;
    }

    std::size_t characters(std::string_view utf8) {
      std::size_t n = 0;
      for (const char c : utf8)
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80)
          ++n;
      return n;
    }

    class Connection {
    public:
      explicit Connection(std::unique_ptr<Stream> stream)
          : stream_(std::move(stream)), telnet_(serverParser()) {}

      asio::awaitable<void> run(Greeting greeting);

    private:
      asio::awaitable<void> send(std::string_view text);
      asio::awaitable<void> sendRaw(std::string bytes);
      asio::awaitable<void> prompt();
      asio::awaitable<void> pause(std::chrono::milliseconds duration);
      asio::awaitable<std::optional<std::string>> readLine();
      asio::awaitable<void> absorb(std::string_view bytes);
      std::size_t           parse(std::string_view bytes, std::string &reply);
      asio::awaitable<void> drain();
      asio::awaitable<bool> waitUntil(const std::function<bool()> &done);

      asio::awaitable<void> ansi();
      asio::awaitable<void> room();
      asio::awaitable<void> echo();
      asio::awaitable<bool> login(bool hideEcho);
      asio::awaitable<void> plainPassword();
      asio::awaitable<void> prompts();
      asio::awaitable<void> flood(std::size_t lines);
      asio::awaitable<void> cut();
      asio::awaitable<void> negotiation();
      asio::awaitable<void> telnetOptions(std::string_view charsets);
      asio::awaitable<void> encodings(std::string_view id);
      asio::awaitable<void> compress(std::string_view argument);
      asio::awaitable<void> compressInput();
      asio::awaitable<std::optional<std::string>> answer(std::uint8_t option,
                                                         std::string  bytes);

      std::unique_ptr<Stream> stream_;
      telnet::Parser          telnet_;
      std::string    input_;
      // Subnegotiations from the client not yet looked at, NAWS aside.
      std::vector<telnet::SubnegotiationEvent> answers_;
      std::optional<telnet::WindowSize>        size_;
      std::size_t                              sizeReports_ = 0;
      // MCCP3: what the client sends is inflated while it is set.
      std::unique_ptr<telnetica::net::Inflater> inflater_;
      bool                                      broken_ = false;
    };

    asio::awaitable<void> Connection::run(Greeting greeting) {
      if (greeting != Greeting::Menu &&
          !co_await login(greeting == Greeting::Login))
        co_return;
      co_await send(menu);
      co_await prompt();
      while (auto line = co_await readLine()) {
        const std::string_view text     = *line;
        const auto             space    = text.find(' ');
        const std::string_view command  = text.substr(0, space);
        const std::string_view argument =
            space == std::string_view::npos ? std::string_view{}
                                            : text.substr(space + 1);
        if (command == "quit") {
          co_await send("Bye.\n");
          co_return;
        }
        if (command == "disconnect") {
          co_await cut();
          co_return;
        }
        if (command.empty()) {
          // a blank line just gets a new prompt
        } else if (command == "help") {
          co_await send(menu);
        } else if (command == "ansi") {
          co_await ansi();
        } else if (command == "room") {
          co_await room();
        } else if (command == "echo") {
          co_await echo();
        } else if (command == "password-plain") {
          co_await plainPassword();
        } else if (command == "prompt") {
          co_await prompts();
        } else if (command == "flood") {
          std::size_t lines = 20000;
          if (!argument.empty())
            std::from_chars(argument.data(), argument.data() + argument.size(),
                            lines);
          co_await flood(std::min<std::size_t>(lines, 1000000));
        } else if (command == "telnet") {
          co_await negotiation();
        } else if (command == "telnet-options") {
          co_await telnetOptions(argument);
        } else if (command == "say") {
          co_await send("You say: " + std::string(argument) + "\n");
        } else if (command == "encodings") {
          co_await encodings(argument);
        } else if (command == "compress") {
          co_await compress(argument);
        } else if (command == "compress-input") {
          co_await compressInput();
        } else {
          co_await send("Unknown command. Type help for the list of "
                        "scenarios.\n");
        }
        co_await prompt();
      }
    }

    asio::awaitable<void> Connection::send(std::string_view text) {
      co_await sendRaw(wire(text));
    }

    asio::awaitable<void> Connection::sendRaw(std::string bytes) {
      co_await stream_->write(asio::buffer(bytes));
    }

    asio::awaitable<void> Connection::prompt() {
      std::string bytes = wire("> ");
      telnet::Parser::commandBytes(cmd::Ga, bytes);
      co_await sendRaw(std::move(bytes));
    }

    asio::awaitable<void>
    Connection::pause(std::chrono::milliseconds duration) {
      asio::steady_timer timer(co_await asio::this_coro::executor, duration);
      co_await timer.async_wait(use_awaitable);
    }

    asio::awaitable<std::optional<std::string>> Connection::readLine() {
      std::array<char, 4096> buffer;
      for (;;) {
        if (const auto nl = input_.find('\n'); nl != std::string::npos) {
          std::string line = input_.substr(0, nl);
          input_.erase(0, nl + 1);
          if (!line.empty() && line.back() == '\r')
            line.pop_back();
          co_return line;
        }
        boost::system::error_code ec;
        const std::size_t         n =
            co_await stream_->readSome(asio::buffer(buffer), ec);
        if (ec)
          co_return std::nullopt;
        co_await absorb({buffer.data(), n});
        if (broken_)
          co_return std::nullopt;
      }
    }

    asio::awaitable<void> Connection::absorb(std::string_view bytes) {
      std::string reply;
      while (!bytes.empty() && !broken_) {
        if (!inflater_) {
          bytes.remove_prefix(parse(bytes, reply));
          continue;
        }
        std::string plain;
        const auto  result = inflater_->inflate(bytes, plain);
        bytes.remove_prefix(result.consumed);
        for (std::string_view rest = plain; !rest.empty();)
          rest.remove_prefix(parse(rest, reply));
        if (result.status == telnetica::net::Inflater::Status::Error) {
          broken_ = true;  // the client's stream is corrupted: hang up
          boost::system::error_code ec;
          stream_->socket().close(ec);
          co_return;
        }
        if (result.status == telnetica::net::Inflater::Status::End)
          inflater_.reset();
        else if (result.consumed == 0)
          break;
      }
      if (!reply.empty())
        co_await sendRaw(std::move(reply));
    }

    std::size_t Connection::parse(std::string_view bytes, std::string &reply) {
      std::vector<telnet::Event> events;
      const auto                 used = telnet_.feed(bytes, events, reply);
      for (const auto &e : events) {
        if (const auto *data = std::get_if<telnet::DataEvent>(&e)) {
          input_ += data->bytes;
        } else if (const auto *sub =
                       std::get_if<telnet::SubnegotiationEvent>(&e)) {
          if (sub->option == opt::WindowSize) {
            if (const auto size = telnet::parseNaws(sub->data)) {
              size_ = size;
              ++sizeReports_;
            }
          } else if (sub->option == opt::Mccp3) {
            if (telnet_.enabled(telnet::Side::Local, opt::Mccp3) && !inflater_)
              inflater_ = std::make_unique<telnetica::net::Inflater>();
          } else {
            answers_.push_back(*sub);
          }
        }
      }
      return used;
    }

    // Reads whatever the client has already sent, without waiting for more.
    asio::awaitable<void> Connection::drain() {
      std::array<char, 4096>    buffer;
      boost::system::error_code ec;
      while (stream_->available() > 0) {
        const std::size_t n =
            co_await stream_->readSome(asio::buffer(buffer), ec);
        if (ec)
          co_return;
        co_await absorb({buffer.data(), n});
      }
    }

    // A moment of play in the eight basic colours, bright and bold, as MUDs
    // mostly colour their text: what a theme is judged by.
    asio::awaitable<void> Connection::room() {
      co_await send(
          "\x1b[1;33mThe Lantern Room\x1b[0m\n"
          "Brass lanterns hang from the beams of this low room, and the air smells\n"
          "of lamp oil. A narrow stair climbs into the dark.\n"
          "\x1b[32m[ Exits: north up ]\x1b[0m\n"
          "\x1b[36mA tinker\x1b[0m sorts gears on a workbench.\n"
          "\x1b[33mA dented lantern\x1b[0m lies here.\n"
          "\n"
          "\x1b[35mMira tells you, 'Meet me at the bridge.'\x1b[0m\n"
          "\x1b[1;34m[Guild]\x1b[0;34m Oren: anyone selling rope?\x1b[0m\n"
          "You hit the \x1b[1;31mcellar rat\x1b[0m. \x1b[31mThe cellar rat bites you.\x1b[0m\n"
          "\x1b[1mThe cellar rat is dead!\x1b[0m\n"
          "\x1b[32m<\x1b[1m42\x1b[0;32mhp \x1b[1m30\x1b[0;32mm \x1b[1m90\x1b[0;32mmv>\x1b[0m\n");
    }

    asio::awaitable<void> Connection::ansi() {
      static constexpr std::string_view names[] = {
          "black", "red", "green", "yellow", "blue", "magenta", "cyan", "white"};
      std::string s = "16 colours\n";
      for (int i = 0; i < 8; ++i)
        s += std::format("\x1b[{}m{:<9}\x1b[0m", 30 + i, names[i]);
      s += "\n";
      for (int i = 0; i < 8; ++i)
        s += std::format("\x1b[{}m{:<9}\x1b[0m", 90 + i, names[i]);
      s += "\n";
      for (int i = 0; i < 8; ++i)
        s += std::format("\x1b[{}m  \x1b[{}m  \x1b[0m ", 40 + i, 100 + i);
      s += "\n\n256 colours\n";
      for (int row = 0; row < 16; ++row) {
        for (int col = 0; col < 16; ++col)
          s += std::format("\x1b[48;5;{}m  ", row * 16 + col);
        s += "\x1b[0m\n";
      }
      s += "\nTruecolour\n";
      for (int i = 0; i < 64; ++i)
        s += std::format("\x1b[48;2;{};{};{}m ", i * 4, 64 + i * 2, 255 - i * 4);
      s += "\x1b[0m\n\x1b[38:2::255:128:0mcolon form, orange\x1b[0m\n";
      s += "\nAttributes\n"
           "\x1b[1mbold\x1b[0m \x1b[2mdim\x1b[0m \x1b[3mitalic\x1b[0m "
           "\x1b[4munderline\x1b[0m \x1b[5mblink\x1b[0m "
           "\x1b[7mreverse\x1b[0m \x1b[8mconceal\x1b[0m "
           "\x1b[9mstrike\x1b[0m\n";
      s += "\nInvisible sequences follow:\x1b[2J\x1b[?25l\x1b]0;title\x07"
           " done\n";
      co_await send(s);
    }

    asio::awaitable<void> Connection::echo() {
      co_await send("Password: ");
      std::string will;
      telnet_.enable(telnet::Side::Local, opt::Echo, will);
      co_await sendRaw(std::move(will));
      const auto  line = co_await readLine();
      std::string wont;
      telnet_.disable(telnet::Side::Local, opt::Echo, wont);
      if (!line)
        co_return;
      co_await sendRaw(std::move(wont));
      co_await send(std::format("\nPassword accepted ({} characters).\n",
                                characters(*line)));
    }

    // A login as MUDs ask for one: the name at a prompt with no GA after it
    // (a partial line), "nobody" or a blank line asking again; then the
    // password, with the echo turned off and a GA (`hideEcho`) or with the
    // echo left on and no GA. Any password is accepted. False when the
    // client left.
    asio::awaitable<bool> Connection::login(bool hideEcho) {
      co_await send("Welcome to the Telnetica test MUD.\n");
      std::string name;
      for (;;) {
        co_await send("By what name are you known? ");
        const auto line = co_await readLine();
        if (!line)
          co_return false;
        name = *line;
        if (name == "nobody") {
          co_await send("There is no one by that name.\n");
          continue;
        }
        if (!name.empty())
          break;
      }
      std::string bytes = wire("Password: ");
      if (hideEcho) {
        telnet_.enable(telnet::Side::Local, opt::Echo, bytes);
        telnet::Parser::commandBytes(cmd::Ga, bytes);
      }
      co_await sendRaw(std::move(bytes));
      const auto password = co_await readLine();
      if (!password)
        co_return false;
      if (hideEcho) {
        // The client did not echo the end of the line either.
        std::string wont;
        telnet_.disable(telnet::Side::Local, opt::Echo, wont);
        co_await sendRaw(std::move(wont));
        co_await send("\n");
      }
      co_await send(std::format("Welcome, {}. Your password has {} "
                                "characters.\n",
                                name, characters(*password)));
      co_return true;
    }

    // A password asked for with the echo left on, as some MUDs do: the
    // client should hide the line typed next all the same.
    asio::awaitable<void> Connection::plainPassword() {
      std::string bytes = wire("Password: ");
      telnet::Parser::commandBytes(cmd::Ga, bytes);
      co_await sendRaw(std::move(bytes));
      if (const auto line = co_await readLine())
        co_await send(std::format("Password accepted ({} characters).\n",
                                  characters(*line)));
    }

    asio::awaitable<void> Connection::prompts() {
      std::string ga = wire("HP 100> ");
      telnet::Parser::commandBytes(cmd::Ga, ga);
      co_await sendRaw(std::move(ga));
      co_await pause(300ms);
      std::string eor = wire("Mana 50> ");
      telnet::Parser::commandBytes(cmd::Eor, eor);
      co_await sendRaw(std::move(eor));
      co_await pause(300ms);
    }

    asio::awaitable<void> Connection::flood(std::size_t lines) {
      std::string chunk;
      for (std::size_t i = 1; i <= lines; ++i) {
        chunk += std::format("Line {:06} The quick brown fox jumps over the "
                             "lazy dog. \x1b[3{}mcolour\x1b[0m\n",
                             i, 1 + i % 7);
        if (i % 1000 == 0 || i == lines) {
          co_await send(chunk);
          chunk.clear();
        }
      }
    }

    asio::awaitable<void> Connection::cut() {
      std::string s;
      for (int i = 1; i <= 5; ++i)
        s += std::format("Line {} before the cut.\n", i);
      s += "This sentence is cut in the mid";
      co_await send(s);
      boost::system::error_code ec;
      stream_->socket().shutdown(tcp::socket::shutdown_both, ec);
      stream_->socket().close(ec);
    }

    asio::awaitable<void> Connection::negotiation() {
      using telnet::Side;
      std::string b = wire("Telnet scenario: unusual negotiation follows.\n");
      telnet_.enable(Side::Remote, opt::TerminalType, b);
      telnet_.enable(Side::Local, opt::Gmcp, b);
      telnet_.enable(Side::Remote, opt::WindowSize, b);
      telnet::Parser::commandBytes(cmd::Nop, b);
      telnet::Parser::subnegotiationBytes(opt::Gmcp, "Core.Hello {}", b);
      // A subnegotiation the server never finishes: a command cuts it.
      b.push_back(static_cast<char>(cmd::Iac));
      b.push_back(static_cast<char>(cmd::Sb));
      b.push_back(static_cast<char>(opt::TerminalType));
      b += "unterminated";
      telnet::Parser::commandBytes(cmd::Nop, b);
      b += wire("Text after the malformed subnegotiation.\n");
      // IAC followed by a byte that is no command.
      b.push_back(static_cast<char>(cmd::Iac));
      b.push_back(static_cast<char>(100));
      b += wire("Text after an unknown command.\n");
      co_await sendRaw(std::move(b));

      co_await pause(500ms);
      co_await drain();
      auto state = [this](Side side, std::uint8_t option) {
        return telnet_.enabled(side, option) ? "accepted" : "refused";
      };
      co_await send(std::format(
          "Client answers: TTYPE {}, GMCP {}, NAWS {}.\n",
          state(Side::Remote, opt::TerminalType), state(Side::Local, opt::Gmcp),
          state(Side::Remote, opt::WindowSize)));
    }

    // Reads what the client sends until `done`, for up to a second.
    asio::awaitable<bool>
    Connection::waitUntil(const std::function<bool()> &done) {
      for (int i = 0; i < 50 && !broken_; ++i) {
        co_await drain();
        if (done())
          co_return true;
        co_await pause(20ms);
      }
      co_return done();
    }

    // Sends `bytes` and waits up to a second for the client's subnegotiation
    // for `option`; its payload, or nothing when none came.
    asio::awaitable<std::optional<std::string>>
    Connection::answer(std::uint8_t option, std::string bytes) {
      answers_.clear();
      co_await sendRaw(std::move(bytes));
      for (int i = 0; i < 50; ++i) {
        co_await drain();
        for (const auto &a : answers_)
          if (a.option == option)
            co_return a.data;
        co_await pause(20ms);
      }
      co_return std::nullopt;
    }

    // Asks for the options Telnetica supports and reports what came back.
    // `charsets`: the names offered in the CHARSET request, separated by
    // spaces (UTF-8 when none).
    asio::awaitable<void> Connection::telnetOptions(std::string_view charsets) {
      using telnet::Side;
      std::string b;
      telnet_.enable(Side::Remote, opt::WindowSize, b);
      telnet_.enable(Side::Remote, opt::TerminalType, b);
      telnet_.enable(Side::Remote, opt::Charset, b);
      telnet_.enable(Side::Local, opt::EndOfRecord, b);
      co_await sendRaw(std::move(b));
      co_await pause(300ms);
      co_await drain();

      std::string report;
      if (!telnet_.enabled(Side::Remote, opt::WindowSize))
        report += "NAWS: refused\n";
      else if (!size_)
        report += "NAWS: accepted, no size received\n";
      else
        report += std::format("NAWS: {}x{}, {} report{}\n", size_->width,
                              size_->height, sizeReports_,
                              sizeReports_ == 1 ? "" : "s");

      if (telnet_.enabled(Side::Remote, opt::TerminalType)) {
        std::string names;
        for (int i = 0; i < 4; ++i) {
          std::string send;
          telnet::Parser::subnegotiationBytes(
              opt::TerminalType, std::string(1, char(telnet::ttype::Send)),
              send);
          const auto reply =
              co_await answer(opt::TerminalType, std::move(send));
          const auto name =
              reply ? telnet::parseTerminalTypeIs(*reply) : std::nullopt;
          names += (i == 0 ? "" : ", ") + name.value_or("(no answer)");
        }
        report += "TTYPE: " + names + "\n";
      } else {
        report += "TTYPE: refused\n";
      }

      const telnetica::encoding::EncodingInfo *chosen = nullptr;
      if (telnet_.enabled(Side::Remote, opt::Charset)) {
        std::vector<std::string> offered;
        for (std::string_view rest = charsets; !rest.empty();) {
          const auto space = rest.find(' ');
          if (const auto name = rest.substr(0, space); !name.empty())
            offered.emplace_back(name);
          rest = space == std::string_view::npos ? std::string_view{}
                                                 : rest.substr(space + 1);
        }
        if (offered.empty())
          offered.emplace_back("UTF-8");
        std::string request;
        telnet::Parser::subnegotiationBytes(
            opt::Charset, telnet::charsetRequest(offered), request);
        const auto reply = co_await answer(opt::Charset, std::move(request));
        const auto parsed =
            reply ? telnet::parseCharsetReply(*reply) : std::nullopt;
        if (!parsed) {
          report += "CHARSET: no answer\n";
        } else if (!parsed->accepted) {
          report += "CHARSET: rejected\n";
        } else {
          report += "CHARSET: accepted " + parsed->charset + "\n";
          chosen = telnetica::encoding::findEncoding(parsed->charset);
        }
      } else {
        report += "CHARSET: refused\n";
      }

      report += std::format("EOR: {}\n",
                            telnet_.enabled(Side::Local, opt::EndOfRecord)
                                ? "accepted"
                                : "refused");
      co_await send(report);
      if (chosen)
        co_await encodings(chosen->id);
    }

    // MCCP2: compression on, a page of text, the end of the stream and plain
    // text again. The start, the compressed page, the end and the plain
    // text go in one write, so the client must split one read three ways.
    // `split`: the same bytes, a few at a time, so they arrive in many
    // reads. `broken`: what follows the start is no zlib stream at all.
    asio::awaitable<void> Connection::compress(std::string_view argument) {
      using telnet::Side;
      if (!telnet_.enabled(Side::Local, opt::Mccp2)) {
        std::string will;
        telnet_.enable(Side::Local, opt::Mccp2, will);
        co_await sendRaw(std::move(will));
        co_await waitUntil(
            [this] { return telnet_.enabled(Side::Local, opt::Mccp2); });
      }
      if (!telnet_.enabled(Side::Local, opt::Mccp2)) {
        co_await send("MCCP2: refused\n");
        co_return;
      }
      std::string bytes;
      telnet::Parser::subnegotiationBytes(opt::Mccp2, {}, bytes);
      if (argument == "broken") {
        bytes += "This is no zlib stream.";
        co_await sendRaw(std::move(bytes));
        co_return;
      }
      std::string page = "Compression on (MCCP2).\n";
      for (int i = 1; i <= 40; ++i)
        page += std::format("Compressed line {:02}: \x1b[3{}mThe quick brown "
                            "fox jumps over the lazy dog.\x1b[0m\n",
                            i, 1 + i % 7);
      telnetica::net::Deflater deflater;
      deflater.deflate(wire(page), bytes);
      deflater.finish(bytes);
      bytes += wire(std::format("Compression off: this line came plain. The "
                                "page took {} bytes for {}.\n",
                                deflater.totalOut(), deflater.totalIn()));
      if (argument != "split") {
        co_await sendRaw(std::move(bytes));
        co_return;
      }
      boost::system::error_code ec;
      stream_->socket().set_option(tcp::no_delay(true), ec);
      for (std::size_t at = 0; at < bytes.size(); at += 3) {
        co_await sendRaw(bytes.substr(at, 3));
        co_await pause(2ms);
      }
      stream_->socket().set_option(tcp::no_delay(false), ec);
    }

    // MCCP3: the client compresses what it sends from now on, for the rest
    // of the connection; one line read through it is echoed back.
    asio::awaitable<void> Connection::compressInput() {
      using telnet::Side;
      if (!telnet_.enabled(Side::Local, opt::Mccp3)) {
        std::string will;
        telnet_.enable(Side::Local, opt::Mccp3, will);
        co_await sendRaw(std::move(will));
        co_await waitUntil([this] { return inflater_ != nullptr; });
      }
      if (!telnet_.enabled(Side::Local, opt::Mccp3)) {
        co_await send("MCCP3: refused\n");
        co_return;
      }
      if (!inflater_) {
        co_await send("MCCP3: accepted, but no compressed stream started\n");
        co_return;
      }
      co_await send("Your input is compressed (MCCP3). Type a line: ");
      const auto line = co_await readLine();
      if (!line || !inflater_)
        co_return;
      co_await send(std::format("You sent: {}\nYour input so far: {} bytes "
                                "compressed, {} plain.\n",
                                *line, inflater_->totalIn(),
                                inflater_->totalOut()));
    }

    asio::awaitable<void> Connection::encodings(std::string_view id) {
      namespace enc = telnetica::encoding;
      if (id.empty()) {
        std::string s = "Encodings:";
        for (const auto &info : enc::encodings()) {
          s += ' ';
          s += info.id;
        }
        s += "\nSet the client to one of them, then type: encodings <id>\n";
        co_await send(s);
        co_return;
      }
      const auto *info = enc::findEncoding(id);
      if (!info) {
        co_await send("Unknown encoding. Type encodings for the list.\n");
        co_return;
      }
      std::string text = std::format("Sample in {}:\n", info->id);
      for (const auto sample : samples) {
        text += sample;
        text += '\n';
      }
      std::string bytes;
      enc::makeEncoder(*info)->encode(text, bytes);
      co_await send(bytes);
    }

  }  // namespace

  asio::awaitable<void> runConnection(std::unique_ptr<Stream> stream,
                                      Greeting                greeting) {
    Connection connection(std::move(stream));
    co_await connection.run(greeting);
  }

}  // namespace testmud
