// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Sign-off panel's toolkit-free view model (capability
// tapeout-signoff-checklist "Sign-off panel"; openspec/changes/
// m13-tapeout-signoff/design.md D15, Q-TAPEOUT-54, -68; board
// docs/design/mockups/Signoff.dc.html). The desktop panel and the iPadOS
// shell draw it; every action is a `signoff` command line, so the console
// shows what the panel did.
//
// - load() takes a run, its profile, the waiver evaluation and the per-item
//   staleness and builds the rows in run order: severity letter (B/W),
//   result chip (shape glyph plus word, never color only), stale tag, and a
//   note ("waiver lapsed", "needs KLayout", "no provider", "<n> markers").
// - summary(): Ready / Not ready / Incomplete with blocking and stale counts.
// - banners(): "The open layout differs from the signed-off file" (the
//   caller passes the edit-generation comparison of Q-TAPEOUT-54) and the
//   no-KLayout banner naming the deck items that need a desktop with KLayout.
// - markers(item, first, count): one page of an item's markers (the list
//   is virtualised); marker_count(item).
// - progress(): the running state ("Item k of n · <id>").
// - actions(): Run or Cancel, and for the selected item Waive item / Waive
//   marker / Attach, each enabled or disabled with the reason.
//
// Owner: SHELL.

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/tapeout/signoff/waivers/waivers.hpp"

namespace hefesto::tapeout::signoff {

/// A result chip: the shape glyph and the word (board legend).
struct Chip {
  std::string glyph;  // ● ■ ▲ ◆ – ○ ◇
  std::string word;   // pass, fail, warning, waived, n/a, not run, external
  friend bool operator==(const Chip&, const Chip&) = default;
};

[[nodiscard]] Chip chip_for(Result result) noexcept;

struct PanelRow {
  std::string item;
  std::string title;
  Result result = Result::not_run;
  Severity severity = Severity::blocking;
  bool stale = false;
  Chip chip;
  std::string severity_letter;  // "B" or "W"
  std::string note;             // waiver lapsed, needs KLayout, no provider, <n> markers
  bool waived = false;          // a covering waiver applies
};

/// What the panel knows besides the run (Q-TAPEOUT-54, -68).
struct PanelContext {
  bool layout_differs = false;  // the open layout's edit generation differs from the export
  std::string input;            // the file the run checked (for Run)
  std::string out;              // the `signoff/` folder (`-out`)
};

/// One panel action as the command it issues.
struct PanelAction {
  std::string label;
  std::string command;  // empty when the action needs more input (dialogs fill it)
  bool enabled = true;
  std::string reason;  // why it is disabled
  friend bool operator==(const PanelAction&, const PanelAction&) = default;
};

struct RunSummary {
  Chip chip;  // ● Ready, ■ Not ready, ○ Incomplete
  std::size_t blocking = 0;
  std::size_t stale = 0;
  std::string run_id;
};

class SignoffPanelModel {
 public:
  void load(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers,
            std::span<const Staleness> staleness, PanelContext context);
  /// Running state: item `index` (1-based) of `count`; cleared by load().
  void set_progress(std::string item, std::size_t index, std::size_t count);

  [[nodiscard]] const std::vector<PanelRow>& rows() const noexcept { return rows_; }
  void select(std::string item) { selected_ = std::move(item); }
  [[nodiscard]] const std::optional<std::string>& selected() const noexcept { return selected_; }

  [[nodiscard]] RunSummary summary() const;
  /// The banner text ("The open layout differs from the signed-off file"), if any.
  [[nodiscard]] std::optional<std::string> banner() const;
  /// The no-KLayout banner, if a deck item is not-run for want of KLayout.
  [[nodiscard]] std::optional<std::string> klayout_banner() const;
  [[nodiscard]] std::optional<std::string> progress() const;

  [[nodiscard]] std::size_t marker_count(std::string_view item) const noexcept;
  [[nodiscard]] std::span<const Marker> markers(std::string_view item, std::size_t first, std::size_t count) const;

  [[nodiscard]] std::vector<PanelAction> actions() const;
  /// The loaded result of `item` (its messages and evidence for the details
  /// pane), or nullptr.
  [[nodiscard]] const ItemResult* item_result(std::string_view item) const noexcept { return find(item); }
  [[nodiscard]] const RunResult& run() const noexcept { return run_; }

 private:
  [[nodiscard]] const ItemResult* find(std::string_view item) const noexcept;

  RunResult run_;
  ChecklistProfile profile_;
  PanelContext context_;
  std::vector<PanelRow> rows_;
  std::optional<std::string> selected_;
  std::optional<std::string> progress_;
  std::vector<std::string> needs_klayout_;
  Readiness readiness_;
};

}  // namespace hefesto::tapeout::signoff
