// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The profile registry (Q-TAPEOUT-22; design D4): merges profile sources.
// For each id the highest version wins; between equal versions the
// higher-priority origin wins (project, then catalog, then built-in), and
// between equal origins the source added first. The winner's source is kept
// for display. find() takes an id or an alias.
//
// Owner: PROFILE.

#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"

namespace hefesto::tapeout::shuttle {

/// A profile found by the registry with the reference of its source.
struct ResolvedProfile {
  ProgramProfile profile;
  ProfileRef ref;
};

class ProfileRegistry {
 public:
  void add(std::unique_ptr<ProfileSource> source);

  /// The winning profile of every id, sorted by id.
  [[nodiscard]] std::vector<ProfileRef> list() const;
  /// The winning profile whose id is `id_or_alias`, else whose alias is;
  /// TAPEOUT-SHUTTLE-113 naming the name when there is none.
  [[nodiscard]] diag::Outcome<ResolvedProfile> find(std::string_view id_or_alias) const;
  /// The sources' diagnostics, then one TAPEOUT-SHUTTLE-116 warning per
  /// alias ignored because it names another winning profile's id or an
  /// alias already taken.
  [[nodiscard]] std::vector<diag::Diagnostic> diagnostics() const;

 private:
  struct Winner {
    ProfileRef ref;
    const ProfileSource* source = nullptr;
  };
  [[nodiscard]] std::vector<Winner> winners() const;

  std::vector<std::unique_ptr<ProfileSource>> sources_;
};

/// A registry with the built-in profiles and, when `project_dir` is not
/// empty, the project's own profiles.
[[nodiscard]] ProfileRegistry default_registry(const std::filesystem::path& project_dir = {},
                                               const pdk::Catalog* catalog = nullptr);

}  // namespace hefesto::tapeout::shuttle
