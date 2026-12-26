// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs::Session: the LVS state of one session, editor::EditorState::lvs
// (openspec/changes/m9-lvs-simulation design.md D4).
//
// Owner: SCAFFOLD owns the struct; each member belongs to the named
// workstream.

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "hefesto/lvs/cmd/probe.hpp"
#include "hefesto/lvs/hier/run.hpp"

namespace hefesto::netlist {
struct NameMap;  // netlist/name_map.hpp (MAPS)
}

namespace hefesto::lvs {

class RunHost;  // lvs/cmd/run_host.hpp (LVSFLOW, M9 R4)
struct SetupState;  // lvs/setup/setup.hpp (LVSSETUP)
class ConsoleComparison;  // lvs/hier/console_compare.hpp (LVSHIER, M9 R13)

struct Session {
  // LVSCMD: the last result per document (keyed by the layout cell or the
  // schematic path of circuit 1), for the browser and the status chip.
  std::map<std::string, LvsResult, std::less<>> last_results;

  // LVSCMD: the document of the run in progress (nullopt when idle) and its
  // cancel flag (read through CancelToken).
  std::optional<std::string> running;
  std::shared_ptr<std::atomic<bool>> cancel = std::make_shared<std::atomic<bool>>(false);

  // LVSCMD: the name maps of the two circuits of the last run (nullptr for
  // a netlist file), for cross-probing.
  std::shared_ptr<const netlist::NameMap> names1;
  std::shared_ptr<const netlist::NameMap> names2;

  // LVSCMD (M9 R3): the input files of the last run per document with
  // their modification times, so that the status chip turns `LVS stale`
  // when one changes ("LVS status chip").
  struct InputStamp {
    std::string path;
    std::optional<std::filesystem::file_time_type> modified;

    friend bool operator==(const InputStamp&, const InputStamp&) = default;
  };
  std::map<std::string, std::vector<InputStamp>, std::less<>> inputs;
  /// LVSCMD (M9 R3): documents whose layout changed after their last run;
  /// the layout edit hook adds the document (an INTEGRATION open item), a
  /// new run removes it.
  std::set<std::string, std::less<>> changed;
  /// LVSCMD (M9 R3): the exit status of the last run for the headless tool
  /// ("Headless LVS": 0 clean, 1 other completed comparison, 2 input error).
  std::optional<int> headless_status;

  /// LVSFLOW (M9 R4): the layout cells each document's last run read (the
  /// layout side's cell and its subcells; empty for a netlist-file run), so
  /// that a layout edit marks the right documents (note_layout_edit).
  std::map<std::string, std::set<std::string, std::less<>>, std::less<>> layout_cells;
  /// LVSFLOW (M9 R4): the document of the most recent completed run.
  std::optional<std::string> last_document;
  /// LVSFLOW (M9 R4): the desktop host of a run (progress, frames while it
  /// waits, the Interrupt card); nullptr headless. Not owned: the shell
  /// sets it and clears it before it goes away.
  RunHost* host = nullptr;

  /// LVSCMD (M9 R9): the name maps of each document's last completed run
  /// (circuit 1, circuit 2; nullptr for a netlist file), for `lvs probe`
  /// after a later run of another document replaced names1/names2.
  struct NameMaps {
    std::shared_ptr<const netlist::NameMap> first;
    std::shared_ptr<const netlist::NameMap> second;
  };
  std::map<std::string, NameMaps, std::less<>> name_maps;
  /// LVSCMD (M9 R9): the places of the last `lvs probe` (nullopt after
  /// `lvs probe clear`), which the desktop highlight layer draws, and a
  /// counter that every probe and clear increments so the shell redraws.
  std::optional<ProbeResult> probe;
  std::uint64_t probe_generation = 0;

  /// M9 R10: set by the explicit LVS console (`hefesto-cli --netgen`).
  bool console = false;
  /// M9 R10: with `console` and netgen-compat ON, the netlist files each run
  /// read, as the run left them (flattened and reduced), keyed by the file
  /// name as written: netgen's session database, which `lvs` reuses instead
  /// of reading a loaded file again (NG-HIER-04, NG-RED-03: a second `lvs`
  /// after netgen's failed `reset`; proposed row R10-LVS-5). Never filled
  /// outside the console, so a desktop or headless run always reads its
  /// netlists.
  std::map<std::string, Circuit, std::less<>> loaded;
  /// M9 R10 (proposed row R10-LVS-5): the next netlist file number of the
  /// console's session database with netgen-compat ON. Each netlist file
  /// the console reads takes the next number (netgen's numbering across the
  /// session: NG-RED-03's second run reads c.spice as file 2, `Class top
  /// (2)`); a reused file keeps its number.
  FileNumber next_file = 0;
  /// M9 R11: the global setup state of the console's top-level netgen
  /// commands (`format` widths, `property parallel none`, the ignore list
  /// of later reads, ...), created by the first such command.
  std::shared_ptr<SetupState> console_setup;
  /// M9 R11: the console's `log` command state (lvs-reports "Log and
  /// console routing", `log` command): the declared file, whether it is
  /// open and whether `put` echoes on the console.
  struct ConsoleLog {
    std::string file;
    bool open = false;
    bool echo = true;
  };
  ConsoleLog console_log;
  /// M9 R11: with netgen-compat ON, the files (Session::loaded keys) of
  /// circuit 1 and circuit 2 of the console's last `lvs`, which the later
  /// top-level commands name as `-circuit1` and `-circuit2`.
  std::vector<std::string> console_circuits;
  /// M9 R13 (R13-LVS-2): the comparison of the console's last `compare`,
  /// which `iterate`, `run`, `verify`, `restart` and `equate nodes|elements`
  /// step through. It refers to two databases of `loaded`, so the console
  /// drops it before any other command runs.
  std::shared_ptr<ConsoleComparison> console_comparison;
  /// M9 R14 (R14-LVS-1): the databases `reinitialize` took out of `loaded`;
  /// kept while the comparison of the last `compare` may refer to them.
  std::vector<std::map<std::string, Circuit, std::less<>>> retired;
};

}  // namespace hefesto::lvs
