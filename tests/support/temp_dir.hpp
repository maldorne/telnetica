#pragma once

#include <filesystem>
#include <random>
#include <string>
#include <system_error>

namespace test_support {

  // A fresh directory under the system temporary directory, removed with
  // everything in it when the test ends.
  class TempDir {
  public:
    TempDir() {
      std::random_device random;
      path_ = std::filesystem::temp_directory_path() /
              ("telnetica-test-" + std::to_string(random()) +
               std::to_string(random()));
      std::filesystem::create_directories(path_);
    }

    ~TempDir() {
      std::error_code ignored;
      std::filesystem::remove_all(path_, ignored);
    }

    TempDir(const TempDir &)            = delete;
    TempDir &operator=(const TempDir &) = delete;

    const std::filesystem::path &path() const {
      return path_;
    }

    std::filesystem::path operator/(const std::string &name) const {
      return path_ / name;
    }

  private:
    std::filesystem::path path_;
  };

}  // namespace test_support
