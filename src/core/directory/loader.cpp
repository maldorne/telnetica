#include "core/directory/loader.hpp"

#include <string>
#include <utility>

#include <boost/json.hpp>

#include "core/config/files.hpp"
#include "core/log/debug_log.hpp"

namespace telnetica::directory {

  namespace json = boost::json;
  using std::chrono::system_clock;

  namespace {

    // The copy kept in the data folder: the document as fetched, and when.
    struct Copy {
      system_clock::time_point fetched;
      Directory                directory;
    };

    std::optional<Copy> readCopy(const std::filesystem::path &file) {
      const auto text = config::readFile(file);
      if (!text)
        return std::nullopt;
      boost::system::error_code ec;
      const json::value         doc = json::parse(*text, ec);
      const json::object       *o   = ec ? nullptr : doc.if_object();
      if (!o)
        return std::nullopt;
      const json::value *fetched = o->if_contains("fetched");
      const json::value *body    = o->if_contains("body");
      if (!fetched || !fetched->is_int64() || !body || !body->is_string())
        return std::nullopt;
      auto directory = directory::parse(body->get_string());
      if (!directory)
        return std::nullopt;
      return Copy{
          system_clock::time_point(std::chrono::seconds(fetched->get_int64())),
          std::move(*directory)};
    }

    void writeCopy(const std::filesystem::path &file,
                   system_clock::time_point now, const std::string &body) {
      const json::object copy{
          {"fetched", std::chrono::duration_cast<std::chrono::seconds>(
                          now.time_since_epoch())
                          .count()},
          {"body", body}};
      std::string error;
      if (!config::writeFileAtomic(file, json::serialize(copy), &error))
        log::write("directory", "could not keep a copy: " + error);
    }

    void logProblems(const Directory &directory) {
      for (const auto &p : directory.problems)
        log::write("directory",
                   "entry " + std::to_string(p.index) +
                       (p.name.empty() ? "" : " (" + p.name + ")") + ": " +
                       p.message);
    }

    // Could not update: the copy, when there is one, is shown.
    State couldNotUpdate(std::optional<Copy> copy, FetchError error,
                         std::optional<DocumentError> documentError) {
      State state;
      state.error         = error;
      state.documentError = documentError;
      if (copy) {
        state.status    = Status::Offline;
        state.fetched   = copy->fetched;
        state.directory = std::move(copy->directory);
      } else {
        state.status = Status::Failed;
      }
      return state;
    }

  }  // namespace

  State load(const std::filesystem::path &cacheFile, Fetcher *fetcher,
             system_clock::time_point now, const std::atomic<bool> &cancel) {
    if (!fetcher) {
      log::write("directory", "unavailable: built without TLS");
      return {.status = Status::Unavailable};
    }
    auto copy = readCopy(cacheFile);
    if (copy && copy->fetched <= now && now - copy->fetched < kRefetchAfter) {
      log::write("directory", "using the copy from the last day (" +
                                  std::to_string(copy->directory.muds.size()) +
                                  " MUDs)");
      return {.status    = Status::Current,
              .directory = std::move(copy->directory),
              .fetched   = copy->fetched};
    }
    log::write("directory", "fetching " + std::string(kUrl));
    FetchResult result = fetcher->fetch(std::string(kUrl), cancel);
    switch (result.kind) {
    case FetchResult::Kind::NotFound: {
      log::write("directory", "not published yet (404)");
      std::error_code ignored;
      std::filesystem::remove(cacheFile, ignored);
      return {.status = Status::NotPublished};
    }
    case FetchResult::Kind::Failed:
      log::write("directory", "could not fetch: " + result.detail);
      return couldNotUpdate(std::move(copy), result.error, std::nullopt);
    case FetchResult::Kind::Ok:
      break;
    }
    auto directory = directory::parse(result.body);
    if (!directory) {
      log::write("directory", "what was fetched is not a directory");
      return couldNotUpdate(std::move(copy), FetchError::None,
                            directory.error());
    }
    logProblems(*directory);
    log::write("directory",
               "fetched " + std::to_string(directory->muds.size()) + " MUDs");
    writeCopy(cacheFile, now, result.body);
    return {.status    = Status::Current,
            .directory = std::move(*directory),
            .fetched   = now};
  }

  Loader::Loader(std::filesystem::path    cacheFile,
                 std::shared_ptr<Fetcher> fetcher)
      : cacheFile_(std::move(cacheFile)), fetcher_(std::move(fetcher)) {}

  Loader::~Loader() {
    cancel_ = true;
    if (thread_.joinable())
      thread_.join();
  }

  void Loader::start(std::function<void(State)> done) {
    if (running_.exchange(true))
      return;
    if (thread_.joinable())
      thread_.join();  // the last one, finished
    thread_ = std::thread([this, done = std::move(done)] {
      State state =
          load(cacheFile_, fetcher_.get(), system_clock::now(), cancel_);
      running_ = false;
      done(std::move(state));
    });
  }

}  // namespace telnetica::directory
