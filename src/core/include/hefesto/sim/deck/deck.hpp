// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Deck preparation (openspec/changes/m9-lvs-simulation design.md D11, D18,
// "Area contracts" SIMDECK; capability simulation-netlist-preparation):
// circuit sources, testbench composition, model descriptors, sanitisation
// and the deck limits.
//
// M9 R2 (task 13.1) implements the `spice` (the spec's `netlist <file>`) and
// `raw` (the spec's `none`) sources, all additive:
//   - `spice`: the file is read, its `.include` files are inlined, and the
//     deck is composed as "Testbench composition" orders it (title,
//     options, temp, params, model lines, DUT text, `Xdut`, stimuli, extra
//     lines, `.save`, analyses from Testbench::lines, `.end`);
//   - `raw`: Testbench::lines is the whole deck; its `.include` files are
//     inlined and nothing else changes apart from sanitisation;
//   - every deck is validated and sanitised ("Deck validation and
//     sanitisation", Q-SIM-9), checked against DeckLimits ("Deck limits",
//     Q-SIM-25), and delivered as lines of at most 65535 bytes ("Deck
//     delivery") with its SHA-256.
// Includes are inlined (between `* hefesto include <path>` and
// `* hefesto end include` comments) so that sanitisation sees every line
// the engine parses and a stored deck re-runs identically. `.lib` lines are
// left to the model descriptors (task 13.2). The layout and schematic
// sources (task 13.4) and ModelDescriptor::load (task 13.2) are implemented
// (CORE-NOTIMPL-009 is retired, M9 round 11).
//
// M9 R2 fix pass (review of PR #132): a raw deck's first line is its title
// and is neither inlined nor sanitised (ngspice never parses it); a deck
// line holding a newline, carriage return or NUL is refused (SIM-DECK-015)
// before sanitisation, so the deck hash covers what the engine parses; a
// relative `.lib <file> <section>` is made absolute against the directory
// of the file that holds it, and a `.lib` file outside the PDK store is
// refused (SIM-DECK-016) until task 13.2 inlines and sanitises libraries;
// includes are counted (SIM-DECK-014); a comment line longer than the
// delivery limit is cut, not continued; the limits are checked
// (SIM-DECK-017: zero or above twice the default) instead of clamped.
//
// M9 R5 (task 13.4): the `layout <cell>` source (src/sim/deck/layout_dut.cpp,
// layout_source.cpp): ensure_extracted, `extresist` in mode rc, the
// netlister's render_with_map with the simulation settings passed by value,
// case-collision renames (Q-SIM-6), `mm_ok=1` on sg13g2 MOS instances under
// a mismatch Monte Carlo mode (D-23), and the net-name map (layout_name
// from sim::node_name at each entry's point, design D4). Additive:
// DeckContext::magic_compat, PreparedDeck::dut.
//
// M9 R7 (SIMCORE, tasks 13.1 and 13.2): ModelDescriptor::load gives the
// bundled descriptors of sky130A/B, gf180mcuC/D and sg13g2 (model root, model
// lines, init commands, OSDI modules, the corner table); model_lines_at and
// model_dir place them under a PDK root; engine_init_commands is what the
// engine gets before a deck (`set ngbehavior=<v>` exactly once). Include and
// `.lib` files resolve by "Model library resolution": `$PDK_ROOT` and
// `$PDKPATH` from the PDK store, any other `$VAR` refused (SIM-DECK-023), a
// relative file next to the including file, then in the descriptor's model
// folder, then in the project folder. A schematic source's deck comments
// out a file reference that resolves nowhere, with the warning SIM-DECK-024.
// An analysis command inside a `.control` section the deck keeps counts as
// the deck's analysis. Additive: ModelLine, the ModelDescriptor fields
// after `corners`, DeckContext::schematic_source.
//
// Hook R2 of m10-reliability (openspec/changes/m10-reliability design D3,
// D10), additive: DeckContext::dut_post_processor (empty by default, so
// every existing deck is unchanged) lets `irdrop -source cosim -prepare`
// replace a layout DUT's supply nets by their analysis networks.
//
// Owner: SIMDECK.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/schem/cmd/session_environment.hpp"
#include "hefesto/schem/sim/deck.hpp"
#include "hefesto/sim/corner_table.hpp"
#include "hefesto/sim/probe/net_name_map.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::platform {
class FileSystem;
}

namespace hefesto::extract {
struct RunRequest;
}

