#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace docsgen {

  struct FrontMatter {
    std::string title{};
    std::string section{};
    int         navOrder    = 0;
    bool        hasNavOrder = false;
  };

  struct Page {
    std::string srcRelPath{};  // e.g. "reference/items.md"
    std::string outRelPath{};  // e.g. "reference/items.html"
    std::string title{};
    std::string section{};
    int         navOrder    = 0;
    bool        hasNavOrder = false;
    std::string body{};  // markdown body (front-matter stripped)
  };

  // Split a leading "---\n ... \n---\n" front-matter block. Returns true only
  // when a complete block (opening and closing "---" lines) is present, in
  // which case fmOut holds the parsed keys (title, section, nav_order) and
  // bodyOut is the text after the closing delimiter. On false, fmOut is
  // unspecified and bodyOut == content. Tolerates a UTF-8 BOM and CRLF line
  // endings.
  bool parseFrontMatter(const std::string &content, FrontMatter &fmOut,
                        std::string &bodyOut);

  // Map a source markdown path to its output html path:
  //   "index.md" -> "index.html", "reference/items.md" ->
  //   "reference/items.html".
  std::string outputPathFor(const std::string &srcRelPath);

  // Sidebar ordering rank for a section. Lower sorts first.
  // Start(0), Guide(1), Reference(2), Project(3); anything else -> 1000.
  int sectionRank(const std::string &section);

  // Build sidebar nav HTML from all pages, grouped by section (ranked, then
  // alphabetical), ordered by navOrder within a section. The home page
  // (outRelPath == "index.html") is excluded. The page whose outRelPath ==
  // currentOutPath gets class="active" and aria-current="page". Links are
  // root-relative ("/foo.html"); applyBaseUrl prefixes them afterwards.
  std::string buildNav(const std::vector<Page> &pages,
                       const std::string       &currentOutPath);

  // Prefix every root-relative href="/..." and src="/..." with baseUrl.
  // Leaves href="#...", protocol-relative "//...", and external "http..."
  // alone. baseUrl "" returns html unchanged.
  std::string applyBaseUrl(const std::string &html, const std::string &baseUrl);

  // Replace all occurrences of {{title}}, {{nav}}, {{content}}, {{base_url}}.
  std::string renderTemplate(const std::string &tmpl, const std::string &title,
                             const std::string &nav, const std::string &content,
                             const std::string &baseUrl);

  // Render a Markdown fragment to HTML via md4c (GitHub dialect: tables,
  // strikethrough, permissive autolinks, task lists).
  std::string renderMarkdown(const std::string &markdown);

  // Lay out a rendered page body for the template: a list item that opens
  // with a bold term followed by ": " becomes a cue, its term hung in the
  // margin; every <aside class="quick"> block moves to a rail; and a page
  // with three or more h2 sections gets an "On this page" index at the top
  // of the rail. The result is the rail, when there is anything for it,
  // followed by <div class="script"> holding the body.
  std::string layoutPage(const std::string &html);

  // Root-relative links (href="/..." or src="/...") in the rendered pages,
  // before the base URL is applied, that point at neither a page nor a
  // static file. Each as "<page>: <link>". Keys are output paths such as
  // "guide/themes.html"; files are paths under the output folder.
  std::vector<std::string> brokenLinks(const std::map<std::string, std::string> &pages,
                                       const std::set<std::string>              &files);

}  // namespace docsgen
