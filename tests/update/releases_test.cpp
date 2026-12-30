#include <doctest/doctest.h>

#include <string>

#include <boost/json.hpp>

#include "core/update/releases.hpp"

using namespace telnetica::update;

namespace {

  const std::string kPage =
      "https://github.com/maldorne/telnetica/releases/tag/";

  // One entry of GitHub's list, as it sends them (fields trimmed).
  std::string entry(const std::string &tag, bool prerelease = true,
                    bool draft = false, const std::string &extra = "") {
    return R"({"tag_name": ")" + tag + R"(", "name": "Telnetica )" + tag +
           R"(", "html_url": ")" + kPage + tag + R"(", "body": "Notes for )" +
           tag + R"(", "prerelease": )" + (prerelease ? "true" : "false") +
           R"(, "draft": )" + (draft ? "true" : "false") + extra + "}";
  }

  std::vector<Release> parsed(const std::string &json) {
    auto releases = parseReleases(json);
    REQUIRE(releases);
    return *releases;
  }

  Version version(const char *text) {
    return *parseVersion(text);
  }

}  // namespace

TEST_CASE("GitHub's release list is read") {
  const auto releases =
      parsed("[" + entry("v0.2.0") + "," + entry("v0.1.1", false) + "]");
  REQUIRE(releases.size() == 2);
  CHECK(releases[0].tag == "v0.2.0");
  CHECK(releases[0].version == version("0.2.0"));
  CHECK(releases[0].name == "Telnetica v0.2.0");
  CHECK(releases[0].url == kPage + "v0.2.0");
  CHECK(releases[0].notes == "Notes for v0.2.0");
  CHECK(releases[0].prerelease);
  CHECK_FALSE(releases[1].prerelease);
}

TEST_CASE("an empty list has no releases") {
  CHECK(parsed("[]").empty());
  CHECK(parsed(" [ ] ").empty());
}

TEST_CASE("drafts and tags that are not versions are left out") {
  const auto releases =
      parsed("[" + entry("v0.3.0", true, true) + "," + entry("nightly") + "," +
             entry("v0.2") + "," + entry("0.2.1") + "," +
             entry("release-1.0.0") + "]");
  REQUIRE(releases.size() == 1);
  CHECK(releases[0].tag == "0.2.1");
}

TEST_CASE("entries of the wrong shape are left out") {
  const auto releases = parsed(
      R"([1, "v1.0.0", null, [], {}, {"tag_name": 1}, {"tag_name": null},
          {"tag_name": "v1.0.0", "draft": "no"},
          {"tag_name": "v0.5.0", "draft": false, "prerelease": "yes",
           "name": 7, "body": null, "html_url": false}])");
  REQUIRE(releases.size() == 1);
  // Optional fields of the wrong type count as missing.
  CHECK(releases[0].tag == "v0.5.0");
  CHECK_FALSE(releases[0].prerelease);
  CHECK(releases[0].name.empty());
  CHECK(releases[0].notes.empty());
  CHECK(releases[0].url == kPage + "v0.5.0");
}

TEST_CASE("anything but a JSON list is an error, never a throw") {
  for (const char *bad :
       {"", "[", "{", "not json", "{\"message\": \"Not Found\"}", "null", "42",
        "\"v1.0.0\"", "[1,]", "[{\"tag_name\": \"v1.0.0\"}] trailing",
        "\xff\xfe"}) {
    const std::string text = bad;
    CAPTURE(text);
    CHECK_FALSE(parseReleases(bad));
  }
  CHECK(parseReleases("{}").error() == ReleasesError::BadShape);
  CHECK(parseReleases("nope").error() == ReleasesError::NotJson);
}

TEST_CASE("only a release page on Telnetica's repository is linked") {
  const std::string tag    = "v1.0.0";
  auto              urlFor = [&](const std::string &url) {
    const auto releases =
        parsed(R"([{"tag_name": "v1.0.0", "html_url": )" +
               boost::json::serialize(boost::json::string(url)) + "}]");
    REQUIRE(releases.size() == 1);
    return releases[0].url;
  };
  CHECK(urlFor(kPage + "v1.0.0") == kPage + "v1.0.0");
  CHECK(urlFor("https://github.com/maldorne/telnetica/releases") ==
        "https://github.com/maldorne/telnetica/releases");
  // Anything else falls back to the page built from the tag.
  for (const char *bad :
       {"http://github.com/maldorne/telnetica/releases/tag/v1.0.0",
        "https://github.com/maldorne/telnetica-evil/releases",
        "https://github.com/maldorne/telneticax",
        "https://github.com.evil.example/maldorne/telnetica/",
        "https://evil.example/https://github.com/maldorne/telnetica/",
        "javascript:alert(1)", "",
        "https://github.com/maldorne/telnetica/releases/tag/v1.0.0 x",
        "https://github.com/maldorne/telnetica/\"><script>",
        "https://github.com/maldorne/telnetica/\\..\\x",
        "https://github.com/maldorne/telnetica/\u00e9"}) {
    const std::string text = bad;
    CAPTURE(text);
    CHECK(urlFor(bad) == kPage + "v1.0.0");
  }
}

TEST_CASE("notes are plain text, trimmed, with Unix line ends") {
  const auto releases = parsed(
      R"([{"tag_name": "v1.0.0", "body": "\r\n  ## What's new\r\n\r\n- One\u0000\u001b[31m\r\n- Two\t \n\n"}])");
  REQUIRE(releases.size() == 1);
  CHECK(releases[0].notes == "## What's new\n\n- One[31m\n- Two");
}

TEST_CASE("very long notes are cut") {
  const std::string body(100'000, 'x');
  const auto        releases =
      parsed(R"([{"tag_name": "v1.0.0", "body": ")" + body + R"("}])");
  REQUIRE(releases.size() == 1);
  CHECK(releases[0].notes.size() <= kMaxNotes + 3);
  CHECK(releases[0].notes.ends_with("…"));
}

TEST_CASE("the newest release above the one running is the one offered") {
  const auto releases =
      parsed("[" + entry("v0.2.0-beta.1") + "," + entry("v0.3.0-rc.1") + "," +
             entry("v0.1.1") + "," + entry("v0.3.0-beta.2") + "," +
             entry("v0.1.0") + "]");
  const auto newer = newestNewer(releases, version("0.1.1"));
  REQUIRE(newer);
  CHECK(newer->tag == "v0.3.0-rc.1");
  CHECK_FALSE(newestNewer(releases, version("0.3.0-rc.1")));
  CHECK_FALSE(newestNewer(releases, version("0.3.0")));
  CHECK(newestNewer(releases, version("0.3.0-beta.2"))->tag == "v0.3.0-rc.1");
  CHECK_FALSE(newestNewer({}, version("0.0.1")));
}