namespace hefesto::sim {

/// Deck caps of design D18 (Q-SIM-25): settings that may be lowered, never
/// raised past twice the default.
inline constexpr std::size_t kMaxPreparedDeckBytes = std::size_t{256} << 20;  // 256 MiB
inline constexpr std::size_t kMaxDeckIncludeDepth = 32;
/// Added in the M9 R2 fix pass: files one deck may include in all, as
/// LVS-READ-025 counts them (standing rule on crafted-input limits).
inline constexpr std::size_t kMaxDeckIncludes = 65536;
/// Added in M9 R5: net-name map entries (and subcircuit instances visited
/// to make them) of one layout DUT, SIM-DECK-022 (standing rule on
/// crafted-input limits, 2026-11-25).
inline constexpr std::size_t kMaxNetMapEntries = std::size_t{1} << 22;  // 4 194 304

enum class ParasiticMode : std::uint8_t { none, c, rc };

/// Added in M9 R4 (SIMCMD): the settings of a testbench that only the `sim`
/// command reads (analyses as typed, save mode, supplies, sweeps, DOE,
/// corner sets, Monte Carlo); defined in hefesto/sim/cmd/testbench_state.hpp.
struct TestbenchExtras;

/// Added in M9 R2: the deck caps in use. Each may be lowered, or raised up
/// to twice its default (design D18).
struct DeckLimits {
  std::size_t max_deck_bytes = kMaxPreparedDeckBytes;
  /// Levels of files, the top file (the raw deck, or a spice source's DUT
  /// file) being level 1, as LVS counts them.
  std::size_t max_include_depth = kMaxDeckIncludeDepth;
  std::size_t max_includes = kMaxDeckIncludes;  // Added in the M9 R2 fix pass
  std::size_t max_map_entries = kMaxNetMapEntries;  // Added in M9 R5
};

/// Added in the M9 R2 fix pass (replaces `clamped`): SIM-DECK-017 when a
/// limit is zero or above twice its default.
[[nodiscard]] diag::Status check_limits(const DeckLimits& limits);

/// Added in M9 R2: "Testbench composition": DUT port `port` is bound to
/// testbench node `node`.
struct PortBinding {
  std::string port;
  std::string node;
};

/// Added in M9 R2: "Stimulus definitions". A name starting with `V` is a
/// voltage source, with `I` a current source.
struct Stimulus {
  enum class Kind : std::uint8_t { dc, pulse, sin, pwl };
  std::string name;
  std::string plus;
  std::string minus;
  Kind kind = Kind::dc;
  /// dc: v; pulse: v1 v2 td tr tf pw per; sin: vo va freq [td [theta
  /// [phase]]]; pwl: t1 v1 t2 v2 ...
  std::vector<double> values;
  std::optional<double> ac_magnitude;
  std::optional<double> ac_phase;
};

/// The source line `<name> <n+> <n-> <text>`, numbers in `%.12g`; an error
/// naming the source (SIM-DECK-010) when it is invalid.
[[nodiscard]] diag::Outcome<std::string> stimulus_line(const Stimulus& stimulus);

/// "Circuit sources": `layout <cell>`, `schematic <file>`, `spice <file>`
/// or `raw`.
struct CircuitSource {
  enum class Kind : std::uint8_t { layout, schematic, spice, raw };
  Kind kind = Kind::spice;
  std::string name;  // the cell (layout) or the file (schematic, spice); empty for raw
  ParasiticMode parasitics = ParasiticMode::none;  // layout only
};

struct Testbench {
  std::string name;
  CircuitSource dut;
  std::string pdk;
  std::string corner;
  /// raw: the whole deck. spice: the analysis lines (M9 R2: they follow the
  /// `.save` line, as "Testbench composition" orders them).
  std::vector<std::string> lines;

  // Added in M9 R2 (task 13.1), for the spice source:
  std::string subckt;                                   // the DUT `.subckt` in the file
  std::vector<PortBinding> bindings;
  std::vector<std::string> options;                     // `.option` texts, in insertion order
  std::optional<double> temperature;                    // `.temp`
  std::vector<std::pair<std::string, double>> params;   // corner parameters (sorted when written)
  std::vector<Stimulus> stimuli;
  std::vector<std::string> extra_lines;
  std::vector<std::string> saves;                       // one `.save` line; empty: none
  /// "Deck validation and sanitisation": keep `.control` sections (the
  /// forbidden commands stay rejected).
  bool allow_control = false;

