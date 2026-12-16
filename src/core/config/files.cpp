#include "core/config/files.hpp"

#include <algorithm>
#include <cerrno>
#include <expected>
#include <fstream>
#include <iterator>
#include <random>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "core/config/paths.hpp"

namespace telnetica::config {

  namespace fs = std::filesystem;

  namespace {

    std::string errnoText(int code) {
      return std::error_code(code, std::generic_category()).message();
    }

    // Six random letters and digits for a temporary file name.
    std::string randomSuffix() {
      static constexpr char kChars[] =
          "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
      std::random_device                 random;
      std::uniform_int_distribution<int> pick(0, sizeof(kChars) - 2);
      std::string                        suffix(6, ' ');
      for (auto &c : suffix)
        c = kChars[pick(random)];
      return suffix;
    }

    // The file to replace: the end of the symlink chain when `file` is a
    // symlink, so the link itself stays in place.
    std::expected<fs::path, std::string> resolveTarget(const fs::path &file) {
      std::error_code ec;
      if (!fs::is_symlink(fs::symlink_status(file, ec)))
        return file;
      const auto target = fs::weakly_canonical(file, ec);
      if (ec)
        return std::unexpected(pathToUtf8(file) + ": " + ec.message());
      return target;
    }

#ifdef _WIN32

    using Handle = int;

    // Creates a new file that did not exist; never opens an existing one.
    int createExclusive(const fs::path &path, Handle &fd, FileAccess) {
      const errno_t code = _wsopen_s(
          &fd, path.c_str(), _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY,
          _SH_DENYRW, _S_IREAD | _S_IWRITE);
      return code == 0 ? 0 : code;
    }

    int writeAll(Handle fd, std::string_view content) {
      while (!content.empty()) {
        const auto chunk = static_cast<unsigned>(
            std::min<std::size_t>(content.size(), 1u << 30));
        const int written = _write(fd, content.data(), chunk);
        if (written < 0)
          return errno;
        content.remove_prefix(static_cast<std::size_t>(written));
      }
      return 0;
    }

    int syncFile(Handle fd) {
      return _commit(fd) == 0 ? 0 : errno;
    }

    int closeFile(Handle fd) {
      return _close(fd) == 0 ? 0 : errno;
    }

    void setPermissions(Handle, const fs::path &, FileAccess) {}

    void syncDirectory(const fs::path &) {}

    std::expected<void, std::string> checkExisting(const fs::path &,
                                                   FileAccess) {
      return {};
    }

    int makeDirectory(const fs::path &dir, FileAccess) {
      std::error_code ec;
      if (fs::create_directory(dir, ec) || !ec)
        return 0;
      return ec.value();
    }

#else

    using Handle = int;

    // Creates a new file that did not exist. O_EXCL also refuses a symlink
    // already sitting at `path`, so nothing is ever written through one.
    int createExclusive(const fs::path &path, Handle &fd, FileAccess access) {
      fd = ::open(path.c_str(),
                  O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW | O_CLOEXEC,
                  access == FileAccess::Private ? 0600 : 0666);
      return fd >= 0 ? 0 : errno;
    }

    int writeAll(Handle fd, std::string_view content) {
      while (!content.empty()) {
        const ssize_t written = ::write(fd, content.data(), content.size());
        if (written < 0) {
          if (errno == EINTR)
            continue;
          return errno;
        }
        content.remove_prefix(static_cast<std::size_t>(written));
      }
      return 0;
    }

    int syncFile(Handle fd) {
#ifdef F_FULLFSYNC
      // A plain fsync on macOS may leave the data in the drive's cache.
      if (::fcntl(fd, F_FULLFSYNC) == 0)
        return 0;
#endif
      while (::fsync(fd) != 0) {
        if (errno != EINTR)
          return errno;
      }
      return 0;
    }

    int closeFile(Handle fd) {
      return ::close(fd) == 0 ? 0 : errno;
    }

    // A private replacement is always for the owner only; a shared one gets
    // the permission bits of the file it replaces.
    void setPermissions(Handle fd, const fs::path &target, FileAccess access) {
      if (access == FileAccess::Private) {
        ::fchmod(fd, 0600);
        return;
      }
      struct stat st {};
      if (::stat(target.c_str(), &st) == 0)
        ::fchmod(fd, st.st_mode & 07777);
    }

    // Makes the rename itself durable. Some file systems cannot sync a
    // directory; the file is already in place, so that is not a failure.
    void syncDirectory(const fs::path &dir) {
      const int fd = ::open(dir.empty() ? "." : dir.c_str(),
                            O_RDONLY | O_DIRECTORY | O_CLOEXEC);
      if (fd < 0)
        return;
      ::fsync(fd);
      ::close(fd);
    }

