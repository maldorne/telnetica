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
    switch (transport) {
    case TransportKind::Telnet:
      return kDefaultPort;
    case TransportKind::Tls:
      return kDefaultTlsPort;
    case TransportKind::Wss:
      return kDefaultWssPort;
    case TransportKind::Ws:
      return kDefaultWsPort;
    }
    return kDefaultPort;
  }

  std::string portAfterSwitch(std::string_view port, TransportKind from,
                              TransportKind to) {
    struct Pair {
      std::string_view telnet, tls;
    };
    static constexpr Pair  kUsual[] = {{"23", "992"}, {"4000", "4443"}};
    const std::string_view typed    = trimAscii(port);
    if (from == to)
      return std::string(port);
    if (isWebSocket(from) || isWebSocket(to)) {
      if (typed == std::to_string(defaultPort(from)))
        return std::to_string(defaultPort(to));
      return std::string(port);
    }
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
      case config::MudError::BadPath:
      case config::MudError::EmptyName:
      case config::MudError::DuplicateName:
      case config::MudError::EmptyCharacterName:
      case config::MudError::BadCharacterName:
      case config::MudError::DuplicateCharacterName:
      case config::MudError::NotFound:
      case config::MudError::WriteFailed:
        return std::unexpected(FormError::BadPort);
      }
    }
    ConnectOptions o;
    o.host      = std::string(host);
    o.port      = static_cast<std::uint16_t>(port);
    o.encoding  = canonicalEncoding(f.encoding);
    o.transport = f.transport;
    if (isWebSocket(f.transport)) {
      const auto path = config::normalizePath(f.path);
      if (!path)
        return std::unexpected(FormError::BadPath);
      o.path = *path;
    }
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
    m.path      = options->path;
    m.preset    = f.preset;
    return m;
  }

  FormFields fieldsFrom(const config::Mud &m) {
    return {m.name,     m.host,      std::to_string(m.port),
            m.encoding, m.transport, isWebSocket(m.transport) ? m.path : "",
            m.preset};
  }

  bool differs(const FormFields &f, const config::Mud &m) {
    const auto options = connectOptionsFrom(f);
    return !options || trimAscii(f.name) != m.name || options->host != m.host ||
           options->port != m.port || options->encoding != m.encoding ||
           options->transport != m.transport || options->path != m.path ||
           f.preset != m.preset;
  }

  std::optional<FormFields> spreadUrl(const FormFields &fields) {
    std::string_view text   = trimAscii(fields.host);
    const auto       scheme = text.find("://");
    if (scheme == std::string_view::npos)
      return std::nullopt;
    const std::string word = lowerAscii(text.substr(0, scheme));
    FormFields        out  = fields;
    if (word == "wss")
      out.transport = TransportKind::Wss;
    else if (word == "ws")
      out.transport = TransportKind::Ws;
    else
      return std::nullopt;
    text.remove_prefix(scheme + 3);
    const auto       slash     = text.find_first_of("/?");
    std::string_view authority = text.substr(0, slash);
    out.path                   = slash == std::string_view::npos
                                     ? std::string("/")
                                     : std::string(text.substr(slash));
    if (out.path.starts_with('?'))
      out.path.insert(0, "/");
    if (const auto at = authority.rfind('@'); at != std::string_view::npos)
      authority.remove_prefix(at + 1);  // credentials are not kept
    std::string_view port;
    if (authority.starts_with('[')) {
      const auto close = authority.find(']');
      if (close == std::string_view::npos)
        return std::nullopt;
      if (authority.substr(close + 1).starts_with(':'))
        port = authority.substr(close + 2);
      authority = authority.substr(1, close - 1);
    } else if (const auto colon = authority.rfind(':');
               colon != std::string_view::npos) {
      port      = authority.substr(colon + 1);
      authority = authority.substr(0, colon);
    }
    if (authority.empty())
      return std::nullopt;
    out.host = std::string(authority);
    out.port = std::string(port);
    return out;
  }

  std::string characterFor(const config::Mud                           &mud,
                           const std::optional<config::LastConnection> &last) {
    if (last && last->mudId == mud.id) {
      const auto *c = config::findCharacter(mud, last->character);
      return c && !last->character.empty() ? c->name : std::string();
    }
    return mud.characters.size() == 1 ? mud.characters.front().name
                                      : std::string();
  }

}  // namespace telnetica