  // Added in M9 R4 (SIMCMD):
  /// The model lines of the PDK descriptor ("Model library resolution"):
  /// a spice source writes them after the `.param` lines, a raw deck right
  /// after its title line.
  std::vector<std::string> model_lines;
  /// The `sim` command's own settings, shared and immutable: a copy of the
  /// testbench (an undo snapshot) shares them until a command replaces them.
  std::shared_ptr<const TestbenchExtras> extras;
};

/// Added in M9 R7: one model-line template of a descriptor, `.include
/// <file>` or `.lib <file> <section word of variable>`.
struct ModelLine {
  bool include = false;
  std::string file;      // relative to the descriptor's model root
  std::string variable;  // `.lib` only: the section variable (`proc`, `mos`, ...)

  friend bool operator==(const ModelLine&, const ModelLine&) = default;
};

/// "Simulation model descriptor in the PDK store".
struct ModelDescriptor {
  std::string pdk;
  std::vector<std::string> init_commands;   // "PDK initialisation commands"
  std::vector<std::string> model_libraries;  // "Model library resolution": model files, relative to the model root
  std::vector<std::string> corners;          // the corner names, in table order

  // Added in M9 R7 (task 13.2):
  std::string variant;                 // the PDK folder below a PDK root (`sky130A`, `ihp-sg13g2`)
  std::string model_root;              // relative to the variant folder (`libs.tech/combined`)
  std::vector<ModelLine> model_lines;  // in deck order
  std::string default_corner;
  std::vector<std::string> osdi;  // the OSDI modules the worker must have
  std::string version;            // the descriptor version job.json records
  /// The corner table (simulation-corners "Bundled corner tables"); nullopt
  /// for a descriptor without one.
  std::optional<CornerTable> corner_table;

