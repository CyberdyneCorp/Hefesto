// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IHP Open-Silicon-MPW `doc/info.json` (capability tapeout-shuttle-packages
// "IHP Open-Silicon-MPW metadata"; design D6; Q-TAPEOUT-31; Open-Silicon-MPW
// @ 18b9e30f gen_structure.py):
// - merge(): an existing file is merged as the program's generator merges
//   it (`setdefault`: existing values win, unknown keys kept in their
//   order); missing keys are added in the generator's order; `pdk_version`
//   is always set from the project's PDK pin and `technology` to `IHP`;
//   the text is written with two-space indentation as Python's json.dump.
// - validate(): the repository name `IHP__<abbrev><NNNN>` with an
//   abbreviation of the profile's category table, `top_cell_name` equal to
//   the GDS top, the `release` paths naming the folders the export writes,
//   a design type with a TRL template, and the required keys.
// - propose_digits(): four random digits from an injected source (the
//   platform random source in the command), proposed, never written until
//   the user keeps them.
// Limits (Q-TAPEOUT-24): 256 KiB, nesting depth 32 (TAPEOUT-SHUTTLE-240).
//
// Owner: META.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle::ihp {

/// The prefix of an IP repository name.
inline constexpr std::string_view kRepositoryPrefix = "IHP__";

struct Limits {
  std::size_t max_bytes = 256U * 1024U;
  std::size_t max_depth = 32;
};

/// What the export knows when it writes `doc/info.json`.
struct MergeInput {
  std::string abbrev;       // "OPA"
  std::string digits;       // "1234"
  std::string design_type;  // "A"
  std::string pdk_version;  // from the project's PDK pin; empty keeps the file's value
  std::string top_cell;     // empty = <abbrev><digits>
};

/// A merged or read `doc/info.json`.
struct InfoJson {
  std::string text;  // the file as written
  std::string name;
  std::string design_type;
  std::string unique_id;
  std::string top_cell_name;
  std::string release_version;
  std::map<std::string, std::string, std::less<>> release;  // "gds", "netlist", "doc" -> path
  std::vector<std::string> missing;  // required keys absent from the file
};

/// The profile's abbreviations (every value of `ip_categories`), sorted.
[[nodiscard]] std::vector<std::string> abbreviations(const ProgramProfile& profile);

/// The TRL template kind of a design type (`trl_templates`), empty when none.
[[nodiscard]] std::string trl_kind(const ProgramProfile& profile, std::string_view design_type);

/// Reads `doc/info.json` text; TAPEOUT-SHUTTLE-240 over a limit, -241 when
/// it is not a JSON object.
[[nodiscard]] diag::Outcome<InfoJson> read(std::string_view text, const Limits& limits = {});

/// Merges `existing` (empty for none) with the generator's defaults, the
/// profile's `info_json_defaults` and `input`.
[[nodiscard]] diag::Outcome<InfoJson> merge(std::string_view existing, const MergeInput& input,
                                            const ProgramProfile& profile, const Limits& limits = {});

/// Sets one top-level key (`release.version` style paths for the nested
/// release object) and returns the new text; the value is a string, or a
/// number when `value` parses as one and the key held a number.
[[nodiscard]] diag::Outcome<InfoJson> set(std::string_view text, std::string_view key, std::string_view value,
                                          const Limits& limits = {});

/// The value of `key` (dotted for `release.*`) as text; empty when absent.
[[nodiscard]] std::string get(const InfoJson& info, std::string_view key);

/// Every rule of the requirement, in order (TAPEOUT-SHUTTLE-242..246).
[[nodiscard]] std::vector<diag::Diagnostic> validate(const InfoJson& info, std::string_view repository,
                                                     std::string_view gds_top, const ProgramProfile& profile);

/// Four decimal digits from `random` (each call gives any 32-bit value).
[[nodiscard]] std::string propose_digits(const std::function<std::uint32_t()>& random);

}  // namespace hefesto::tapeout::shuttle::ihp
