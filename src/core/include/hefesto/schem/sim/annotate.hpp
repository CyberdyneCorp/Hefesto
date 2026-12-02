// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Operating-point annotation (capability schematic-simulation-integration
// "Operating-point annotation"; capability schematic-command rows `annotate`
// and `xschem annotate_op`): the values of the `spice_get_*` text tokens of
// capability schematic-symbols-and-libraries "Text substitution tokens"
// from loaded results (schem/sim/raw_data.hpp).
//
// The token texts follow the spec: engineering notation with `ev_precision`
// significant digits (schematic-netlisting "expr evaluation",
// schem::format_engineering), `0.0` for a net named `0` or `GND`
// (case-insensitive), `-` for a vector that is not in the results, and
// nothing before results are loaded. The values are view-only and never
// saved.
//
// Vector lookup (Hefesto's rule, the same in both modes of `xschem-compat`
// until the task 3.9 captures pin xschem's; proposed row R7-SCHEMSIM-1):
//   - a node voltage is the vector `v(<name>)` or `<name>`, the name of
//     "Simulator vector names", matched case-insensitively;
//   - a device current of device `d` (its path prefix, `spiceprefix` and
//     instance name, lowercased; `l` its first letter after the path) is
//     the first of `i(d)`, `d#branch`, `@d[id]`, `@d[i]`, `@l.d[id]`,
//     `@l.d[i]`, `l.d#branch` found; a parameter `p` is `@d[p]`, else
//     `@l.d[p]`;
//   - `@spice_get_node <expr>`: `<expr>` names one vector (`v(<node>)`,
//     `i(<vector>)` or a vector name, backslashes removed); arithmetic over
//     vectors is pending (task 16.2, SCHEM-SIM-02) and shows `-`.
// Annotation reads one point of the plot: point 0 of an `op` plot, else the
// point nearest to cursor B (the first such point; a plot without cursor B
// annotates nothing, SCHEM-SIM-006).
//
// Added in M9 R7 (SCHEMSIM, task 16.2). Owner: SCHEMSIM.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/schem/edit/hier_path.hpp"
#include "hefesto/schem/sim/raw_data.hpp"

namespace hefesto::schem {

struct Session;
struct Document;

/// The point of the loaded results that annotation reads.
struct OpValues {
  RawResults results;
  std::size_t point = 0;
};

/// The annotation point of `results`: point 0 of an `op` plot; otherwise
/// the point whose scale value is nearest to `cursor_b`. SCHEM-SIM-006 when
/// the plot has no points, or is not `op` and has no cursor.
[[nodiscard]] diag::Outcome<OpValues> op_values(RawResults results, std::optional<double> cursor_b = std::nullopt);

/// The value of vector `name` at the annotation point, matched as `xschem
/// raw` matches names; nullopt when the results hold no such vector.
[[nodiscard]] std::optional<double> op_value(const OpValues& values, std::string_view name);

/// What the `spice_get_*` tokens of one instance resolve against.
struct SpiceGetScope {
  /// The device name of the instance (schem::device_vector_name()).
  std::string device;
  /// The vector-name prefix of names inside the instance (`net` of
  /// `@spice_get_voltage(net)` is `<inside><net>`, else the global net
  /// `<net>`): the instance's path prefix and its `x`-prefixed name
  /// followed by `.`.
  std::string inside;
  /// The vector names of the nets on the symbol's pins, in pin order (an
  /// empty name: an unconnected pin).
  std::vector<std::string> pin_nets;
};

/// The text of the token `name` (without its `@`: `spice_get_voltage`,
/// `spice_get_voltage(out)`, `spice_get_current_gm`, `#1:spice_get_voltage`,
/// `spice_get_node i(\@m.xm1.m1[id])` ...), or nullopt when `name` is not a
/// `spice_get_*` token. `values` null: nothing is loaded and the text is
/// empty. `precision`: the `ev_precision` setting.
[[nodiscard]] std::optional<std::string> spice_get_text(const OpValues* values, std::string_view name,
                                                        const SpiceGetScope& scope, int precision = 4);

/// The scope of instance `instance` of `document`, the schematic shown at
/// `path`: its device name, the prefix inside it, and its pin nets resolved
/// by schem::vector_name() (globals by their own name).
[[nodiscard]] SpiceGetScope spice_get_scope(const Session& session, const HierPath& path, const Document& document,
                                            std::size_t instance);

}  // namespace hefesto::schem
