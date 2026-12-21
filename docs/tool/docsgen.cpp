#include "docsgen.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <string_view>
#include <utility>

#include <md4c-html.h>

namespace {

  std::string trim(const std::string &s) {
    std::size_t a = 0;
    std::size_t b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t'))
      a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r'))
      b--;
    return s.substr(a, b - a);
  }

  std::string htmlEscape(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); i++) {
      char c = s[i];
      if (c == '&') {
        out += "&amp;";
      } else if (c == '<') {
        out += "&lt;";
      } else if (c == '>') {
        out += "&gt;";
      } else if (c == '"') {
        out += "&quot;";
      } else {
        out += c;
      }
    }
    return out;
  }

  bool pageLess(const docsgen::Page &a, const docsgen::Page &b) {
    int ra = docsgen::sectionRank(a.section);
    int rb = docsgen::sectionRank(b.section);
    if (ra != rb)
      return ra < rb;
    if (a.section != b.section)
      return a.section < b.section;
    if (a.navOrder != b.navOrder)
      return a.navOrder < b.navOrder;
    return a.title < b.title;
  }

  std::string replaceAll(std::string s, const std::string &from,
                         const std::string &to) {
    if (from.empty())
      return s;
    std::size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
      s.replace(pos, from.size(), to);
      pos += to.size();
    }
    return s;
  }

  // Insert baseUrl before the leading '/' of every `token + "/..."` whose value
  // is root-relative (single leading slash, not "//").
  std::string prefixRootRel(const std::string &html, const std::string &token,
                            const std::string &baseUrl) {
    std::string out;
    out.reserve(html.size() + 64);
    std::size_t i = 0;
    while (i < html.size()) {
      std::size_t hit = html.find(token, i);
      if (hit == std::string::npos) {
        out += html.substr(i);
        break;
      }
      out += html.substr(i, hit - i);
      out += token;
      std::size_t after = hit + token.size();
      if (after < html.size() && html[after] == '/' &&
          !(after + 1 < html.size() && html[after + 1] == '/')) {
        out += baseUrl;
      }
      i = after;
    }
    return out;
  }

  void mdSink(const MD_CHAR *text, MD_SIZE size, void *userdata) {
    std::string *out = static_cast<std::string *>(userdata);
    out->append(text, size);
  }

  // Strip HTML tags from a fragment, leaving its text content.
  std::string stripTags(const std::string &html) {
    std::string out;
    bool        inTag = false;
    for (std::size_t i = 0; i < html.size(); i++) {
      char c = html[i];
      if (c == '<') {
        inTag = true;
      } else if (c == '>') {
        inTag = false;
      } else if (!inTag) {
        out += c;
      }
    }
    return out;
  }

  // GitHub-style heading slug: lowercase, runs of non-alphanumeric become a
  // single hyphen, leading/trailing hyphens trimmed.
  std::string slugify(const std::string &text) {
    std::string out;
    bool        pendingHyphen = false;
    for (std::size_t i = 0; i < text.size(); i++) {
      unsigned char c = static_cast<unsigned char>(text[i]);
      if (std::isalnum(c)) {
        if (pendingHyphen && !out.empty())
          out += '-';
        pendingHyphen = false;
        out += static_cast<char>(std::tolower(c));
      } else {
        pendingHyphen = true;
      }
    }
    return out;
  }

  // Give every <h1>..<h6> an id slugged from its text, so sections can be
  // deep-linked (e.g. handlers.html#oktexturehandler). Duplicate slugs on a
  // page get a -2, -3, ... suffix.
  std::string addHeadingAnchors(const std::string &html) {
    std::string out;
    out.reserve(html.size() + 128);
    std::map<std::string, int> seen;
    std::size_t                i = 0;
    while (i < html.size()) {
      if (html[i] == '<' && i + 3 < html.size() && html[i + 1] == 'h' &&
          html[i + 2] >= '1' && html[i + 2] <= '6' && html[i + 3] == '>') {
        char        level    = html[i + 2];
        std::string closeTag = std::string("</h") + level + ">";
        std::size_t start    = i + 4;
        std::size_t close    = html.find(closeTag, start);
        if (close != std::string::npos) {
          std::string inner = html.substr(start, close - start);
          std::string slug  = slugify(stripTags(inner));
          if (!slug.empty()) {
            int         n  = ++seen[slug];
            std::string id = (n == 1) ? slug : slug + "-" + std::to_string(n);
            out += "<h";
            out += level;
            out += " id=\"" + id + "\">";
            out += inner;
            out += closeTag;
            i = close + closeTag.size();
            continue;
          }
        }
      }
      out += html[i++];
    }
    return out;
  }

}  // namespace

