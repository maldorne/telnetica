#pragma once

#include <initializer_list>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "telnet/parser.hpp"

namespace telnet_test {

  inline std::string bytes(std::initializer_list<int> values) {
    std::string out;
    for (const int v : values)
      out.push_back(static_cast<char>(v));
    return out;
  }

  struct Result {
    std::vector<telnet::Event> events;
    std::string                reply;
  };

  inline Result feed(telnet::Parser &parser, std::string_view input) {
    Result r;
    parser.feed(input, r.events, r.reply);
    return r;
  }

  inline std::string dataOf(const std::vector<telnet::Event> &events) {
    std::string out;
    for (const auto &e : events)
      if (const auto *d = std::get_if<telnet::DataEvent>(&e))
        out += d->bytes;
    return out;
  }

  // Adjacent data events merged, so results can be compared however the
  // input was split.
  inline std::vector<telnet::Event>
  merged(const std::vector<telnet::Event> &events) {
    std::vector<telnet::Event> out;
    for (const auto &e : events) {
      const auto *data = std::get_if<telnet::DataEvent>(&e);
      if (data && !out.empty()) {
        if (auto *last = std::get_if<telnet::DataEvent>(&out.back())) {
          last->bytes += data->bytes;
          continue;
        }
      }
      out.push_back(e);
    }
    return out;
  }

  // The policy Telnetica uses as a client in Phase 1.
  inline telnet::Policy clientPolicy() {
    telnet::Policy p;
    p.allow(telnet::Side::Remote, telnet::opt::Echo)
        .allow(telnet::Side::Remote, telnet::opt::SuppressGoAhead)
        .allow(telnet::Side::Local, telnet::opt::SuppressGoAhead);
    return p;
  }

}  // namespace telnet_test