    // Creates one directory; one that already exists is not an error.
    int makeDirectory(const fs::path &dir, FileAccess access) {
      if (::mkdir(dir.c_str(), access == FileAccess::Private ? 0700 : 0777) == 0)
        return 0;
      if (errno == EEXIST) {
        std::error_code ec;
        if (fs::is_directory(dir, ec))
          return 0;
      }
      return errno;
    }

    // An existing file about to be opened for appending: a Private one must
    // be a regular file, not a symlink that the append would follow, and is
    // tightened to 0600 when it is looser.
    std::expected<void, std::string> checkExisting(const fs::path &file,
                                                   FileAccess      access) {
      if (access != FileAccess::Private)
        return {};
      struct stat st {};
      if (::lstat(file.c_str(), &st) != 0)
        return std::unexpected(pathToUtf8(file) + ": " + errnoText(errno));
      if (S_ISLNK(st.st_mode))
        return std::unexpected(pathToUtf8(file) + " is a symbolic link");
      if (!S_ISREG(st.st_mode))
        return std::unexpected(pathToUtf8(file) + " is not a regular file");
      if ((st.st_mode & 07777) != 0600 && ::chmod(file.c_str(), 0600) != 0)
        return std::unexpected("cannot make " + pathToUtf8(file) +
                               " private: " + errnoText(errno));
      return {};
    }

#endif

    // Creates `dir` and its missing parents; only the new ones get `access`.
    std::expected<void, std::string> makeDirectories(const fs::path &dir,
                                                     FileAccess access) {
      std::error_code ec;
      if (dir.empty() || fs::is_directory(dir, ec))
        return {};
      std::vector<fs::path> missing;
      for (fs::path p = dir; !p.empty(); p = p.parent_path()) {
        if (fs::exists(p, ec))
          break;
        missing.push_back(p);
        if (p == p.parent_path())
          break;
      }
      for (auto it = missing.rbegin(); it != missing.rend(); ++it)
        if (const int e = makeDirectory(*it, access); e != 0)
          return std::unexpected("cannot create " + it->string() + ": " +
                                 errnoText(e));
      return {};
    }

  }  // namespace

  std::optional<std::string> readFile(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
      return std::nullopt;
    std::string content((std::istreambuf_iterator<char>(in)),
                        std::istreambuf_iterator<char>());
    if (in.bad())
      return std::nullopt;
    return content;
  }

  bool writeFileAtomic(const fs::path &file, std::string_view content,
                       std::string *error, FileAccess access) {
    const auto fail = [error](std::string why) {
      if (error)
        *error = std::move(why);
      return false;
    };
    const auto resolved = resolveTarget(file);
    if (!resolved)
      return fail(resolved.error());
    const fs::path &target = *resolved;
    const fs::path  dir    = target.parent_path();
    std::error_code ec;
    if (const auto made = makeDirectories(dir, access); !made)
      return fail(made.error());

    fs::path temp;
    Handle   fd   = -1;
    int      code = EEXIST;
    for (int attempt = 0; attempt < 100 && code == EEXIST; ++attempt) {
      temp = dir / pathFromUtf8("." + pathToUtf8(target.filename()) + "." + randomSuffix());
      code = createExclusive(temp, fd, access);
    }
    if (code != 0)
      return fail("cannot create a temporary file in " + pathToUtf8(dir) + ": " +
                  errnoText(code));

    const auto discard = [&temp](Handle open) {
      if (open >= 0)
        closeFile(open);
      std::error_code ignored;
      fs::remove(temp, ignored);
    };
    setPermissions(fd, target, access);
    if (const int e = writeAll(fd, content); e != 0) {
      discard(fd);
      return fail("cannot write " + pathToUtf8(temp) + ": " + errnoText(e));
    }
    if (const int e = syncFile(fd); e != 0) {
      discard(fd);
      return fail("cannot flush " + pathToUtf8(temp) + ": " + errnoText(e));
    }
    if (const int e = closeFile(fd); e != 0) {
      discard(-1);
      return fail("cannot close " + pathToUtf8(temp) + ": " + errnoText(e));
    }
    fs::rename(temp, target, ec);
    if (ec) {
      discard(-1);
      return fail(pathToUtf8(target) + ": " + ec.message());
    }
    syncDirectory(dir);
    return true;
  }

  bool ensureFile(const fs::path &file, FileAccess access, std::string *error) {
    const auto fail = [error](std::string why) {
      if (error)
        *error = std::move(why);
      return false;
    };
    if (const auto made = makeDirectories(file.parent_path(), access); !made)
      return fail(made.error());
    Handle    fd   = -1;
    const int code = createExclusive(file, fd, access);
    if (code == EEXIST) {
      if (const auto ok = checkExisting(file, access); !ok)
        return fail(ok.error());
      return true;
    }
    if (code != 0)
      return fail("cannot create " + pathToUtf8(file) + ": " + errnoText(code));
    if (const int e = closeFile(fd); e != 0)
      return fail("cannot close " + pathToUtf8(file) + ": " + errnoText(e));
    return true;
  }

}  // namespace telnetica::config
