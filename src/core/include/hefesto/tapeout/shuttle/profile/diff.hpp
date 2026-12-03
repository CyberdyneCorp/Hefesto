// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What changed between two versions of a program profile (capability
// tapeout-shuttle-packages "Program profile format", scenario "Profile
// update"; design D5 "Staleness"): the summary shown next to stale sign-off
// results.
//
// Owner: PROFILE.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

/// Names added, removed and changed in one list of a profile, each in the
/// order of the list it comes from (the new profile for added and changed,
/// the old one for removed).
struct NamedChanges {
  std::vector<std::string> added;
  std::vector<std::string> removed;
  std::vector<std::string> changed;

  [[nodiscard]] bool empty() const noexcept { return added.empty() && removed.empty() && changed.empty(); }

  friend bool operator==(const NamedChanges&, const NamedChanges&) = default;
};

struct ProfileDiff {
  std::string id;
  std::uint32_t from_version = 0;
  std::uint32_t to_version = 0;
  NamedChanges slots;     // by slot name
  NamedChanges checks;    // by check id
  bool checks_reordered = false;  // the check ids both versions share are in another order
  NamedChanges package;   // by package path
  /// The layer lists that differ: "valid", "forbidden", "boundary",
  /// "pin_layers", "power_pins".
  std::vector<std::string> layers;
  /// The `requires` members that differ, by JSON name: "seal_ring", "fill",
  /// "lvs", "origin_zero", "dbu_0_001", "seal_ring_cell", "fill_cell",
  /// "identification_cells", "identification_option".
  std::vector<std::string> requirements;
  /// The other program members that differ, by JSON name: "pdk", "top",
  /// "metadata_schema".
  std::vector<std::string> members;

  /// True when none of the lists above has an entry.
  [[nodiscard]] bool empty() const noexcept;
  /// One line per changed part, e.g.
  ///   tinytapeout-sky130A version 7 -> 8
  ///   changed pdk, top
  ///   slots: added 8x4; changed 1x1
  ///   checks: removed klayout-offgrid
  /// or "<id> version A -> B: no change to pdk, top, slots, layers, checks,
  /// package, requires or metadata_schema".
  [[nodiscard]] std::string summary() const;

  friend bool operator==(const ProfileDiff&, const ProfileDiff&) = default;
};

/// The changes from `from` to `to` (the same program, normally a newer version).
[[nodiscard]] ProfileDiff diff_profiles(const ProgramProfile& from, const ProgramProfile& to);

}  // namespace hefesto::tapeout::shuttle
