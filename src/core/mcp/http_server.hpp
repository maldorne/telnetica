#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <thread>

#include <boost/asio/io_context.hpp>
#include <boost/system/error_code.hpp>

#include "core/mcp/server.hpp"

namespace telnetica::mcp {

  // The MCP server on 127.0.0.1, over HTTP/1.1 (Boost.Beast), on a thread of
  // its own so the session's and the window's work never wait for an
  // agent. Started and stopped from the UI thread.
  class HttpServer {
  public:
    HttpServer(std::shared_ptr<AgentHost>  host,
               std::shared_ptr<Transcript> transcript, ServerOptions options);
    ~HttpServer();
    HttpServer(const HttpServer &)            = delete;
    HttpServer &operator=(const HttpServer &) = delete;

    // Listens on 127.0.0.1:`port` (0: a port the system picks) and returns
    // the port, or why it could not (address_in_use when another program
    // has it). Stops any server running first.
    std::expected<std::uint16_t, boost::system::error_code>
         start(std::uint16_t port);
    void stop();
    bool running() const {
      return thread_.joinable();
    }

    void setToken(std::string token);
    bool agentActive() const;

  private:
    std::shared_ptr<AgentHost>               host_;
    std::shared_ptr<Transcript>              transcript_;
    ServerOptions                            options_;
    std::unique_ptr<boost::asio::io_context> io_;
    std::shared_ptr<Server>                  server_;
    std::thread                              thread_;
  };

}  // namespace telnetica::mcp
