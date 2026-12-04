// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze helper panel, Options > Maze Router (board
// docs/design/mockups/MazeHelper.dc.html; openspec/changes/m10-plot-route/
// design.md D15, D17; capability scripting-auxiliary-tools "Netlist
// maze-routing script"; J6 (a)). The view model of Magic's `genmazehelper`
// window (tcltk/mazeroute.tcl:36-672): the unrouted and routed nets of a
// `.net` netlist (each a Tcl list of its pins, as Magic's listbox shows
// it), with extended selection; Route (`routenet`), Rip up (`ripupnet`),
// Verify (`verifynet`), Fence (`buildfence`), Sort (`sortnets`), Load
// netlist (`loadnetlist`, which verifies every net quietly), and Save /
// Load failed (`savefailed`, `loadfailed`). Every layout action is the
// script's command, issued through MazeHelperHost (the command layer, with
// its console echo), so it is logged and replayable.
//
// Differences from the script (both `magic-compat` settings unless said):
//   - Q-LEGACY-49: Route leaves a net with fewer than two pins in the
//     unrouted list with a ▲ mark and a console note, and goes on;
//   - Q-LEGACY-54: no parameter window, no Params button;
//   - rows of round 4 (approved 2026-12-02): the netlist's line rules
//     follow Q-SCRIPT-60 per mode (Q-SCRIPT-70); netlist and failed-net
//     files over tools::kMaxNetFileBytes are refused, the read itself capped
//     (Q-SCRIPT-71); Save failed… writes the file the user chose (Magic's
//     `savefailed` overwrites the loaded netlist; Q-LEGACY-138); the panel's
//     Interrupt ends the run after the current route (Q-LEGACY-139); with
//     `magic-compat` OFF a new netlist clears the endpoint-obstruction flag
//     (Magic's `set $Opts(preproutes) 0` sets another variable; Q-LEGACY-140);
//     Sort with `magic-compat` ON compares nets in Tcl's merge-sort order, so
//     its `goto`s and final box are Magic's, and OFF looks each tied net up
//     once and restores the box (Q-LEGACY-141).
//
// A Route run is one job of a PlotRouteJobHost (route_job, JobMazeHost):
// its commands run on the command thread one by one, a frame is drawn
// between them and while one reports, so the panel's Interrupt takes a
// click during the run. While a run goes the model takes no other action
// (Load, Sort, Fence, selection, Rip up, Verify, Save/Load failed): as in
// Magic, whose `routenet` holds the Tcl event loop, nothing but Interrupt
// changes the lists mid-run.
//
// Toolkit-free and unit-tested (tests/unit/shell/maze_helper_model_test.cpp).
// Not on iPadOS (hefesto-ipad-feature-scope).
//
// Owner: SHELL (openspec/changes/m10-plot-route/design.md D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <functional>

#include "hefesto/cmd/command.hpp"
#include "hefesto/shell/plot_route_job_host.hpp"
#include "hefesto/tools/mazeroute.hpp"

namespace hefesto::shell {

/// Reads `in` into `text`, stopping past `limit` bytes: false (with
/// `text` cleared) when the stream holds more than `limit` bytes, so a
/// file that grows after its size check is refused too (Q-SCRIPT-71).
bool read_capped(std::istream& in, std::size_t limit, std::string& text);

/// The panel's two lists.
enum class MazeList : std::uint8_t { unrouted, routed };

struct MazeNet {
  std::vector<std::string> pins;
  bool selected = false;
  bool one_pin = false;  // the ▲ mark of Q-LEGACY-49 (set by the last Route)

  friend bool operator==(const MazeNet&, const MazeNet&) = default;
};

/// The command layer and the console the helper drives: run() issues one
/// command (the window echoes it and its result in the console), print()
/// writes a console line (stdout, or stderr when `error`), and
/// interrupt_requested() is the panel's Interrupt (checked after each route).
class MazeHelperHost : public tools::CommandRunner {
 public:
  virtual void print(const std::string& text, bool error) = 0;
  [[nodiscard]] virtual bool interrupt_requested() { return false; }
};

/// The panel's host: each command one command of the running job of
/// `jobs` (a frame is drawn after it when due and while it reports), the
/// line issued through `run` (the window's run_script_action, which echoes
/// and logs it); notes through `print`. The panel's Interrupt is the job's
/// Stop (PlotRouteJobHost::request_cancel). Outside a job the commands just
/// run.
class JobMazeHost final : public MazeHelperHost {
 public:
  using Run = std::function<cmd::CommandResult(const std::string& line)>;
  using Print = std::function<void(const std::string& text, bool error)>;