namespace docsgen {

  bool parseFrontMatter(const std::string &content, FrontMatter &fmOut,
                        std::string &bodyOut) {
    fmOut             = FrontMatter();
    fmOut.navOrder    = 0;
    fmOut.hasNavOrder = false;

    std::size_t pos = 0;
    if (content.compare(0, 3, "\xEF\xBB\xBF") == 0)
      pos = 3;  // skip BOM

    std::size_t firstNl = content.find('\n', pos);
    if (firstNl == std::string::npos) {
      bodyOut = content;
      return false;
    }
    std::string firstLine = trim(content.substr(pos, firstNl - pos));
    if (firstLine != "---") {
      bodyOut = content;
      return false;
    }

    std::size_t lineStart = firstNl + 1;
    while (lineStart <= content.size()) {
      std::size_t nl   = content.find('\n', lineStart);
      std::string line = (nl == std::string::npos)
                             ? content.substr(lineStart)
                             : content.substr(lineStart, nl - lineStart);
      if (trim(line) == "---") {
        bodyOut = (nl == std::string::npos) ? "" : content.substr(nl + 1);
        return true;
      }
      std::size_t colon = line.find(':');
      if (colon != std::string::npos) {
        std::string key = trim(line.substr(0, colon));
        std::string val = trim(line.substr(colon + 1));
        if (key == "title") {
          fmOut.title = val;
        } else if (key == "section") {
          fmOut.section = val;
        } else if (key == "nav_order") {
          fmOut.navOrder    = std::atoi(val.c_str());
          fmOut.hasNavOrder = true;
        }
      }
      if (nl == std::string::npos)
        break;
      lineStart = nl + 1;
    }

    bodyOut = content;  // no closing delimiter -> not a valid block
    return false;
  }

  std::string outputPathFor(const std::string &srcRelPath) {
    const std::string ext = ".md";
    if (srcRelPath.size() >= ext.size() &&
        srcRelPath.compare(srcRelPath.size() - ext.size(), ext.size(), ext) ==
            0) {
      return srcRelPath.substr(0, srcRelPath.size() - ext.size()) + ".html";
    }
    return srcRelPath;
  }

  // Sidebar order. Unknown sections go last, alphabetically.
  int sectionRank(const std::string &section) {
    if (section == "Start")
      return 0;
    if (section == "Guide")
      return 1;
    if (section == "Reference")
      return 2;
    if (section == "Project")
      return 3;
    return 1000;
  }

  std::string buildNav(const std::vector<Page> &pages,
                       const std::string       &currentOutPath) {
    std::vector<Page> items;
    for (std::size_t i = 0; i < pages.size(); i++) {
      if (pages[i].outRelPath == "index.html")
        continue;
      items.push_back(pages[i]);
    }
    std::stable_sort(items.begin(), items.end(), pageLess);

    std::string html;
    std::string currentSection;
    bool        open = false;
    for (std::size_t i = 0; i < items.size(); i++) {
      const Page &p = items[i];
      if (i == 0 || p.section != currentSection) {
        if (open)
          html += "</ul>\n";
        currentSection = p.section;
        html += "<div class=\"nav-section\">" + htmlEscape(p.section) +
                "</div>\n<ul class=\"section-" + slugify(p.section) + "\">\n";
        open = true;
      }
      std::string cls =
          (p.outRelPath == currentOutPath) ? " class=\"active\" aria-current=\"page\"" : "";
      html += "<li><a href=\"/" + p.outRelPath + "\"" + cls + ">" +
              htmlEscape(p.title) + "</a></li>\n";
    }
    if (open)
      html += "</ul>\n";
    return html;
  }

