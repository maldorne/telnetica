#include <doctest/doctest.h>

#include <string>

#include "core/update/version.hpp"

using namespace telnetica::update;

namespace {

  Version v(const char *text) {
    const auto parsed = parseVersion(text);
    REQUIRE_MESSAGE(parsed, text);
    return *parsed;
  }

}  // namespace

TEST_CASE("versions are read with or without a leading v") {
  CHECK(v("1.2.3") == Version{1, 2, 3, {}});
  CHECK(v("v1.2.3") == Version{1, 2, 3, {}});
  CHECK(v("0.1.1-beta.2") == Version{0, 1, 1, {"beta", "2"}});
  CHECK(v("1.0.0-x-y.7z.92") == Version{1, 0, 0, {"x-y", "7z", "92"}});
  // Build metadata is accepted and ignored.
  CHECK(v("1.0.0+20130313144700") == Version{1, 0, 0, {}});
  CHECK(v("1.0.0-rc.1+build.5") == Version{1, 0, 0, {"rc", "1"}});
}

TEST_CASE("text that is not a version is refused") {
  for (const char *bad : {"",
                          "v",
                          "1",
                          "1.2",
                          "1.2.3.4",
                          "V1.2.3",
                          "vv1.2.3",
                          " 1.2.3",
                          "1.2.3 ",
                          "01.2.3",
                          "1.02.3",
                          "1.2.03",
                          "1.2.3-",
                          "1.2.3-a..b",
                          "1.2.3-01",
                          "1.2.3-a_b",
                          "1.2.3+",
                          "1.2.3+a..b",
                          "1.2.3+a_b",
                          "-1.2.3",
                          "1.2.x",
                          "1.2.3-ü",
                          "a.b.c",
                          "nightly",
                          "99999999999999999999.0.0",
                          "1.2.3\n",
                          "1.2.3/../x"})
    CHECK_MESSAGE(!parseVersion(bad), bad);
}

TEST_CASE("versions compare as semver.org says") {
  // Its own example, in increasing order.
  const char *ordered[] = {"1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta",
                           "1.0.0-beta",  "1.0.0-beta.2",  "1.0.0-beta.11",
                           "1.0.0-rc.1",  "1.0.0",         "1.0.1",
                           "1.1.0",       "2.0.0",         "10.0.0"};
  for (std::size_t i = 0; i + 1 < std::size(ordered); ++i) {
    const std::string lower = ordered[i];
    CAPTURE(lower);
    CHECK(v(ordered[i]) < v(ordered[i + 1]));
    CHECK(v(ordered[i + 1]) > v(ordered[i]));
  }
  CHECK(v("1.0.0") == v("v1.0.0+other"));
  CHECK(v("0.9.9") < v("0.10.0"));
  CHECK(v("1.0.0-2") < v("1.0.0-10"));
  CHECK(v("1.0.0-10") < v("1.0.0-a"));  // numbers before words
  CHECK(v("1.0.0-B") < v("1.0.0-a"));   // ASCII order
}

TEST_CASE("a version is written without the v and without build metadata") {
  CHECK(toString(v("v1.2.3")) == "1.2.3");
  CHECK(toString(v("1.2.3-rc.1+build")) == "1.2.3-rc.1");
}
