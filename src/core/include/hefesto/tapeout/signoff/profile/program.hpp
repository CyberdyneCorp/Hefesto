// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The checklist's view of a program profile (capability
// tapeout-signoff-checklist "Checklist profiles"; openspec/changes/
// m13-tapeout-signoff/design.md D4, tasks.md 18.1; Q-TAPEOUT-27, -65,
// -320). The program profile model and its reader belong to
// m13-tapeout-shuttle (hefesto/tapeout/shuttle/profile/), used read-only:
// a program profile is read by shuttle::read_profile or found in the
// shuttle's profile registry, and mapped here to the ChecklistProfile the
// run reads.
//
// The mapping (Q-TAPEOUT-320):
// - id, version, title, PDK family, variants and version pins; slots (a
//   slot without a size keeps 0, its generator kept); the top rule (the
//   first literal name of a literal rule); valid and forbidden layers as
//   "layer/datatype" when the numbers are given, else the name; pin layers
//   by name; the power pins that are not optional; the required flags (the
//   first seal ring and fill cell pattern).
// - each program check to a checklist item: the program check ids of the
//   table in program.cpp map to the checklist's stable ids (e.g.
//   `boundary-check` to `boundary`, `layer-check` to `layers`); a check
//   with a KLayout deck becomes `klayout:<id>` with its deck path and `-rd`
//   variables in file order; any other check keeps its id, program name and
//   external link. Severity `error` is blocking, `warning` is warning; the
//   waivable flag is the program's. A second check mapping to an id
//   already taken is left out.
// - `seal-ring`, `fill` and `lvs` are added when the program requires them
//   and lists no check for them.
// - the checklist's optional fields (`manufacturing_grid_nm`, `seal_ring`,
//   `pin_template`, `cell_names`, and a check's `title`, `category`,
//   `optional`, `informational`) are read from the program file's unknown
//   members (ProgramProfile::extra), which the shuttle reader keeps.
//
// Owner: MODEL (m13-tapeout-signoff round 3).

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"

namespace hefesto::tapeout::signoff {

/// The checklist item id of a program check id (`boundary-check` ->
/// `boundary`), or the id unchanged when the table has none.
[[nodiscard]] std::string checklist_item_id(std::string_view program_check_id);

/// Maps a program profile to the checklist profile (Q-TAPEOUT-320) and
/// validates the result (TAPEOUT-SIGNOFF-004..007).
[[nodiscard]] diag::Outcome<ChecklistProfile> from_program_profile(const shuttle::ProgramProfile& program);

/// A program profile found by id, with the text it was read from (kept as
/// the run's profile.json).
struct ProgramProfileText {
  ChecklistProfile profile;
  std::string json;
};

/// The built-in program profile (shuttle::embedded_profiles) whose id or
/// alias is `id_or_alias`, mapped; nullopt when there is none.
[[nodiscard]] std::optional<diag::Outcome<ProgramProfileText>> find_builtin_program_profile(std::string_view id_or_alias);

/// The ids of the built-in program profiles, sorted.
[[nodiscard]] std::vector<std::string> builtin_program_profile_ids();

/// Reads a program profile file's text with the shuttle reader and maps it.
[[nodiscard]] diag::Outcome<ChecklistProfile> parse_program_profile(std::string_view json);

/// True when `json` is a program profile file rather than a checklist
/// profile file: its root has a `package` member, which every program
/// profile has, and no check is written in the checklist's format (a
/// `deck`, an object of `variables`, or the severity `blocking`).
[[nodiscard]] bool is_program_profile_text(std::string_view json);

}  // namespace hefesto::tapeout::signoff
