// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the "digital" area (see diag/area_codes.hpp;
// openspec/changes/m10-digital-flow/design.md D19): every DIGITAL-BLOCK,
// -PLACE, -CONFIG, -RUN, -RESULT and -EXPORT code of the change. Codes raised
// by a Q-DIGITAL row take that row's number in their group; the others are
// numbered from 001. A code whose default severity is `error` may be raised
// as a warning where the spec says so (DIGITAL-BLOCK-017 for a version
// mismatch of the same PDK). Never renumber or reuse a code once released.
// After a change regenerate docs/diagnostics/codes/digital.md with
// `hefesto-cli --diagnostic-codes=digital`.
//
// Owner: SCAFFOLD (rows refined by each workstream).

#include "diag/area_codes.hpp"
#include "diag/sorted_codes.hpp"

namespace hefesto::diag::area_codes {

namespace {

using enum Severity;

constexpr CodeInfo kRows[] = {
    // BLOCK / IMPORT (capability digital-flow-block-import).
    CodeInfo{"DIGITAL-BLOCK-001", error, "The block source has no LEF view; a block needs one, so nothing is imported."},
    CodeInfo{"DIGITAL-BLOCK-002", error, "A block manifest is invalid (not JSON, a grammar violation, an unknown member) or has a newer format version than this build reads."},
    CodeInfo{"DIGITAL-BLOCK-003", error, "A block manifest names a path that is absolute, contains `..` or leaves the block folder; the block is not loaded and the file is not read."},
    CodeInfo{"DIGITAL-BLOCK-004", warning, "The block has a LEF view but no GDS view: it is imported abstract-only, and GDS and macro export are refused while it is present."},
    CodeInfo{"DIGITAL-BLOCK-005", error, "The LEF view has no MACRO named like the block (consistency check 1)."},
    CodeInfo{"DIGITAL-BLOCK-006", error, "The GDS view has no top structure named like the block (consistency check 2)."},
    CodeInfo{"DIGITAL-BLOCK-007", warning, "The views of a block disagree (consistency checks 3 to 5: design names, GDS box beyond the LEF box, LEF pins missing from a netlist)."},
    CodeInfo{"DIGITAL-BLOCK-008", error, "An edit of a cell of an imported block was refused: block cells are read-only."},
    CodeInfo{"DIGITAL-BLOCK-009", warning, "A stored block view no longer matches the SHA-256 recorded in its manifest."},
    CodeInfo{"DIGITAL-BLOCK-010", warning, "A MACROS entry path uses a LibreLane preprocessor expression other than `dir::`; the view is skipped."},
    CodeInfo{"DIGITAL-BLOCK-011", error, "Importing and updating blocks, and writing PDN_MACRO_CONNECTIONS entries, are available only in the desktop app on Linux and macOS."},
    CodeInfo{"DIGITAL-BLOCK-012", warning, "A project cell file has the name of a block; the block is used and the file is ignored."},
    CodeInfo{"DIGITAL-BLOCK-013", error, "The block name is not a Verilog identifier of at most 128 bytes, names no block of the project, or names a block that already exists; or a corner key or stored file name is invalid or collides with another."},
    CodeInfo{"DIGITAL-BLOCK-014", error, "A block update was stopped (a consistency check failed or the source is unreachable); the block is unchanged."},
    CodeInfo{"DIGITAL-BLOCK-015", warning, "A LEF pin has no matching GDS label; its port labels were created from the LEF port geometry."},
    CodeInfo{"DIGITAL-BLOCK-016", warning, "A block subcell clashes with a same-named cell of different content; the block stays in its abstract representation."},
    CodeInfo{"DIGITAL-BLOCK-017", error, "The block was hardened for another PDK (refused) or, as a warning, for another version of the project's PDK."},
    CodeInfo{"DIGITAL-BLOCK-018", error, "A block input limit was reached; the operation stopped and nothing was written."},
    // PLACE (capability digital-flow-mixed-signal).
    CodeInfo{"DIGITAL-PLACE-001", error, "The placement position is not on the manufacturing grid; the nearest positions below and above are named."},
    CodeInfo{"DIGITAL-PLACE-002", error, "Unknown placement orientation (expected a DEF orientation or a MACROS alias)."},
    CodeInfo{"DIGITAL-PLACE-003", warning, "Parent paint on a routing layer lies inside the placement halo of a block instance."},
    CodeInfo{"DIGITAL-PLACE-004", warning, "A supply pin of a block instance is not connected to any parent net."},
    CodeInfo{"DIGITAL-PLACE-005", error, "A supply pin of a block instance is connected to another net than its supply map names."},
    CodeInfo{"DIGITAL-PLACE-006", error, "Two supply nets are shorted through a block instance's supply pins."},
    CodeInfo{"DIGITAL-PLACE-007", warning, "The connections of a block instance may have changed after a block update (pins added, removed or moved)."},
    CodeInfo{"DIGITAL-PLACE-031", warning, "A block instance has unequal numbers of power and ground pins; each extra pin is paired with the last pin of the other kind in its PDN_MACRO_CONNECTIONS entries."},
    CodeInfo{"DIGITAL-PLACE-034", error, "A supply strap would need a bend; only straight straps are drawn."},
    // CONFIG (capability digital-flow-run).
    CodeInfo{"DIGITAL-CONFIG-001", error, "A LibreLane configuration file cannot be parsed."},
    CodeInfo{"DIGITAL-CONFIG-002", warning, "The design folder holds several configuration files; one must be chosen."},
    CodeInfo{"DIGITAL-CONFIG-003", error, "A configuration value has the wrong type for its variable."},
    CodeInfo{"DIGITAL-CONFIG-004", warning, "A configuration key is not a variable of the tested LibreLane version."},
    CodeInfo{"DIGITAL-CONFIG-028", warning, "The configuration uses a construct outside the supported YAML subset (or is Tcl); it opens read-only and stays launchable."},
    CodeInfo{"DIGITAL-CONFIG-057", error, "The configuration has no such key (`flow config get`, or a missing parent of an edited key)."},
    CodeInfo{"DIGITAL-CONFIG-058", error, "A new flow design was refused: the folder already holds a configuration file."},
    // RUN (capability digital-flow-run).
    CodeInfo{"DIGITAL-RUN-001", error, "Running the flow is available only in the desktop app on Linux and macOS."},
    CodeInfo{"DIGITAL-RUN-002", error, "The LibreLane installation is unusable (not found, not executable, or its version query failed)."},
    CodeInfo{"DIGITAL-RUN-003", warning, "The LibreLane version is not in Hefesto's tested set."},
    CodeInfo{"DIGITAL-RUN-004", error, "The chosen PDK variant or standard-cell library is not installed in the PDK store."},
    CodeInfo{"DIGITAL-RUN-005", warning, "The PDK store's open_pdks commit differs from the one the LibreLane version expects; both are recorded."},
    CodeInfo{"DIGITAL-RUN-006", error, "A run is already active on this design (or the global run limit is reached)."},
    CodeInfo{"DIGITAL-RUN-007", error, "Running the flow needs the user's consent for this installation and design."},
    CodeInfo{"DIGITAL-RUN-008", error, "Hefesto refuses to start the flow as the root user."},
    CodeInfo{"DIGITAL-RUN-009", error, "A headless flow run needs `--allow-external-flow`; no process was started."},
    CodeInfo{"DIGITAL-RUN-010", error, "A run cannot be resumed with another LibreLane version or PDK than it started with."},
    CodeInfo{"DIGITAL-RUN-011", warning, "A rerun differs from the recorded run (inputs, configuration, version or PDK); the differences are listed."},
    CodeInfo{"DIGITAL-RUN-018", error, "A flow input limit was reached; the operation stopped."},
    CodeInfo{"DIGITAL-RUN-024", warning, "The login environment could not be captured; the app's environment is used."},
    CodeInfo{"DIGITAL-RUN-025", error, "The chosen PDK version is not the enabled version in the PDK store."},
    CodeInfo{"DIGITAL-RUN-012", info, "A note about a flow run: its tag and directory at launch, its steps and status in a headless run, or a warning confirmed by `--allow-external-flow`."},
    // RESULT (capability digital-flow-results).
    CodeInfo{"DIGITAL-RESULT-001", error, "A run report is malformed; it is shown as unavailable and the other reports still load."},
    CodeInfo{"DIGITAL-RESULT-002", warning, "A report coordinate is off the manufacturing grid; it was rounded (one warning per report)."},
    CodeInfo{"DIGITAL-RESULT-003", warning, "A violation has no layout location (the run has no final DEF)."},
    CodeInfo{"DIGITAL-RESULT-004", warning, "The compared runs belong to different designs."},
    CodeInfo{"DIGITAL-RESULT-018", error, "A results input limit was reached; what was read before is kept and marked truncated."},
    CodeInfo{"DIGITAL-RESULT-029", info, "Layout comparison of runs is not available yet."},
    // EXPORT (capability digital-flow-mixed-signal).
    CodeInfo{"DIGITAL-EXPORT-001", error, "The cell contains a block without a GDS view; macro export is refused."},
    CodeInfo{"DIGITAL-EXPORT-002", error, "A pre-export pin check failed; nothing was exported."},
    CodeInfo{"DIGITAL-EXPORT-003", error, "The cell has no non-supply ports; a macro needs at least one."},
    CodeInfo{"DIGITAL-EXPORT-004", warning, "A pre-export pin check reported a warning."},
    CodeInfo{"DIGITAL-EXPORT-005", error, "The macro output folder already exists."},
    CodeInfo{"", error, ""},  // end marker (an array needs one element); dropped by sorted_codes
};

constexpr auto kTable = sorted_codes(kRows);
static_assert(unique_codes(kTable), "a DIGITAL- code is declared twice");

}  // namespace

std::span<const CodeInfo> digital() noexcept {
  return kTable;
}

}  // namespace hefesto::diag::area_codes
