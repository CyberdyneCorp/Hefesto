// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The panels of the desktop schematic editor around its canvas (board
// docs/design/mockups/Schematic.dc.html; openspec/changes/m8-schematic
// design D15; docs/design/m8-ui-conformance.md):
//
// - the properties panel (schematic-editing "Property editing", paragraph
//   "Field view"): it reads the selected object's property string with
//   `schematic getprop` and shows one row per attribute in property-string
//   order (an attribute given twice once, with the first value, as getprop
//   returns it); a changed row runs `schematic setprop instance|wire ...`, a
//   cleared row the same without a value (removes it), a new key appends,
//   and "apply to all selected" runs `schematic setprop selection ...`;
// - the hierarchy breadcrumb ("Hierarchy navigation", "Hierarchy path"):
//   the top schematic and one crumb per path element of
//   `schematic hierarchy path`; `schematic descend <instance>` goes down and
//   a click on a crumb issues one `schematic ascend` per level above it;
// - net highlighting ("Net highlighting"): `schematic hilight ...` lines and
//   the highlighted set read back from `schematic hilight list`;
// - the netlist action (schematic-command "Subcommand table", `netlist`):
//   the command line, the running state with the M4/M5 Interrupt card after
//   kLongRunning, and the result;
// - the messages panel: the diagnostics of every schematic command, newest
//   last, with their severity and code.
//
// Every action is a `schematic ...` command line issued through the
// window's CommandSink, so it is echoed, logged and replayable ("Command
// logging"); the panels only parse the results. Raven-free and unit-tested
// in tests/unit/shell/schematic_panels_test.cpp.
//
// Owner: SHELL (openspec/changes/m8-schematic design D3, D15; task 13.2).

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/script/progress.hpp"
#include "hefesto/shell/command_sink.hpp"
#include "hefesto/shell/script_consent_model.hpp"

namespace hefesto::editor {
struct EditorState;
}  // namespace hefesto::editor

namespace hefesto::schem {
struct Session;
}  // namespace hefesto::schem

namespace hefesto::shell {

// --- properties ----------------------------------------------------------------------------

/// What the properties panel shows.
enum class PropertyTarget : std::uint8_t { none, instance, wire, schematic };

struct PropertyRow {
  std::string key;
  std::string value;  // decoded ("Property strings")
  bool has_value = false;
};

class PropertiesPanel {
 public:
  void show_instance(std::string name);
  void show_wire(std::size_t index);
  void show_schematic();
  void clear();

  [[nodiscard]] PropertyTarget target() const noexcept { return target_; }
  /// "XM2", "Wire 3", "Schematic", empty for none.
  [[nodiscard]] std::string title() const;

  /// The command that reads the target's property string; nullopt for none.
  [[nodiscard]] std::optional<std::string> load_command() const;
  /// The result of load_command: the rows, in property-string order, one
  /// per key (a repeated key keeps its first place and value: the value
  /// `schematic getprop instance <name> <key>` returns).
  void set_properties(std::string_view property_string);
  [[nodiscard]] const std::vector<PropertyRow>& rows() const noexcept { return rows_; }
  /// Whether the field view can edit the target (an instance or a wire).
  [[nodiscard]] bool editable() const noexcept {
    return target_ == PropertyTarget::instance || target_ == PropertyTarget::wire;
  }

  /// The field view's one command line for a change ("Field view"): `value`
  /// set runs `setprop instance|wire <target> <key> <value>`, an empty
  /// `value` (a cleared row) the same without a value, which removes the
  /// attribute; a key with no row appends it. With `all_selected` the line is
  /// `setprop selection <key> [<value>]`. nullopt when the target is not
  /// editable, or the key is empty or holds a blank, `=` or a quote.
  [[nodiscard]] std::optional<std::string> field_command(std::string_view key, std::string_view value,
                                                         bool all_selected) const;
  /// Whether field_command(key, value, all_selected) renames the instance
  /// shown (its `name` row, with a value, not for the whole selection): the
  /// view then follows the instance to its new, unique name.
  [[nodiscard]] bool renames(std::string_view key, std::string_view value, bool all_selected) const noexcept;
  /// The instance shown was renamed to `name` (its rows are read again).
  void follow_rename(std::string name);
  /// A `schematic select instance <name>` or `schematic select wire <index>`
  /// that succeeded, from anywhere (a click, the command bar, a script):
  /// the panel shows that object (M8 round 10: a wire was never followed);
  /// `schematic select clear` empties a panel showing an instance or wire.
  /// `args` are the command's words after `schematic`; returns whether the
  /// target changed (other forms, `-remove` and a bad index change nothing).
  bool follow_select(const std::vector<std::string>& args);
  /// The session's selection as read after a command (`schematic selection`):
  /// when it holds exactly one instance or one wire that the panel does not
  /// show, the panel shows it (M8 round 10: a paste selects the pasted copy
  /// without a `select` command, and the panel kept the copied instance).
  /// Any other selection changes nothing; returns whether the target changed.
  bool follow_sole_selection(const std::set<std::string>& instances, const std::set<std::size_t>& wires);

