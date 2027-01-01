// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Comparing a cell on the desktop (board docs/design/mockups/
// CollabCompare.dc.html; capability hefesto-collaboration-and-diff "Visual
// diff" and "Git-friendly workflow"; Q-COLLAB-18, -19; openspec/changes/
// m10-diff-collab design D11, tasks 11.2, 11.4, 11.5):
//
//   - CompareDialogModel: File > Compare With and the Compare dialog. It
//     only builds the `diff` line; the shell runs it through the command
//     queue, and `diff` leaves a collab::Comparison (Session::comparison);
//   - CompareSession: what the overlay, its strip and the iPad screen show
//     of that comparison: the regions in reading order, the counts, which
//     revision is drawn, and revision A in a session of its own;
//   - ChangesTree: the Changes panel.
//
// Toolkit-free and unit-tested without the desktop build
// (src/shell/desktop/collab_models). The canvas overlay is task 11.3.
//
// Owner: SHELL (COLLAB).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/collab/cmd/comparison.hpp"
#include "hefesto/collab/git/git_service.hpp"
#include "hefesto/collab/report/report.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_versions.hpp"

namespace hefesto::shell {

// --- File > Compare With and the dialog ---------------------------------------------

enum class CompareSource : std::uint8_t { saved, file, revision, conflict };

struct CompareSourceRow {
  CompareSource source = CompareSource::saved;
  std::string label;          // "Saved version"
  bool enabled = true;        // a disabled row stays, with its reason in `note`
  std::string note;           // "none", "never saved"
  std::string accessibility;  // "Compare with saved version"
};

class CompareDialogModel {
 public:
  /// The dialog for the loaded cell `cell` of `editor`, which must outlive
  /// the model. Revisions come from the session's git service.
  CompareDialogModel(editor::EditorState& editor, std::string cell);

  /// The sources offered, in menu order. Git revisions are absent, not
  /// disabled, when git is missing or too old; git_note() then says why.
  [[nodiscard]] const std::vector<CompareSourceRow>& sources() const noexcept { return sources_; }
  [[nodiscard]] const std::string& git_note() const noexcept { return git_note_; }
  /// The cell's last 50 commits, newest first (read once).
  [[nodiscard]] const std::vector<collab::GitCommit>& revisions();
  /// Why revisions() is empty, when git answered with an error.
  [[nodiscard]] const std::string& revisions_error() const noexcept { return revisions_error_; }

  void choose(CompareSource source);
  void set_file(std::string path) { file_ = std::move(path); }
  void select_revision(std::size_t index) { revision_ = index; }
  void set_scope(collab::Scope scope) noexcept { scope_ = scope; }
  void set_metadata(bool shown) noexcept { metadata_ = shown; }

  [[nodiscard]] CompareSource source() const noexcept { return source_; }
  [[nodiscard]] std::string title() const { return "Compare " + cell_; }
  /// "inv (edit state, modified)".
  [[nodiscard]] std::string side_b() const;
  /// The `diff` line Compare runs, as the dialog shows it; empty while the
  /// choice is incomplete.
  [[nodiscard]] std::string command() const;
  [[nodiscard]] bool can_compare() const { return !command().empty(); }

 private:
  void add_sources();
  [[nodiscard]] std::string side_a() const;

  editor::EditorState& editor_;
  std::string cell_;
  std::string path_;  // the cell's file; empty when it has none
  std::vector<CompareSourceRow> sources_;
  std::string git_note_;
  std::optional<std::vector<collab::GitCommit>> revisions_;
  std::string revisions_error_;
  std::vector<platform::ConflictVersion> conflicts_;
  CompareSource source_ = CompareSource::saved;
  std::string file_;
  std::optional<std::size_t> revision_;
  collab::Scope scope_ = collab::Scope::cell;
  bool metadata_ = false;
};

// --- the comparison on the canvas ---------------------------------------------------

/// An area in lambda.
struct CompareArea {
  double l = 0;
  double b = 0;
  double r = 0;
  double t = 0;
  friend bool operator==(const CompareArea&, const CompareArea&) = default;
};

/// Where a step goes: the view to show and the region to highlight.
struct CompareStep {
  std::size_t region = 0;  // from 0
  CompareArea region_box;
  CompareArea view;        // the box with a 10 % margin on every side
  std::string text;        // "Region 2 of 3 · (0,0)–(5,10) · metal1 removed"
};

struct CompareCount {
  std::string category;       // "Paint"
  std::size_t count = 0;
  std::string accessibility;  // "Paint, 2 changes", "Labels, no changes"
};

class CompareSession {
 public:
  /// `comparison` is what `diff` left; `technology` the edit session's.
  CompareSession(std::shared_ptr<const collab::Comparison> comparison,
                 std::shared_ptr<const tech::Technology> technology);
  ~CompareSession();
  CompareSession(const CompareSession&) = delete;
  CompareSession& operator=(const CompareSession&) = delete;