  JobMazeHost(PlotRouteJobHost& jobs, Run run, Print print);
  cmd::CommandResult run(const std::vector<std::string>& words) override;
  void print(const std::string& text, bool error) override;
  [[nodiscard]] bool interrupt_requested() override;

  /// Called before each command (the panel shows the pair being routed).
  std::function<void()> before;

 private:
  PlotRouteJobHost& jobs_;
  Run run_;
  Print print_;
};

/// What a Route run did.
struct MazeRouteReport {
  std::size_t routed = 0;     // nets moved to the routed list
  std::size_t failed = 0;     // nets put back reordered
  std::size_t one_pin = 0;    // nets left with the Q-LEGACY-49 note
  std::size_t routes = 0;     // `iroute route` commands issued
  bool interrupted = false;   // ended by the panel's Interrupt
};

/// A row as the panel shows it: "{A Y/a}" and its pin count.
struct MazeRow {
  std::string text;
  std::size_t pins = 0;
  bool selected = false;
  bool warning = false;  // ▲ one-pin mark

  friend bool operator==(const MazeRow&, const MazeRow&) = default;
};

/// The most characters the toolbar's netlist label shows: it fits between
/// "Load netlist…" and Fence / Sort at the panel's minimum width (480 px).
inline constexpr std::size_t kMazeNetlistLabelChars = 28;

/// `text` cut to at most `max_chars` characters (UTF-8) by dropping its
/// start behind "…", so the end of a path (the file name) stays readable.
[[nodiscard]] std::string elide_start(std::string_view text, std::size_t max_chars);

struct MazeHelperView {
  /// "(no netlist loaded)", the file name, or after Load failed… the path as
  /// given, elided at its start to kMazeNetlistLabelChars (macOS sign-off
  /// 2026-12-04: the full path pushed Fence and Sort out of the panel).
  std::string netlist;
  std::string netlist_full;            // the whole text, the label's tooltip
  std::vector<MazeRow> unrouted;
  std::vector<MazeRow> routed;
  std::string unrouted_empty;          // "Load a .net netlist" when there are no nets
  std::string routed_empty;            // "No routed nets"
  bool can_route = false;              // a selected unrouted net and no run
  bool can_rip_up = false;             // a selected routed net and no run
  bool can_verify = false;             // a selected routed net and no run
  bool running = false;                // Route shows Interrupt
  std::string footer;                  // "Routing net 2 of 3 · VDD p1/s → n2/s"

  friend bool operator==(const MazeHelperView&, const MazeHelperView&) = default;
};

/// The Q-LEGACY-49 console note for `net`.
[[nodiscard]] std::string one_pin_note(const MazeNet& net);
/// A net as Magic's listbox shows it: its pins as a Tcl list in braces.
[[nodiscard]] std::string net_text(const std::vector<std::string>& pins);
/// The nets of a `.net` file's text (`loadnetlist`, mazeroute.tcl:172-191):
/// the first line skipped, blank lines between nets, every net with at
/// least one pin; lines end at `\n`, `\r\n` or `\r`; `rules` as Q-SCRIPT-60.
[[nodiscard]] std::vector<std::vector<std::string>> parse_netlist(std::string_view text, tools::NetLineRules rules);

class MazeHelperModel {
 public:
  explicit MazeHelperModel(bool magic_compat = true) : magic_compat_(magic_compat) {}

  void set_magic_compat(bool on) noexcept { magic_compat_ = on; }
  [[nodiscard]] const std::vector<MazeNet>& nets(MazeList list) const noexcept;
  [[nodiscard]] const std::string& netlist_label() const noexcept { return label_; }
  [[nodiscard]] MazeHelperView view() const;