  /// The command that sets `key` to `value` on the target (an instance or a
  /// wire); nullopt for none or the schematic, and for an empty key.
  [[nodiscard]] std::optional<std::string> set_command(std::string_view key, std::string_view value) const;
  /// The command that removes `key` (setprop without a value).
  [[nodiscard]] std::optional<std::string> remove_command(std::string_view key) const;

 private:
  [[nodiscard]] std::vector<std::string> target_words() const;
  bool follow_target(PropertyTarget target, const std::string& name);

  PropertyTarget target_ = PropertyTarget::none;
  std::string name_;  // the instance name, or the wire index
  std::vector<PropertyRow> rows_;
};

// --- hierarchy breadcrumb ------------------------------------------------------------------

struct Crumb {
  std::string label;
  std::size_t ascents = 0;  // `schematic ascend` lines a click issues
};

class HierarchyBreadcrumb {
 public:
  /// The top schematic's label (its file name, "tb_inverter.sch").
  void set_top(std::string label);
  /// The result of `schematic hierarchy path` (".x1.xinv[2]."): the
  /// elements between the dots; brackets keep their dots.
  void set_path(std::string_view path);

  [[nodiscard]] std::vector<Crumb> crumbs() const;
  [[nodiscard]] std::size_t depth() const noexcept { return elements_.size(); }
  /// The crumbs joined for a narrow window: "tb_inverter.sch › x1 › xinv[2]".
  [[nodiscard]] std::string text() const;
  /// The path as the `@path` text token shows it: without the leading
  /// dot, "x1.xinv[2]." (empty at the top).
  [[nodiscard]] std::string token_path() const;

  [[nodiscard]] static std::string path_command();
  [[nodiscard]] static std::string descend_command(std::string_view instance);
  [[nodiscard]] static std::string ascend_command();
  /// The lines a click on crumb `index` issues (none for the last crumb).
  [[nodiscard]] std::vector<std::string> click_commands(std::size_t index) const;

 private:
  std::string top_;
  std::vector<std::string> elements_;
};

/// Where a crumb is drawn in the breadcrumb bar, in pixels from its left.
struct CrumbSpan {
  float x0 = 0.0F;
  float x1 = 0.0F;
};

/// The crumb a click at `x` lands on (its index in HierarchyBreadcrumb::
/// crumbs(), whose click_commands it issues), nullopt between crumbs.
[[nodiscard]] std::optional<std::size_t> crumb_at(const std::vector<CrumbSpan>& spans, float x) noexcept;

/// The first crumb's label: the file name of the top schematic of the
/// session's hierarchy (the parent of the first descent), not the active
/// document's, which after a descent is the child ("top.sch › x1", not
/// "inv.sch › x1"; M8 round 9, capture `schematic-hierarchy-*` of CI run
/// 46224672494). "No schematic open" with no document.
[[nodiscard]] std::string breadcrumb_top_label(const schem::Session& session);

/// The file of that top schematic (`@topschname`); empty with no document.
[[nodiscard]] platform::Path top_schematic_path(const schem::Session& session);

// --- net highlighting ----------------------------------------------------------------------

class NetHighlight {
 public:
  [[nodiscard]] static std::string net_command(std::string_view net);
  [[nodiscard]] static std::string instance_command(std::string_view instance);
  [[nodiscard]] static std::string selection_command();
  /// `schematic hilight clear` (the current level), `... clear all` with `all`.
  [[nodiscard]] static std::string clear_command(bool all);
  [[nodiscard]] static std::string list_command();

  /// The result of list_command: a Tcl list of `{net <name> <colour>}` and
  /// `{instance <name> <colour>}` elements (schematic-command "Subcommand
  /// table", `hilight list`); an element that is not such a triple is a net
  /// name with colour 0. Text that is not a Tcl list clears the set.
  void set_list(std::string_view output);
  [[nodiscard]] const std::set<std::string>& nets() const noexcept { return nets_; }
  [[nodiscard]] const std::set<std::string>& instances() const noexcept { return instances_; }
  /// The colour index (0..7, kHighlightColours) of a highlighted net or
  /// instance; nullopt when it is not highlighted.
  [[nodiscard]] std::optional<int> colour(std::string_view name, bool instance) const;