  /// The bundled descriptor of `pdk`: sky130A, sky130B, gf180mcuC,
  /// gf180mcuD, sg13g2 (also `ihp-sg13g2`). SIM-DECK-025 for another name.
  [[nodiscard]] static diag::Outcome<ModelDescriptor> load(std::string_view pdk);
};

/// Added in M9 R7: `<root>/<variant>/<model root>`.
[[nodiscard]] std::string model_dir(const ModelDescriptor& descriptor, std::string_view root);

/// Added in M9 R7: the model lines of `descriptor` at `corner` (its default
/// corner when empty or unknown) with their files below `model_dir(root)`,
/// each path quoted. A `.lib` line is written only for a variable the table
/// marks always used ("Bundled corner tables"). Empty when one of those
/// files is missing there.
[[nodiscard]] std::vector<std::string> model_lines_at(const ModelDescriptor& descriptor, platform::FileSystem& files,
                                                      std::string_view root, std::string_view corner);

/// Added in M9 R14 (row R14-SIM-3): the `.lib` line of an optional section
/// variable (one the table does not mark always used) at a corner, with the
/// device names (`.subckt` and `.model`, lower case, sorted) its section
/// defines, read from the PDK store with what the section includes.
struct OptionalModelLine {
  std::string line;
  std::vector<std::string> names;
};

/// Added in M9 R14: the optional variables of `descriptor` at `corner` whose
/// file is below `model_dir(root)` and whose section defines a device name
/// (optional_models.cpp). Bounded: 8 include levels, 64 files, 16 MiB per
/// file.
[[nodiscard]] std::vector<OptionalModelLine> optional_model_lines_at(const ModelDescriptor& descriptor,
                                                                     platform::FileSystem& files,
                                                                     std::string_view root, std::string_view corner);

/// Added in M9 R14: the lines of `optional` whose devices an element card of
/// `deck_lines` names ("Bundled corner tables": the optional variables when
/// the testbench uses those devices), in `optional`'s order.
[[nodiscard]] std::vector<std::string> used_model_lines(const std::vector<OptionalModelLine>& optional,
                                                        const std::vector<std::string>& deck_lines);

/// Added in M9 R7: "PDK initialisation commands": the descriptor's commands
/// in order without its `set ngbehavior=` lines, then `set ngbehavior=<v>`
/// once: the descriptor's last value, or `hsa`.
[[nodiscard]] std::vector<std::string> engine_init_commands(const ModelDescriptor& descriptor);

/// Added in M9 R7: every descriptor command is `set`, `unset` or `option`;
/// SIM-DECK-026 `PDK descriptor command not allowed: <cmd>` otherwise.
[[nodiscard]] diag::Status check_descriptor_commands(const ModelDescriptor& descriptor);

/// Added in M9 R11 (row R11-SIM-6): the simulation descriptor a PDK
/// version may ship, relative to a variant folder (a JSON object whose
/// optional `initCommands` is an array of strings).
inline constexpr std::string_view kDescriptorFile = "libs.tech/hefesto/simulation.json";
/// Added in M9 R11: the largest descriptor file read (a crafted-input limit,
/// both modes).
inline constexpr std::size_t kMaxDescriptorBytes = std::size_t{1} << 20;

/// Added in M9 R11 ("PDK initialisation commands": rejected when the PDK is
/// imported): reads `<variant_dir>/<kDescriptorFile>` when it exists and
/// checks its commands with check_descriptor_commands (SIM-DECK-026).
/// SIM-DECK-027 `PDK descriptor <path> is malformed: <reason>` when it is not
/// a JSON object with an array of strings `initCommands`, or is larger than
/// kMaxDescriptorBytes. Done when the file does not exist.
[[nodiscard]] diag::Status check_descriptor_file(platform::FileSystem& files, const std::filesystem::path& variant_dir);

/// Added for m10-reliability (hook R2, openspec/changes/m10-reliability
/// design D3, D10): what a DUT post-processor gives back: the DUT text that
/// replaces the layout netlist's, and net-name map entries to add.
struct DutReplacement {
  std::vector<std::string> lines;
  std::vector<NetNameEntry> entries;
};

/// Added for m10-reliability (hook R2): called by a `layout <cell>` source
/// with the DUT text (after the case-collision renames and the mismatch
/// flag, before composition) and its net-name map. An error fails the
/// preparation.
using DutPostProcessor =
    std::function<diag::Outcome<DutReplacement>(const std::vector<std::string>& dut_lines, const NetNameMap& names)>;

struct DeckContext {
  platform::FileSystem* files = nullptr;   // includes and the PDK store; required
  std::string pdk_store;                   // the PDK store root
  editor::EditorState* editor = nullptr;   // required for layout and schematic sources
  // Added in M9 R2:
  std::string base_dir;                    // relative spice files and raw-deck includes
  DeckLimits limits;
  // Added in M9 R5 (task 13.4): the session's magic-compat setting, passed
  // to extraction, `extresist` and the node naming of a layout DUT.
  bool magic_compat = true;
  // Added in the M9 R5 fix pass (review of PR #155):
  /// The base request of a layout DUT's extraction, as the `extract` command
  /// builds it: the subtree loader (unread subcells are read), the session
  /// clock and the `$NAME` variable lookup. Its mode, root, sink and file
  /// system are replaced. nullptr: nothing is read, the system clock, no
  /// variables.
  std::shared_ptr<const extract::RunRequest> extraction;
  /// The session's schematic netlist environment (Tcl bridge, PDK root,
  /// Interrupt) a `schematic <file>` source netlists in, as `schematic deck`
  /// does; empty: a bare environment.
  schem::EnvironmentScope schematic_environment;
  // Added in M9 R7 (SIMCORE): the deck is a schematic source's (prepare sets
  // it for Kind::schematic). A file reference of such a deck that resolves
  // nowhere is commented out with the warning SIM-DECK-024 instead of
  // failing the preparation (proposed row R7-SIMCORE-2).
  bool schematic_source = false;
  /// Added in M9 R7: the project folder, the last place a relative file
  /// reference is looked for ("Model library resolution" rule 6); empty:
  /// not searched.
  std::string project_dir;
  /// Added for m10-reliability (hook R2): the post-processor of a layout
  /// DUT (`irdrop -source cosim -prepare` passes the grid writer). Empty
  /// (the default): the DUT text and map are those of the netlister.
  DutPostProcessor dut_post_processor;
};

struct PreparedDeck {
  std::vector<std::string> lines;
  NetNameMap names;  // empty for spice and raw sources
  ModelDescriptor descriptor;
  std::vector<diag::Diagnostic> diagnostics;
  /// Added in M9 R2: SHA-256 of the deck text (the lines joined with `\n`,
  /// and a final `\n`), lower-case hex ("Deck delivery").
  std::string sha256;
  /// Added in M9 R5 (task 13.4): the DUT cell of a layout source (what
  /// Job::dut holds); empty for the other sources.
  std::string dut;
  /// Added in M9 R7 (SCHEMSIM, task 16.2): the capture points of a
  /// schematic source's translated `.control` blocks (schem::Deck::captures,
  /// in deck order; `echo hefesto-capture <n>` indexes them); empty for the
  /// other sources.
  std::vector<schem::DeckCapture> captures;
};

[[nodiscard]] diag::Outcome<PreparedDeck> prepare(const Testbench& testbench, const DeckContext& context);

}  // namespace hefesto::sim
