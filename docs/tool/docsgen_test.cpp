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
  REQUIRE(nav.find("href=\"/reference/items.html\" class=\"active\" "
                   "aria-current=\"page\"") != std::string::npos);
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

TEST_CASE("layoutPage hangs a list item's leading bold term as a cue") {
  const std::string html = docsgen::layoutPage(docsgen::renderMarkdown(
      "- **Host**: a host name.\n- **Port** (optional) a number.\n"));
  CHECK(html.find("<li class=\"cue\"><strong class=\"cue-term\">Host</strong>"
                  "<span class=\"cue-sep\">: </span><span class=\"cue-text\">a host name.</span></li>") !=
        std::string::npos);
  // A bold word not followed by a colon stays as it is.
  CHECK(html.find("<li><strong>Port</strong> (optional)") != std::string::npos);
  // Not every item is a cue, so the list does not hang its terms.
  CHECK(html.find("<ul class=\"cues\">") == std::string::npos);
}

TEST_CASE("layoutPage marks a list whose items are all cues") {
  const std::string html = docsgen::layoutPage(
      docsgen::renderMarkdown("- **Host**: a name.\n- **Port**: a number.\n"));
  CHECK(html.find("<ul class=\"cues\">\n<li class=\"cue\">") != std::string::npos);
}

TEST_CASE("layoutPage leaves a term too long for the margin in the line") {
  const std::string html = docsgen::layoutPage(docsgen::renderMarkdown(
      "- **Screen readers on Windows and Linux.** Not yet.\n"));
  CHECK(html.find("<li><strong>Screen readers on Windows and Linux.</strong> Not yet.") !=
        std::string::npos);
}

TEST_CASE("layoutPage ends a cue's text before a nested list") {
  const std::string html = docsgen::layoutPage(
      docsgen::renderMarkdown("- **Keys**: these `two`\n  - Up\n"));
  CHECK(html.find("<span class=\"cue-text\">these <code>two</code></span><ul>") !=
        std::string::npos);
}

TEST_CASE("layoutPage without rail content wraps the body in the script only") {
  const std::string html = docsgen::layoutPage(docsgen::renderMarkdown("Text.\n\n## One\n\n## Two\n"));
  CHECK(html == "<div class=\"lede\">\n<p>Text.</p>\n</div>\n<div class=\"script\">\n"
                "<h2 id=\"one\">One</h2>\n<h2 id=\"two\">Two</h2>\n</div>\n");
}

TEST_CASE("layoutPage indexes a page with three or more sections") {
  const std::string html = docsgen::layoutPage(
      docsgen::renderMarkdown("## One\n\n## Two `x`\n\n## Three\n"));
  const auto rail   = html.find("<div class=\"rail\">");
  const auto script = html.find("<div class=\"script\">");
  REQUIRE(rail != std::string::npos);
  CHECK(rail < script);
  CHECK(html.find("<nav class=\"toc\" aria-label=\"On this page\">") != std::string::npos);
  CHECK(html.find("<li><a href=\"#two-x\">Two x</a></li>") != std::string::npos);
}

TEST_CASE("layoutPage hangs a bold term that ends in a full stop") {
  const std::string html =
      docsgen::layoutPage(docsgen::renderMarkdown("- **Echo.** The server echoes.\n"));
  CHECK(html.find("<strong class=\"cue-term\">Echo</strong><span class=\"cue-sep\">. </span>"
                  "<span class=\"cue-text\">The server echoes.</span>") != std::string::npos);
}

TEST_CASE("layoutPage puts the opening paragraph before the rail") {
  const std::string html = docsgen::layoutPage(
      docsgen::renderMarkdown("Lede.\n\n## One\n\n## Two\n\n## Three\n"));
  const auto lede = html.find("<div class=\"lede\">\n<p>Lede.</p>\n</div>");
  REQUIRE(lede != std::string::npos);
  CHECK(lede < html.find("<div class=\"rail\">"));
}

TEST_CASE("buildNav marks each section's list with its name") {
  std::vector<docsgen::Page> pages;
  pages.push_back(mkPage("guide/a.html", "A", "Guide", 0));
  CHECK(docsgen::buildNav(pages, "").find("<ul class=\"section-guide\">") != std::string::npos);
}

TEST_CASE("layoutPage moves quick-reference asides to the rail") {
  const std::string html = docsgen::layoutPage(docsgen::renderMarkdown(
      "Intro.\n\n<aside class=\"quick\">\n\n**Keys**\n\n- Cmd+R\n\n</aside>\n\nMore.\n"));
  const auto rail   = html.find("<div class=\"rail\">");
  const auto script = html.find("<div class=\"script\">");
  const auto quick  = html.find("<aside class=\"quick\"");
  REQUIRE(rail != std::string::npos);
  REQUIRE(quick != std::string::npos);
  CHECK(rail < quick);
  CHECK(quick < script);
  CHECK(html.find("<aside class=\"quick\" aria-labelledby=\"quick-1\">\n"
                  "<h2 class=\"rail-head\" id=\"quick-1\">Keys</h2>") != std::string::npos);
  CHECK(html.find("<nav class=\"toc\"") == std::string::npos);
  CHECK(html.find("<p>Intro.</p>") < rail);
  CHECK(html.find("<p>More.</p>", script) != std::string::npos);
}