 private:
  std::set<std::string> nets_;
  std::set<std::string> instances_;
  std::map<std::pair<bool, std::string>, int, std::less<>> colours_;  // (instance, name) -> colour
};

// --- canvas selection ----------------------------------------------------------------------

/// The selection the canvas marks (M8 round 9, board Schematic.dc.html: the
/// selected instances and wires drawn in white with a dashed box, as the
/// layout canvas marks its selection; hefesto-design-system "Layer colors
/// come from the PDK, not the theme"). Read with origin internal after each
/// command from `schematic selection` (schematic-editing "Selection"), so a
/// selection made by a click, the command bar, a script or `xschem select`
/// is marked alike.
class CanvasSelection {
 public:
  [[nodiscard]] static std::string list_command();
  /// The result of list_command: a Tcl list of `{instance <name>}` and
  /// `{<kind> <index>}` elements; wires are kept by index, other kinds than
  /// instances and wires are not marked. Text that is not a Tcl list clears it.
  void set_list(std::string_view output);
  [[nodiscard]] const std::set<std::string>& instances() const noexcept { return instances_; }
  [[nodiscard]] const std::set<std::size_t>& wires() const noexcept { return wires_; }
  [[nodiscard]] bool empty() const noexcept { return instances_.empty() && wires_.empty(); }
  /// "selected 1 instances 2 wires" (SchematicView::state_line).
  [[nodiscard]] std::string summary() const;

 private:
  std::set<std::string> instances_;
  std::set<std::size_t> wires_;
};

// --- messages ------------------------------------------------------------------------------

enum class MessageSeverity : std::uint8_t { info, warning, error };

struct Message {
  MessageSeverity severity = MessageSeverity::info;
  std::string code;  // "SCHEM-NET-004", empty when the line has none
  std::string text;
};

/// One diagnostic line of a CommandOutcome ("error: SCHEM-CMD-005: text").
[[nodiscard]] Message parse_message(std::string_view line);

/// The shape the messages panel draws before a message (hefesto-design-
/// system "Status is never color-only": ■ error, ▲ warning, ◆ info).
[[nodiscard]] std::string_view message_shape(MessageSeverity severity) noexcept;

/// A command's result as the panels see it, for a `schematic` command the
/// view observes through the dispatcher (cmd::CommandObserver): failed
/// when the command failed, its first error's text as the message, each
/// diagnostic rendered as diag::format_text ("error: SCHEM-NET-004: text"),
/// its value as the output. Debug diagnostics are left out.
[[nodiscard]] CommandOutcome outcome_of(const cmd::CommandResult& result);

class MessagesPanel {
 public:
  static constexpr std::size_t kMaxMessages = 1000;  // oldest dropped first

  /// Adds the outcome's diagnostics, and its message when it failed
  /// without any.
  void add(const CommandOutcome& outcome);
  void clear() noexcept { messages_.clear(); }
  [[nodiscard]] const std::vector<Message>& messages() const noexcept { return messages_; }
  [[nodiscard]] std::size_t count(MessageSeverity severity) const noexcept;
  /// "2 errors · 1 warning", "No messages".
  [[nodiscard]] std::string summary() const;

 private:
  std::vector<Message> messages_;
};

// --- netlist action ------------------------------------------------------------------------

enum class NetlistMode : std::uint8_t { hier, top, flat };

struct NetlistRequest {
  std::string file;  // empty: the text is returned, not written
  NetlistMode mode = NetlistMode::hier;
  bool lvs = false;
};

[[nodiscard]] std::string netlist_command(const NetlistRequest& request);

class NetlistAction {
 public:
  enum class State : std::uint8_t { idle, running, done, failed };
  using Clock = std::chrono::steady_clock;

  /// Starts a run of `request` for the document `label` ("inv.sch"); the
  /// command line to issue; nullopt while a run is going on.
  [[nodiscard]] std::optional<std::string> start(const NetlistRequest& request, std::string label,
                                                 Clock::time_point now);
  /// The end of the run: its outcome (diagnostics go to `messages`).
  void finish(const CommandOutcome& outcome, MessagesPanel& messages);
  /// Interrupt (the card's button, Ctrl-C) while running: recorded for the
  /// card. True the first time only: the window then issues the script
  /// interrupt once (a second interrupt request is not sent again, as a
  /// second Ctrl-C would mean more than a cancel).
  bool request_cancel() noexcept;
  [[nodiscard]] bool cancel_requested() const noexcept { return cancel_requested_; }

  [[nodiscard]] State state() const noexcept { return state_; }
  [[nodiscard]] bool enabled() const noexcept { return state_ != State::running; }
  /// The Interrupt card once the run took kLongRunning: "Netlisting inv.sch
  /// · 3 s", detail "Stopping: no file is written" after Interrupt.
  [[nodiscard]] std::optional<InterruptCardView> card(Clock::time_point now) const;
  /// The status line after a run: "Netlist written: inv.spice", "Netlist
  /// ready (12 lines)", "Netlist failed: <message>"; empty otherwise.
  [[nodiscard]] const std::string& status() const noexcept { return status_; }
  /// The text of a run without a file.
  [[nodiscard]] const std::string& text() const noexcept { return text_; }
  /// How long the last finished run took.
  [[nodiscard]] Clock::duration duration() const noexcept { return duration_; }

