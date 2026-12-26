// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The LVS result browser's rows (capability lvs-command "Result browser",
// "Cross-probing"; DESIGN board docs/design/mockups/LVS-Browser.dc.html;
// openspec/changes/m9-lvs-simulation design D16, D23, tasks.md 17.2):
//
//   - one row per compared pair, in queue order: `<cell1> vs <cell2>`, its
//     status (shape + lvs-reports classification name) and `<d1>/<d2>
//     devices · <n1>/<n2> nets`, with `flattened` / `black-boxed` markers;
//   - an expanded pair lists its sections (only those with entries): Nets
//     and Devices (the mismatch groups, one row per fragment and circuit),
//     Pins (the pin table after matching) and Property errors;
//   - a net, device, pin or property row is an object of the result
//     (lvs::ObjectRef) and cross-probes: the row's command is the script
//     form `lvs probe net|device <circuit> <name>`;
//   - the raw `comp.out` text is the browser's Log tab (BrowserModel).
//
// Rows are virtual (no widget per row), as in the DRC browser. The rows
// come from lvs::browser_model (hefesto/lvs/cmd/view_model.hpp), the same
// data `lvs ... -list` returns to scripts. Toolkit-free and unit-tested.
//
// Owner: SHELL (M9 R9, task 17.2).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/lvs/cmd/probe.hpp"
#include "hefesto/lvs/cmd/view_model.hpp"
#include "hefesto/shell/view_models.hpp"

namespace hefesto::shell {

enum class LvsRowKind : std::uint8_t { pair, section, net, device, pin, property };

enum class LvsSection : std::uint8_t { nets, devices, pins, properties };

struct LvsRow {
  LvsRowKind kind = LvsRowKind::pair;
  std::size_t pair = 0;                   // index in BrowserModel::pairs (queue order)
  LvsSection section = LvsSection::nets;  // section, net, device, pin and property rows
  std::size_t group = 0;                  // net and device rows: the mismatch group
  int circuit = 0;                        // net and device rows: 1 or 2
  std::size_t item = 0;                   // the fragment, pin row or property pair

  friend bool operator==(const LvsRow&, const LvsRow&) = default;
};

/// The shape of a pair status: ● match, ◆ black-box, ▲ match with
/// property or port errors and symmetric, ■ mismatch.
[[nodiscard]] StatusKind lvs_pair_kind(std::string_view status) noexcept;

/// What the browser body shows: no run yet, a run in progress, the last
/// result after an edit (`LVS stale`, rows kept), or the rows.
enum class LvsBrowserState : std::uint8_t { not_run, running, stale, populated };

[[nodiscard]] LvsBrowserState lvs_browser_state(bool has_result, bool running, lvs::ChipState chip) noexcept;

/// The notice over (or instead of) the rows; nullopt when populated.
struct LvsBrowserNotice {
  StatusKind kind = StatusKind::info;
  std::string title;
  std::string text;

  friend bool operator==(const LvsBrowserNotice&, const LvsBrowserNotice&) = default;
};
[[nodiscard]] std::optional<LvsBrowserNotice> lvs_browser_notice(LvsBrowserState state, std::string_view document);

/// The rows of the card's comp.out tab: the log's lines, then, after an
/// empty line, the block sign-off evidence lines (M10 digital flow task
/// 13.4, `digital::lvs_evidence_lines`; none when the cell has no block).
[[nodiscard]] std::vector<std::string> lvs_log_lines(std::string_view comp_out,
                                                     const std::vector<std::string>& evidence);

class LvsBrowser {
 public:
  static constexpr int kColumnCount = 3;  // name, status, detail

  /// A new result of `document`. The expansion of pairs with the same cell
  /// names is kept; with no earlier result, the first pair that is not a
  /// match is expanded ("Navigate to failing cell").
  void set_result(std::string document, lvs::BrowserModel model);
  void clear();
  [[nodiscard]] bool has_result() const noexcept { return has_result_; }
  [[nodiscard]] const std::string& document() const noexcept { return document_; }
  [[nodiscard]] const lvs::BrowserModel& model() const noexcept { return model_; }

  [[nodiscard]] std::size_t row_count() const noexcept { return rows_.size(); }
  [[nodiscard]] const LvsRow& row(std::size_t index) const { return rows_.at(index); }
  /// The text of a cell; empty out of range.
  [[nodiscard]] std::string cell_text(std::size_t row, int column) const;
  /// What a screen reader says for a row.
  [[nodiscard]] std::string row_accessible_name(std::size_t row) const;
  [[nodiscard]] StatusKind row_kind(std::size_t row) const;

  /// Expands or collapses a pair or section row; false for other rows.
  bool toggle(std::size_t row);
  [[nodiscard]] bool expanded(std::size_t row) const;
  /// The row of pair `pair` (always listed).
  [[nodiscard]] std::size_t pair_row(std::size_t pair) const;

  /// The object of a net, device, pin or property row: a pin row probes its
  /// circuit-1 pin (circuit 2 when it has none), a property row its
  /// circuit-1 device.
  [[nodiscard]] std::optional<lvs::ObjectRef> object(std::size_t row) const;
  /// The command a row issues when selected: `lvs probe net 1 /x1/n3`, with
  /// the pair's cell in that circuit for a pair other than the top (last)
  /// one; nullopt for pair and section rows (activating them toggles them).
  [[nodiscard]] std::optional<std::string> command(std::size_t row) const;

  /// "■ mismatch · 2 of 5 pairs mismatched", "● clean · 5 pairs", with
  /// "· top pins differ" and "· 1 failed subcell" when they apply.
  [[nodiscard]] std::string summary() const;
  [[nodiscard]] StatusKind summary_kind() const noexcept;

 private:
  struct SectionKey {
    std::size_t pair = 0;
    LvsSection section = LvsSection::nets;
    friend bool operator==(const SectionKey&, const SectionKey&) = default;
  };

  void rebuild();
  void add_pair_rows(std::size_t pair);
  void add_section(std::size_t pair, LvsSection section, std::size_t count);
  void add_group_rows(std::size_t pair, LvsSection section);
  [[nodiscard]] std::size_t section_count(std::size_t pair, LvsSection section) const;
  [[nodiscard]] bool section_open(std::size_t pair, LvsSection section) const;
  [[nodiscard]] std::string name_text(const LvsRow& row) const;
  [[nodiscard]] std::string status_text(const LvsRow& row) const;
  [[nodiscard]] std::string detail_text(const LvsRow& row) const;

  std::string document_;
  lvs::BrowserModel model_;
  bool has_result_ = false;
  std::vector<bool> pair_open_;
  std::vector<SectionKey> open_sections_;
  std::vector<LvsRow> rows_;
};

}  // namespace hefesto::shell
