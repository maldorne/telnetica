#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "docsgen.hpp"

TEST_CASE("parseFrontMatter reads keys and strips the block") {
  std::string          content = "---\n"
                                 "title: Items\n"
                                 "section: Reference\n"
                                 "nav_order: 2\n"
                                 "---\n"
                                 "# Items\n\nBody text.\n";
  docsgen::FrontMatter fm;
  std::string          body;
  bool                 ok = docsgen::parseFrontMatter(content, fm, body);
  REQUIRE(ok);
  REQUIRE(fm.title == "Items");
  REQUIRE(fm.section == "Reference");
  REQUIRE(fm.navOrder == 2);
  REQUIRE(fm.hasNavOrder);
  REQUIRE(body == "# Items\n\nBody text.\n");
}

TEST_CASE("parseFrontMatter returns false without a block") {
  std::string          content = "# No front matter\n";
  docsgen::FrontMatter fm;
  std::string          body;
  bool                 ok = docsgen::parseFrontMatter(content, fm, body);
  REQUIRE_FALSE(ok);
  REQUIRE(body == content);
}

TEST_CASE("parseFrontMatter tolerates CRLF and missing nav_order") {
  std::string          content = "---\r\ntitle: Home\r\n---\r\nHello\r\n";
  docsgen::FrontMatter fm;
  std::string          body;
  bool                 ok = docsgen::parseFrontMatter(content, fm, body);
  REQUIRE(ok);
  REQUIRE(fm.title == "Home");
  REQUIRE_FALSE(fm.hasNavOrder);
  REQUIRE(body == "Hello\r\n");
}

TEST_CASE("outputPathFor swaps .md for .html") {
  REQUIRE(docsgen::outputPathFor("index.md") == "index.html");
  REQUIRE(docsgen::outputPathFor("reference/items.md") ==
          "reference/items.html");
  REQUIRE(docsgen::outputPathFor("examples/texture-viewer.md") ==
          "examples/texture-viewer.html");
}

TEST_CASE("sectionRank orders known sections first") {
  REQUIRE(docsgen::sectionRank("Start") < docsgen::sectionRank("Guide"));
  REQUIRE(docsgen::sectionRank("Guide") < docsgen::sectionRank("Reference"));
  REQUIRE(docsgen::sectionRank("Reference") < docsgen::sectionRank("Project"));
  REQUIRE(docsgen::sectionRank("Project") < docsgen::sectionRank("Misc"));
}

namespace {
  docsgen::Page mkPage(const std::string &out, const std::string &title,
                            const std::string &section, int navOrder) {
  docsgen::Page p;
  p.outRelPath  = out;
  p.title       = title;
  p.section     = section;
  p.navOrder    = navOrder;
  p.hasNavOrder = true;
  return p;
}
}  // namespace

TEST_CASE("buildNav groups, orders, excludes home, marks active") {
  std::vector<docsgen::Page> pages;
  pages.push_back(mkPage("index.html", "Home", "", 0));
  pages.push_back(mkPage("reference/items.html", "Items", "Reference", 2));
  pages.push_back(
      mkPage("getting-started.html", "Getting started", "Start", 1));
  pages.push_back(mkPage("reference/core.html", "Core", "Reference", 1));

  std::string nav = docsgen::buildNav(pages, "reference/items.html");

  // Home is excluded.
  REQUIRE(nav.find("Home") == std::string::npos);
  // Start section appears before Reference section.
  REQUIRE(nav.find("Start") < nav.find("Reference"));
  // Within Reference, Core (nav_order 1) precedes Items (nav_order 2).
  REQUIRE(nav.find(">Core<") < nav.find(">Items<"));
  // The current page is marked active.
  REQUIRE(nav.find("href=\"/reference/items.html\" class=\"active\"") !=
          std::string::npos);
  // Links are root-relative.
  REQUIRE(nav.find("href=\"/getting-started.html\"") != std::string::npos);
}

TEST_CASE("applyBaseUrl prefixes only root-relative urls") {
  std::string in  = "<a href=\"/getting-started.html\">x</a>"
                    "<img src=\"/static/logo.png\">"
                    "<a href=\"#anchor\">y</a>"
                    "<a href=\"https://x.test/p\">z</a>"
                    "<a href=\"//cdn.test/a\">w</a>";
  std::string out = docsgen::applyBaseUrl(in, "/telnetica");
  REQUIRE(out.find("href=\"/telnetica/getting-started.html\"") !=
          std::string::npos);
  REQUIRE(out.find("src=\"/telnetica/static/logo.png\"") != std::string::npos);
  REQUIRE(out.find("href=\"#anchor\"") != std::string::npos);
  REQUIRE(out.find("href=\"https://x.test/p\"") != std::string::npos);
  REQUIRE(out.find("href=\"//cdn.test/a\"") != std::string::npos);
}

TEST_CASE("applyBaseUrl with empty base is a no-op") {
  std::string in = "<a href=\"/x.html\">x</a>";
  REQUIRE(docsgen::applyBaseUrl(in, "") == in);
}

TEST_CASE("renderTemplate fills all placeholders") {
  std::string tmpl =
      "<title>{{title}}</title><nav>{{nav}}</nav><main>{{content}}</main>"
      "<link href=\"{{base_url}}/static/docs.css\">";
  std::string out = docsgen::renderTemplate(tmpl, "Items", "<ul></ul>",
                                            "<p>x</p>", "/telnetica");
  REQUIRE(out == "<title>Items</title><nav><ul></ul></nav><main><p>x</p></main>"
                 "<link href=\"/telnetica/static/docs.css\">");
}

TEST_CASE("renderMarkdown emits html, including GFM tables") {
  std::string h1 = docsgen::renderMarkdown("# Hello\n");
  REQUIRE(h1.find("<h1") != std::string::npos);
  REQUIRE(h1.find("Hello") != std::string::npos);

  std::string table =
      docsgen::renderMarkdown("| A | B |\n| - | - |\n| 1 | 2 |\n");
  REQUIRE(table.find("<table") != std::string::npos);
}

TEST_CASE("renderMarkdown gives headings slug ids for deep links") {
  std::string h = docsgen::renderMarkdown("## OkTextureHandler\n");
  REQUIRE(h.find("id=\"oktexturehandler\"") != std::string::npos);

  std::string multi = docsgen::renderMarkdown(
      "## What the OBJ parser reads\n\n## What the OBJ parser reads\n");
  REQUIRE(multi.find("id=\"what-the-obj-parser-reads\"") != std::string::npos);
  // A duplicate slug on the same page gets a numeric suffix.
  REQUIRE(multi.find("id=\"what-the-obj-parser-reads-2\"") !=
          std::string::npos);
}

TEST_CASE("links to pages and files that exist pass the check") {
  const std::map<std::string, std::string> pages = {
      {"index.html", R"(<a href="/guide/themes.html#night">x</a> <img src="/static/a.png">)"},
      {"guide/themes.html", R"(<a href="https://example.org/">x</a> <a href="#top">y</a>)"},
  };
  const std::set<std::string> files = {"static/a.png"};
  CHECK(docsgen::brokenLinks(pages, files).empty());
}

TEST_CASE("a link to a missing page is reported with the page it is on") {
  const std::map<std::string, std::string> pages = {
      {"index.html", R"(<a href="/guide/missing.html">x</a>)"}};
  const auto broken = docsgen::brokenLinks(pages, {});
  REQUIRE(broken.size() == 1);
  CHECK(broken[0] == "index.html: /guide/missing.html");
}