  std::string applyBaseUrl(const std::string &html,
                           const std::string &baseUrl) {
    if (baseUrl.empty())
      return html;
    std::string out = prefixRootRel(html, "href=\"", baseUrl);
    out             = prefixRootRel(out, "src=\"", baseUrl);
    return out;
  }

  std::string renderTemplate(const std::string &tmpl, const std::string &title,
                             const std::string &nav, const std::string &content,
                             const std::string &baseUrl) {
    std::string out = tmpl;
    out             = replaceAll(out, "{{title}}", title);
    out             = replaceAll(out, "{{nav}}", nav);
    out             = replaceAll(out, "{{content}}", content);
    out             = replaceAll(out, "{{base_url}}", baseUrl);
    return out;
  }

  std::string renderMarkdown(const std::string &markdown) {
    std::string out;
    unsigned    parserFlags = MD_DIALECT_GITHUB;
    md_html(markdown.data(), static_cast<MD_SIZE>(markdown.size()), mdSink,
            &out, parserFlags, 0);
    return addHeadingAnchors(out);
  }

  std::string layoutPage(const std::string &html) {
    // Cues: a list item opening with "<strong>Term</strong>: " or with
    // "<strong>Term.</strong> ", directly or inside a <p> (loose list).
    std::string body;
    body.reserve(html.size() + 256);
    for (std::size_t i = 0; i < html.size();) {
      bool done = false;
      for (const std::string_view open : {"<li><strong>", "<li>\n<p><strong>"}) {
        if (html.compare(i, open.size(), open) != 0)
          continue;
        const std::size_t termAt = i + open.size();
        const std::size_t close  = html.find("</strong>", termAt);
        if (close == std::string::npos)
          break;
        std::string term = html.substr(termAt, close - termAt);
        std::string sep;
        if (html.compare(close + 9, 2, ": ") == 0) {
          sep = ": ";
        } else if (term.size() > 1 && term.back() == '.' &&
                   html.compare(close + 9, 1, " ") == 0) {
          term.pop_back();
          sep = ". ";
        } else {
          break;
        }
        // A term too long for the margin stays in the line.
        if (stripTags(term).size() > 28)
          break;
        const bool loose = open.size() > 12;
        body += loose ? "<li class=\"cue\">\n<p>" : "<li class=\"cue\">";
        body += "<strong class=\"cue-term\">" + term + "</strong><span class=\"cue-sep\">" +
                sep + "</span>";
        // The text runs to the end of the item or of its paragraph, or to a
        // nested list.
        const std::size_t textAt  = close + 9 + (sep == ": " ? 2 : 1);
        std::size_t       textEnd = html.size();
        for (const std::string_view stop : {"</li>", "</p>", "<ul>", "<ol>", "\n<ul", "\n<ol"})
          textEnd = std::min(textEnd, html.find(stop, textAt));
        body += "<span class=\"cue-text\">" + html.substr(textAt, textEnd - textAt) + "</span>";
        i    = textEnd;
        done = true;
        break;
      }
      if (!done)
        body += html[i++];
    }

    // A list hangs its terms in the margin only when every item is a cue;
    // a mixed list reads inline. Such lists get class="cues".
    for (std::size_t at = body.find("<ul>"); at != std::string::npos;
         at = body.find("<ul>", at + 1)) {
      int         depth   = 0;
      bool        allCues = true;
      bool        anyItem = false;
      std::size_t pos     = at;
      while (pos < body.size()) {
        if (body.compare(pos, 3, "<ul") == 0 || body.compare(pos, 3, "<ol") == 0) {
          depth++;
        } else if (body.compare(pos, 5, "</ul>") == 0 || body.compare(pos, 5, "</ol>") == 0) {
          if (--depth == 0)
            break;
        } else if (depth == 1 && body.compare(pos, 3, "<li") == 0) {
          anyItem = true;
          if (body.compare(pos, 16, "<li class=\"cue\">") != 0)
            allCues = false;
        }
        pos++;
      }
      if (anyItem && allCues)
        body.replace(at, 4, "<ul class=\"cues\">");
    }

    // Quick-reference asides go to the rail. A box's opening bold line
    // becomes its heading, which also names the box.
    std::string            quick;
    int                    boxes     = 0;
    const std::string_view asideOpen = "<aside class=\"quick\">";
    for (std::size_t at = body.find(asideOpen); at != std::string::npos;
         at = body.find(asideOpen, at)) {
      const std::size_t end = body.find("</aside>", at);
      if (end == std::string::npos)
        break;
      std::size_t cut = end + 8;
      if (cut < body.size() && body[cut] == '\n')
        cut++;
      std::string inner = body.substr(at + asideOpen.size(), end - at - asideOpen.size());
      body.erase(at, cut - at);

      const std::string id   = "quick-" + std::to_string(++boxes);
      std::size_t       from = inner.find_first_not_of('\n');
      if (from != std::string::npos && inner.compare(from, 11, "<p><strong>") == 0) {
        const std::size_t close = inner.find("</strong></p>", from);
        if (close != std::string::npos) {
          const std::string title = inner.substr(from + 11, close - from - 11);
          inner = "\n<h2 class=\"rail-head\" id=\"" + id + "\">" + title + "</h2>" +
                  inner.substr(close + 13);
          quick += "<aside class=\"quick\" aria-labelledby=\"" + id + "\">" + inner +
                   "</aside>\n";
          continue;
        }
      }
      quick += std::string(asideOpen) + inner + "</aside>\n";
    }

    // The page index, from the h2 ids addHeadingAnchors gave.
    std::vector<std::pair<std::string, std::string>> sections;
    for (std::size_t at = body.find("<h2 id=\""); at != std::string::npos;
         at = body.find("<h2 id=\"", at + 1)) {
      const std::size_t idAt  = at + 8;
      const std::size_t idEnd = body.find('"', idAt);
      const std::size_t close = body.find("</h2>", idEnd);
      if (idEnd == std::string::npos || close == std::string::npos)
        break;
      sections.emplace_back(body.substr(idAt, idEnd - idAt),
                            stripTags(body.substr(idEnd + 2, close - idEnd - 2)));
    }

    std::string rail;
    if (sections.size() >= 3) {
      rail += "<nav class=\"toc\" aria-label=\"On this page\">\n"
              "<p class=\"rail-head\">On this page</p>\n<ol>\n";
      for (const auto &[id, text] : sections)
        rail += "<li><a href=\"#" + id + "\">" + text + "</a></li>\n";
      rail += "</ol>\n</nav>\n";
    }
    rail += quick;

    // An opening paragraph is the lede: it comes before the rail, so that on
    // narrow screens the page starts with its own words.
    std::string out;
    if (body.starts_with("<p>")) {
      const std::size_t close = body.find("</p>\n");
      if (close != std::string::npos) {
        out  = "<div class=\"lede\">\n" + body.substr(0, close + 5) + "</div>\n";
        body = body.substr(close + 5);
      }
    }
    if (!rail.empty())
      out += "<div class=\"rail\">\n" + rail + "</div>\n";
    out += "<div class=\"script\">\n" + body + "</div>\n";
    return out;
  }

  std::vector<std::string> brokenLinks(const std::map<std::string, std::string> &pages,
                                       const std::set<std::string>              &files) {
    std::vector<std::string> broken;
    for (const auto &[page, html] : pages) {
      for (const std::string_view attr : {"href=\"/", "src=\"/"}) {
        for (std::size_t at = html.find(attr); at != std::string::npos;
             at = html.find(attr, at + 1)) {
          const std::size_t start = at + attr.size();
          if (start < html.size() && html[start] == '/')
            continue;  // protocol-relative: external
          const std::size_t end = html.find('"', start);
          if (end == std::string::npos)
            break;
          std::string target = html.substr(start, end - start);
          if (const auto hash = target.find('#'); hash != std::string::npos)
            target.resize(hash);
          if (target.empty() || target.ends_with('/'))
            target += "index.html";
          if (!pages.contains(target) && !files.contains(target))
            broken.push_back(page + ": /" + html.substr(start, end - start));
        }
      }
    }
    return broken;
  }

}  // namespace docsgen
