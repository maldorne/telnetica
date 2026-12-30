#include <doctest/doctest.h>

#include <string>
#include <string_view>

#include "core/net/compression.hpp"

using telnetica::net::Deflater;
using telnetica::net::Inflater;
using Status = Inflater::Status;

namespace {

  std::string page() {
    std::string text;
    for (int i = 0; i < 200; ++i)
      text += "The quick brown fox jumps over the lazy dog, line " +
              std::to_string(i) + ".\r\n";
    return text;
  }

}  // namespace

TEST_CASE("what the deflater sends, the inflater reads back") {
  Deflater    d;
  std::string wire;
  d.deflate(page(), wire);
  CHECK(wire.size() < page().size() / 4);

  Inflater    i;
  std::string out;
  const auto  r = i.inflate(wire, out);
  CHECK(r.status == Status::More);
  CHECK(r.consumed == wire.size());
  CHECK(out == page());
  CHECK(i.totalIn() == wire.size());
  CHECK(i.totalOut() == page().size());
  CHECK(d.totalIn() == page().size());
  CHECK(d.totalOut() == wire.size());
}

// Z_SYNC_FLUSH: each write can be read whole as soon as it arrives.
TEST_CASE("each deflated write is complete on its own") {
  Deflater    d;
  Inflater    i;
  std::string out;
  for (const std::string_view line : {"look\r\n", "north\r\n", "say hi\r\n"}) {
    std::string wire;
    d.deflate(line, wire);
    out.clear();
    CHECK(i.inflate(wire, out).status == Status::More);
    CHECK(out == line);
  }
}

TEST_CASE("the stream may arrive a byte at a time") {
  Deflater    d;
  std::string wire;
  d.deflate(page(), wire);
  Inflater    i;
  std::string out;
  for (const char c : wire) {
    const auto r = i.inflate(std::string_view(&c, 1), out);
    REQUIRE(r.status == Status::More);
    REQUIRE(r.consumed == 1);
  }
  CHECK(out == page());
}

TEST_CASE("the end of the stream leaves what follows unread") {
  Deflater    d;
  std::string wire;
  d.deflate("compressed\r\n", wire);
  d.finish(wire);
  const std::size_t streamSize = wire.size();
  wire += "plain\r\n";

  Inflater    i;
  std::string out;
  const auto  r = i.inflate(wire, out);
  CHECK(r.status == Status::End);
  CHECK(r.consumed == streamSize);
  CHECK(out == "compressed\r\n");
  CHECK(wire.substr(r.consumed) == "plain\r\n");
}

TEST_CASE("bytes that are no zlib stream are an error") {
  Inflater    i;
  std::string out;
  CHECK(i.inflate("this is not compressed", out).status == Status::Error);
}

TEST_CASE("a corrupted stream is an error") {
  Deflater    d;
  std::string wire;
  d.deflate(page(), wire);
  for (std::size_t k = 10; k < 40; ++k)
    wire[k] = static_cast<char>(wire[k] ^ 0x5a);
  Inflater    i;
  std::string out;
  CHECK(i.inflate(wire, out).status == Status::Error);
}

TEST_CASE("nothing in, nothing out") {
  Inflater    i;
  std::string out;
  const auto  r = i.inflate({}, out);
  CHECK(r.status == Status::More);
  CHECK(r.consumed == 0);
  CHECK(out.empty());
}
