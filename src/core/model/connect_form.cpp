#include "core/model/connect_form.hpp"

#include <string_view>

#include "core/encoding/encoding.hpp"
#include "core/text/fold.hpp"

namespace telnetica {

  namespace {

    // The port as a number, `empty` when empty, or -1 when it is not
    // written as plain digits. The range is checked by config::checkAddress.
    std::int64_t parsePort(std::string_view text, std::uint16_t empty) {
      text = trimAscii(text);
      if (text.empty())
        return empty;
      if (text.size() > 5)
        return -1;
      std::int64_t value = 0;
      for (const char c : text) {
        if (c < '0' || c > '9')
          return -1;
        value = value * 10 + (c - '0');
      }
      return value;
    }

    std::string canonicalEncoding(std::string_view name) {
      const auto *info = encoding::findEncoding(name);
      return std::string(info ? info->id : std::string_view("utf-8"));
    }

  }  // namespace

  std::uint16_t defaultPort(TransportKind transport) {
    return transport == TransportKind::Tls ? kDefaultTlsPort : kDefaultPort;
  }

  std::string portAfterSwitch(std::string_view port, TransportKind from,
                              TransportKind to) {
    struct Pair {
      std::string_view telnet, tls;
    };
    static constexpr Pair  kUsual[] = {{"23", "992"}, {"4000", "4443"}};
    const std::string_view typed    = trimAscii(port);
    if (from != to)
      for (const auto &p : kUsual) {
        const auto mine   = from == TransportKind::Tls ? p.tls : p.telnet;
        const auto theirs = to == TransportKind::Tls ? p.tls : p.telnet;
        if (typed == mine)
          return std::string(theirs);
      }
    return std::string(port);
  }

  std::expected<ConnectOptions, FormError> connectOptionsFrom(const FormFields &f) {
    const std::string_view host = trimAscii(f.host);
    const std::int64_t     port = parsePort(f.port, defaultPort(f.transport));
    if (const auto ok = config::checkAddress(host, port); !ok) {
      switch (ok.error()) {
      case config::MudError::MissingHost:
        return std::unexpected(FormError::MissingHost);
      case config::MudError::BadHost:
        return std::unexpected(FormError::BadHost);
      case config::MudError::BadPort:
      case config::MudError::EmptyName:
      case config::MudError::DuplicateName:
      case config::MudError::NotFound:
      case config::MudError::WriteFailed:
        return std::unexpected(FormError::BadPort);
      }
    }
    ConnectOptions o;
    o.host     = std::string(host);
    o.port      = static_cast<std::uint16_t>(port);
    o.encoding  = canonicalEncoding(f.encoding);
    o.transport = f.transport;
    return o;
  }

  std::expected<config::Mud, FormError> mudFrom(const FormFields &f) {
    const auto options = connectOptionsFrom(f);
    if (!options)
      return std::unexpected(options.error());
    const std::string_view name = trimAscii(f.name);
    if (name.empty())
      return std::unexpected(FormError::MissingName);
    config::Mud m;
    m.name     = std::string(name);
    m.host     = options->host;
    m.port      = options->port;
    m.encoding  = options->encoding;
    m.transport = options->transport;
    return m;
  }

  FormFields fieldsFrom(const config::Mud &m) {
    return {m.name, m.host, std::to_string(m.port), m.encoding, m.transport};
  }

  bool differs(const FormFields &f, const config::Mud &m) {
    const auto options = connectOptionsFrom(f);
    return !options || trimAscii(f.name) != m.name || options->host != m.host ||
           options->port != m.port || options->encoding != m.encoding ||
           options->transport != m.transport;
  }

}  // namespace telnetica
