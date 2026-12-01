// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `schematic <file>` circuit source (capability
// simulation-netlist-preparation "Circuit sources"; capability
// schematic-simulation-integration "Schematic circuit source"; design D11,
// D17). Internal to hefesto_core: sim::prepare() calls prepare_schematic(),
// and `schematic simulate` (schem/cmd) calls prepare_schematic_deck() with
// the deck it built in the session's netlist environment.
//
// The schematic is the complete testbench, as in xschem: schem::build_deck
// netlists it in memory (`hier` mode), translates its `.control` blocks,
// resolves its `.include`/`.lib` paths and applies the Q-SCHEM-53 driver
// check rule (a run that failed only by the net driver check still gives a
// deck; any other netlist error gives none, SCHEM-SIM-004). The deck is then
// a raw deck: a Testbench of Kind::raw whose lines are the deck's (keeping
// the testbench's name, pdk, corner and model lines) goes through
// sim::prepare, so validation and sanitisation are those of the raw path.
// `.control` blocks are allowed without allowControl (the forbidden commands
// stay refused). PreparedDeck::names stays empty: schematic probes use
// schem::vector_name.
//
// Added in M9 R5 (SCHEMSIM, task 16.1). Owner: SCHEMSIM.

#pragma once

#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/schem/sim/deck.hpp"
#include "hefesto/sim/deck/deck.hpp"

namespace hefesto::sim {

/// The lines of a deck text: split at `\n`; a final `\n` ends the last line.
[[nodiscard]] std::vector<std::string> deck_lines(std::string_view text);

/// The raw testbench `deck` becomes for `testbench` (a schematic source).
[[nodiscard]] Testbench schematic_raw_testbench(const Testbench& testbench, const schem::Deck& deck);

/// Prepares a schematic deck built by the caller through the raw path; the
/// deck's own diagnostics (netlister warnings, SCHEM-SIM-002) come first in
/// PreparedDeck::diagnostics. A refusal of the raw path fails with its
/// diagnostic.
[[nodiscard]] diag::Outcome<PreparedDeck> prepare_schematic_deck(const Testbench& testbench, const schem::Deck& deck,
                                                                 const DeckContext& context);

/// The `schematic <file>` source: the file (relative to DeckContext::base_dir)
/// is the open document of that path in the editor's schematic session, with
/// its unsaved edits, else it is read through DeckContext::files. It is
/// netlisted with the session's search path over DeckContext::files and no
/// Tcl bridge (`tcleval` values give `?`; `schematic simulate` builds its
/// deck in the session environment instead). SIM-DECK-013 without an editor
/// or a file system; SIM-DECK-001 when the file cannot be read.
[[nodiscard]] diag::Outcome<PreparedDeck> prepare_schematic(const Testbench& testbench, const DeckContext& context);

}  // namespace hefesto::sim
