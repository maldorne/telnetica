#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "core/config/problem.hpp"

namespace telnetica::config {

  // A saved MUD. `id` names its file (muds/<id>.toml) and never changes,
  // even when the MUD is renamed. Passwords are never part of it.
  struct Mud {
    std::string   id;
    std::string   name;
    std::string   host;
    std::uint16_t port     = 4000;
    std::string   encoding = "utf-8";
    std::string   preset;  // reserved: per-MUD theme, Phase 2
    std::string   notes;
    bool operator==(const Mud &) const = default;
  };

  enum class MudError : std::uint8_t {
    EmptyName,
    DuplicateName,
    NotFound,
    WriteFailed
  };

  // Lower-case ASCII letters, digits and single dashes, from any name:
  // "Ñandú MUD!" -> "nandu-mud". May be empty.
  std::string slugify(std::string_view text);

  // A file name for a new MUD called `name`: its slug ("mud" when empty),
  // with -2, -3, ... added until `taken` says no.
  std::string makeMudId(std::string_view                             name,
                        const std::function<bool(std::string_view)> &taken);

  // The saved MUDs in one directory, sorted by name ignoring case and
  // accents. Names are unique the same way. The last removed MUD can be
  // restored until the next removal.
  class MudLibrary {
  public:
    explicit MudLibrary(std::filesystem::path dir);

    // Reads every *.toml file. Files that cannot be used are reported, left
    // out of the list, and their ids kept so nothing overwrites them.
    std::vector<ConfigProblem> load();

    const std::vector<Mud> &muds() const {
      return muds_;
    }

    const Mud *find(std::string_view id) const;
    const Mud *findByName(std::string_view name) const;

    // Saves a new MUD (its `id` is ignored) and returns the id given to it.
    std::expected<std::string, MudError> add(Mud mud);

    // Saves changes to the MUD with the same id.
    std::expected<void, MudError> update(const Mud &mud);

    std::expected<void, MudError> remove(std::string_view id);

    bool canUndo() const {
      return removed_.has_value();
    }

    // Restores the last removed MUD; returns its id.
    std::expected<std::string, MudError> undoRemove();

  private:
    std::filesystem::path fileFor(std::string_view id) const;
    bool                  taken(std::string_view id) const;
    bool                  nameTaken(std::string_view name,
                                    std::string_view exceptId) const;
    bool                  write(const Mud &mud) const;
    void                  sort();

    std::filesystem::path              dir_;
    std::vector<Mud>                   muds_;
    std::set<std::string, std::less<>> reserved_;
    std::optional<Mud>                 removed_;
  };

}  // namespace telnetica::config