 private:
  State state_ = State::idle;
  NetlistRequest request_;
  std::string label_;
  Clock::time_point started_{};
  Clock::duration duration_{};
  bool cancel_requested_ = false;
  std::string status_;
  std::string text_;
};

/// While a netlist run lasts, every script progress report (the frames the
/// desktop's progress handler draws during the run's `tcleval` values) first
/// runs `repaint`, so the netlist bar repaints and its Interrupt card shows
/// after kLongRunning; the handler in place before is restored at the end.
/// Without a handler (no front end draws frames) nothing is installed.
class NetlistProgressRepaint {
 public:
  NetlistProgressRepaint(script::ProgressReporting& progress, std::function<void()> repaint);
  ~NetlistProgressRepaint();
  NetlistProgressRepaint(const NetlistProgressRepaint&) = delete;
  NetlistProgressRepaint& operator=(const NetlistProgressRepaint&) = delete;

 private:
  script::ProgressReporting& progress_;
  script::ProgressHandler saved_;
};

/// The top bar's "Netlist" button (board: next to Simulate; M8 task 13.2):
/// the same action as the netlist bar and the `n` binding.
struct NetlistButtonView {
  std::string label;
  std::string tooltip;
  bool enabled = false;
};
[[nodiscard]] NetlistButtonView netlist_button(const NetlistAction& action, bool has_document);

/// Places the netlist bar's parts (board tile 6; M8 round 9): Netlist at the
/// left, then the Simulate hint, the card's text or the last result,
/// and the Interrupt button at the right edge. In a narrow bar (the 469 px
/// canvas of the 1024 px macOS screen) the Simulate hint gives way first; the
/// text is then ellipsized to `text_max`, so it never runs under Interrupt.
/// Widths in logical units; `interrupt_width` is 0 when no card is shown.
struct NetlistBarLayout {
  bool simulate_hint = true;  // the Simulate hint drawn
  float text_x = 0.0F;        // where the card's text or the result starts
  float text_max = 0.0F;      // the width it may take (ellipsize to it)
  float interrupt_x = -1.0F;  // the Interrupt button's left edge, -1 without a card
};
[[nodiscard]] NetlistBarLayout netlist_bar_layout(float bar_width, float pad, float netlist_width, float hint_width,
                                                  float text_width, float interrupt_width) noexcept;

/// Runs one netlist action through `run` (the window's command sink; the
/// view's dispatcher observer calls `action.finish` with the result): the
/// top bar's button, the netlist bar and the `n` binding all come here.
/// With no document, a message says so; while a run is going on, nothing
/// happens. A run the sink did not finish (the command never reached the
/// dispatcher) ends as failed "the netlist command did not run". False
/// when no run started.
bool run_netlist(NetlistAction& action, bool has_document, std::string label,
                 const std::function<void(const std::string&)>& run, MessagesPanel& messages);

/// The schematic tab's Interrupt (the card's button, Ctrl-C). While the
/// netlist runs, the first press records the cancel and sets the editor's
/// pending Interrupt (ui::request_interrupt), the flag the run polls between
/// hierarchy levels and in every `tcleval` evaluation (SCHEM-CMD-011), and
/// interrupts the console interpreter; true then. With no run, the press
/// is the editor's ordinary Interrupt; false.
bool interrupt_schematic(NetlistAction& action, editor::EditorState& editor);

/// The editor-view tabs of the top bar that can be shown (Waveforms since
/// M9 R10).
enum class EditorTab : std::uint8_t { layout, schematic, view3d, waveforms };

/// The window's `tab` command (M8 round 7): `tab` reports the tab shown,
/// `tab layout|schematic|3d` shows one, like a click on its segment. A
/// second way to the Schematic tab than the view tabs, which give way in a
/// narrow top bar (the 1024 px macOS CI screen), and one a script, `--run`
/// or the key-binding sheet can issue.
struct TabRequest {
  bool ok = false;
  std::optional<EditorTab> show;  // nullopt with ok: report the tab shown
};
inline constexpr std::string_view kTabCommandUsage = "tab ?layout|schematic|3d|waveforms?";
[[nodiscard]] TabRequest parse_tab_command(const std::vector<std::string>& args);
/// The word of `tab` that names `tab` ("layout", "schematic", "3d", "waveforms").
[[nodiscard]] std::string_view editor_tab_name(EditorTab tab) noexcept;

}  // namespace hefesto::shell