  [[nodiscard]] const collab::Comparison& comparison() const noexcept { return *comparison_; }
  /// False for a report without layout differences (metadata never counts,
  /// Q-COLLAB-6): the dialog closes with no_difference_text().
  [[nodiscard]] bool has_differences() const { return comparison_->report.has_layout_differences(); }
  [[nodiscard]] std::string no_difference_text() const;

  /// The cell whose regions are stepped through: the compared cell, or
  /// another cell of a `hier` report chosen in the Changes panel.
  [[nodiscard]] const collab::CellReport* shown() const noexcept { return shown_; }
  bool show_cell(std::string_view name);

  /// Next and Previous, in reading order, wrapping around. nullopt when the
  /// shown cell has no region.
  std::optional<CompareStep> next();
  std::optional<CompareStep> previous();
  std::optional<CompareStep> go_to(std::size_t region);
  [[nodiscard]] std::optional<std::size_t> region() const noexcept { return region_; }
  /// "Region – of 3" before the first step.
  [[nodiscard]] std::string region_text() const;

  /// Paint, instances, labels, properties, elements and cells.
  [[nodiscard]] std::array<CompareCount, 6> counts() const;

  /// Show A / Show B. B (the edit state) is drawn first.
  [[nodiscard]] bool showing_a() const noexcept { return showing_a_; }
  void show_a(bool shown) noexcept { showing_a_ = shown; }
  /// The iPad's swipe, in either direction (task 11.4).
  void swipe() noexcept { showing_a_ = !showing_a_; }
  /// Editing tools are disabled while A is shown.
  [[nodiscard]] bool editing_enabled() const noexcept { return !showing_a_; }

  /// Revision A (`a`) or B in a session of its own: another cell table and
  /// no file system but the comparison's text, every cell read-only. Built
  /// on first use; B is needed only when it is not the edit session's cell.
  [[nodiscard]] diag::Outcome<editor::EditorState*> session(bool a);

 private:
  struct Loaded;
  std::optional<CompareStep> step_to(std::size_t region);

  std::shared_ptr<const collab::Comparison> comparison_;
  std::shared_ptr<const tech::Technology> technology_;
  const collab::CellReport* shown_ = nullptr;
  std::optional<std::size_t> region_;
  bool showing_a_ = false;
  std::unique_ptr<Loaded> a_;
  std::unique_ptr<Loaded> b_;
};

// --- the Changes panel ----------------------------------------------------------------

/// One row of the tree cell > category > change, in the report's order.
struct ChangeRow {
  int depth = 0;           // 0 cell, 1 category, 2 change
  std::string id;          // stable: "inv", "inv/paint", "inv/paint/3"
  std::string text;        // "inv", "Paint", "metal1 (10,0)–(15,10)"
  std::string glyph;       // "+", "−", "~" on changes; colour is never alone
  std::optional<std::size_t> count;   // on categories
  std::optional<std::size_t> region;  // from 0; on changes that have one
  bool expandable = false;
  bool expanded = false;
  std::string accessibility;  // "metal1 added (10,0)–(15,10), region 3"
};

class ChangesTree {
 public:
  /// Changes listed per category; the row after them says how many more.
  static constexpr std::size_t kRowsPerCategory = 10000;

  explicit ChangesTree(CompareSession& session);

  /// The rows shown: collapsed and filtered ones left out.
  [[nodiscard]] std::vector<ChangeRow> rows() const;
  /// Keeps changes whose text holds `text` (any case).
  void set_filter(std::string text);
  void set_expanded(const std::string& id, bool expanded);
  /// Selects a row; a change steps the comparison to its region.
  std::optional<CompareStep> select(const std::string& id);
  [[nodiscard]] const std::string& selected() const noexcept { return selected_; }

 private:
  void add_cell(const collab::CellReport& cell);

  CompareSession& session_;
  std::vector<ChangeRow> all_;
  std::set<std::string> collapsed_;
  std::string filter_;
  std::string selected_;
};

}  // namespace hefesto::shell
