#include <string>

#include <doctest/doctest.h>

#include "core/model/connection_order.hpp"

using Order = telnetica::ConnectionOrder<std::string>;

TEST_CASE("no connection before the first starts") {
  Order order;
  CHECK(order.current() == nullptr);
  order.requested("a");
  CHECK(order.current() == nullptr);
  order.started();
  REQUIRE(order.current() != nullptr);
  CHECK(*order.current() == "a");
}

TEST_CASE(
    "the events of the old connection keep its name until the new one starts") {
  Order order;
  order.requested("a");
  order.started();
  order.requested("b");
  CHECK(*order.current() == "a");  // a late failure of a
  order.started();
  CHECK(*order.current() == "b");
}

TEST_CASE("the current connection is replaced while another waits to start") {
  Order order;
  CHECK_FALSE(order.replaced());
  order.requested("a");
  order.started();
  CHECK_FALSE(order.replaced());
  order.requested("b");
  CHECK(order.replaced());
  order.started();
  CHECK_FALSE(order.replaced());
}

TEST_CASE("requests made in a row start in order") {
  Order order;
  order.requested("a");
  order.requested("b");
  order.requested("c");
  order.started();
  CHECK(*order.current() == "a");
  order.started();
  CHECK(*order.current() == "b");
  order.started();
  CHECK(*order.current() == "c");
  order.started();  // a stray event changes nothing
  CHECK(*order.current() == "c");
}
