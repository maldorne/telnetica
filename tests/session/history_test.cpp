#include <doctest/doctest.h>

#include "core/session/history.hpp"

TEST_CASE("history walks back and forth and restores the draft") {
  telnetica::History h;
  h.add("north");
  h.add("look");
  CHECK(h.previous("dra") == "look");
  CHECK(h.previous("ignored") == "north");
  CHECK_FALSE(h.previous("ignored").has_value());
  CHECK(h.next() == "look");
  CHECK(h.next() == "dra");
  CHECK_FALSE(h.next().has_value());
}

TEST_CASE("empty entries and immediate repeats are not stored") {
  telnetica::History h;
  h.add("");
  h.add("look");
  h.add("look");
  CHECK(h.entries().size() == 1);
}

TEST_CASE("history keeps only the newest entries") {
  telnetica::History h(2);
  h.add("a");
  h.add("b");
  h.add("c");
  REQUIRE(h.entries().size() == 2);
  CHECK(h.entries().front() == "b");
}

TEST_CASE("adding resets the cursor") {
  telnetica::History h;
  h.add("a");
  h.previous("");
  h.add("b");
  CHECK(h.previous("") == "b");
}

TEST_CASE("replace keeps the newest entries and resets the cursor") {
  telnetica::History h(2);
  h.add("old");
  h.replace({"a", "", "b", "c"});
  REQUIRE(h.entries().size() == 2);
  CHECK(h.entries().front() == "b");
  CHECK(h.previous("") == "c");
}
