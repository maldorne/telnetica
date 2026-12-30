#include "core/log/session_log.hpp"

#include <algorithm>
#include <utility>

#include "core/config/files.hpp"

namespace telnetica::log {

  namespace {

    constexpr std::size_t kMaxNameBytes = 80;

    bool forbidden(unsigned char c) {
      return c < 0x20 || c == 0x7F || c == '\\' || c == '/' || c == ':' ||
             c == '*' || c == '?' || c == '"' || c == '<' || c == '>' ||
             c == '|';
    }

    bool trimmed(char c) {
      return c == ' ' || c == '.';
    }

    // Whether byte `i` of `text` starts a character (is not a UTF-8
    // continuation byte).
    bool startsCharacter(std::string_view text, std::size_t i) {
      return i >= text.size() ||
             (static_cast<unsigned char>(text[i]) & 0xC0) != 0x80;
    }

    std::string_view trimEnd(std::string_view text) {
      while (!text.empty() && text.back() == ' ')
        text.remove_suffix(1);
      return text;
    }

  }  // namespace

  std::string safeFileName(std::string_view name) {
    while (!name.empty() && trimmed(name.front()))
      name.remove_prefix(1);
    while (!name.empty() && trimmed(name.back()))
      name.remove_suffix(1);
    std::string safe;
    safe.reserve(name.size());
    for (const char c : name)
      safe.push_back(forbidden(static_cast<unsigned char>(c)) ? '_' : c);
    if (safe.size() > kMaxNameBytes) {
      std::size_t cut = kMaxNameBytes;
      while (cut > 0 && !startsCharacter(safe, cut))
        --cut;
      safe.resize(cut);
      while (!safe.empty() && trimmed(safe.back()))
        safe.pop_back();
    }
    return safe.empty() ? std::string("session") : safe;
  }

  std::string sessionLogName(std::string_view name, const std::tm &time) {
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H%M%S", &time);
    return safeFileName(name) + " " + stamp + ".txt";
  }

  std::string logText(const StyledLine &line) {
    const std::string_view text = line.text;
    if (!(line.flags & StyledLine::LocalEcho))
      return std::string(text) + "\n";
    // The command is the echoed runs at the end of the line; with an empty
    // command there are none.
    std::size_t command = text.size();
    for (const auto &run : line.runs)
      if (run.source == RunSource::Echo) {
        command = std::min<std::size_t>(run.start, text.size());
        break;
      }
    std::string out;
    const auto  before = trimEnd(text.substr(0, command));
    if (!before.empty())
      out.append(before).push_back('\n');
    std::string sent = "> " + std::string(text.substr(command));
    sent.resize(trimEnd(sent).size());
    return out + sent + "\n";
  }

  SessionLog::~SessionLog() {
    close();
  }

  bool SessionLog::open(const std::filesystem::path &file, std::string *error) {
    close();
    if (!config::ensureFile(file, config::FileAccess::Private, error))
      return false;
    out_.clear();
    out_.open(file, std::ios::binary | std::ios::app);
    if (!out_.is_open()) {
      if (error)
        *error = "the file could not be opened for writing";
      return false;
    }
    file_ = file;
    return true;
  }

  void SessionLog::append(const StyledLine &line) {
    partial_.reset();
    if (isOpen())
      pending_ += logText(line);
  }

  void SessionLog::setPartial(StyledLine line) {
    if (line.text.empty() && !(line.flags & StyledLine::LocalEcho))
      partial_.reset();
    else
      partial_ = std::move(line);
  }

  void SessionLog::commitPartial() {
    if (partial_)
      append(*std::exchange(partial_, std::nullopt));
  }

  bool SessionLog::flush() {
    if (!isOpen() || pending_.empty())
      return true;
    out_.write(pending_.data(), static_cast<std::streamsize>(pending_.size()));
    out_.flush();
    pending_.clear();
    if (out_.good())
      return true;
    out_.close();
    file_.reset();
    partial_.reset();
    return false;
  }

  bool SessionLog::close() {
    if (!isOpen())
      return true;
    const bool written = flush();
    out_.close();
    file_.reset();
    partial_.reset();
    pending_.clear();
    return written;
  }

}  // namespace telnetica::log
