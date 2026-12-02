// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The corner table of a PDK model descriptor (capability simulation-corners
// "Corner definitions in the PDK descriptor", "Bundled corner tables";
// simulation-netlist-preparation "Simulation model descriptor in the PDK
// store"). Shared by sim/deck (ModelDescriptor::corner_table) and sim/runset
// (corner sets, run sets).
//
// Moved unchanged out of hefesto/sim/runset/corners.hpp in M9 R7 (SIMCORE,
// task 13.2); the member functions stay defined in sim/runset/corners.cpp
// with bundled_corner_table().
//
// Owner: SIMADV (the types); SIMDECK reads them through the descriptor.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hefesto::sim {

/// One section variable of a descriptor: the `.lib <file> <word>` line whose
/// word a corner selects.
struct SectionVariable {
  std::string name;                // `proc`, `mos`, `res`, ...
  std::string file;                // the library file's basename
  std::vector<std::string> words;  // every section word the file defines for it
  bool always_used = true;         // "Bundled corner tables": emitted only when the DUT uses the file
};

enum class CornerKind : std::uint8_t { process, mismatch, statistical };

struct CornerDefinition {
  std::string name;
  /// Variable -> section word; a variable left out (or `-`) takes the
  /// default corner's word.
  std::vector<std::pair<std::string, std::string>> words;
  std::vector<std::pair<std::string, std::string>> params;  // `.param` assignments
  CornerKind kind = CornerKind::process;
  /// User corners only ("User-defined corners and corner sets").
  std::optional<double> temperature;
  std::optional<double> supply;
  /// The statistical counterpart for Monte Carlo `process` and `both`
  /// (simulation-monte-carlo "Monte Carlo modes"); empty: none.
  std::string statistical;
};

struct CornerTuple {
  std::string corner;
  double temperature = 27.0;
  double supply = 1.0;
};

/// A corner set: the cartesian product corners x temperatures x supplies,
/// or an explicit tuple list (user sets).
struct CornerSetDefinition {
  std::string name;
  std::vector<std::string> corners;
  std::vector<double> temperatures;
  std::vector<double> supplies;
  std::vector<CornerTuple> tuples;  // non-empty: used instead of the product
};

struct CornerTable {
  std::string pdk;
  std::vector<SectionVariable> variables;
  std::vector<CornerDefinition> corners;
  std::vector<CornerSetDefinition> sets;
  std::string default_corner;
  std::string default_set;

  [[nodiscard]] const CornerDefinition* corner(std::string_view name) const;
  [[nodiscard]] const SectionVariable* variable(std::string_view name) const;
  [[nodiscard]] const CornerSetDefinition* set(std::string_view name) const;
  /// The corner's word for every variable, in variable order (`-` and
  /// missing variables take the default corner's word).
  [[nodiscard]] std::vector<std::pair<std::string, std::string>> words_of(const CornerDefinition& corner) const;
};

}  // namespace hefesto::sim