  // --- selection (Tk's extended selection) -----------------------------------
  void set_selected(MazeList list, std::size_t index, bool on);
  /// A plain click: only `index` selected.
  void select_only(MazeList list, std::size_t index);
  void select_all(MazeList list);
  void clear_selection(MazeList list);

  // --- files -----------------------------------------------------------------
  /// `loadnetlist <file>`: `file`, else `<file>.net`; "Can't read netlist
  /// file <file>" on stderr when neither opens. Replaces both lists, then
  /// verifies every net quietly (routed ones move right). False when nothing
  /// was loaded.
  bool load_netlist(const std::filesystem::path& file, MazeHelperHost& host);
  /// The same from text already read (`label` is the file name shown).
  void load_netlist_text(std::string_view text, std::string label, MazeHelperHost& host);
  /// `loadfailed <file>`: `file`, else `<file>.failed`; each line a net
  /// (a Tcl list) in the unrouted list, the routed list cleared.
  bool load_failed(const std::filesystem::path& file, MazeHelperHost& host);
  /// The failed-net file's text: one unrouted net per line, as Tcl lists.
  [[nodiscard]] std::string failed_text() const;
  /// Writes failed_text() to `file`; "Can't write file of failed routes
  /// <file>" on stderr when it cannot.
  bool save_failed(const std::filesystem::path& file, MazeHelperHost& host) const;
  /// The name Save failed… proposes: the netlist's name with `.failed`.
  [[nodiscard]] std::string default_failed_file() const;

  // --- layout actions ----------------------------------------------------------
  /// `routenet` over the selected unrouted nets.
  MazeRouteReport route(MazeHelperHost& host);
  /// `ripupnet` over the selected routed nets.
  void rip_up(MazeHelperHost& host);
  /// `verifynet <column> <verbose|quiet>` over the selected nets of `column`.
  void verify(MazeHelperHost& host, MazeList column = MazeList::routed, bool verbose = true);
  /// `sortnets`: the unrouted nets by pin count (most first), then by their
  /// leftmost pin (stable, as Tcl's merge sort).
  void sort(MazeHelperHost& host);
  /// `buildfence`: paints a fence ring around the top cell, or erases it.
  void fence(MazeHelperHost& host);

  /// Route as one job of `jobs` ("Routing N nets"): Interrupt (the job's
  /// Stop) ends the run after the current route (Q-LEGACY-139). A job that
  /// cannot start (another one runs) routes nothing.
  MazeRouteReport route_job(PlotRouteJobHost& jobs, MazeHelperHost& host);

  [[nodiscard]] bool running() const noexcept { return running_; }
  [[nodiscard]] bool fenced() const noexcept { return fenced_; }
  [[nodiscard]] bool endpoints_obstructed() const noexcept { return preproutes_; }

 private:
  std::vector<MazeNet>& list(MazeList which) noexcept { return which == MazeList::routed ? routed_ : unrouted_; }
  [[nodiscard]] std::optional<std::size_t> first_selected(MazeList which) const;
  void select_at(MazeList which, std::size_t index);
  /// One net's chain; the failing route's result, nullopt when every route was accepted.
  std::optional<std::string> route_chain(MazeHelperHost& host, const MazeNet& net, MazeRouteReport& report,
                                         bool& stopped);
  /// One selected net of a Route run; false ends the run (Interrupt).
  bool route_net(MazeHelperHost& host, std::size_t at, MazeRouteReport& report, std::vector<MazeNet>& unroutable);
  bool verify_net(MazeHelperHost& host, const MazeNet& net, bool verbose);
  void obstruct_endpoints(MazeHelperHost& host);
  void prepare_obstructions(MazeHelperHost& host);

  bool magic_compat_ = true;
  std::vector<MazeNet> unrouted_;
  std::vector<MazeNet> routed_;
  std::string label_ = "(no netlist loaded)";
  bool loaded_ = false;
  bool preproutes_ = false;   // Opts(preproutes)
  bool fenced_ = false;       // Opts(fenced)
  bool running_ = false;
  std::string footer_;
  std::string net_status_;
};

}  // namespace hefesto::shell
