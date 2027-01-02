// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Final layout assembly through the ports (design D7; Q-TAPEOUT-26, -156).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/views/assemble.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

#include "hefesto/db/hierarchy.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"
#include "hefesto/tapeout/shuttle/codes.hpp"
#include "hefesto/tapeout/shuttle/package/codes.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace pcodes = package_codes;

/// Suspends undo recording of the library while the scratch cell lives.
class UndoSuspended {
 public:
  explicit UndoSuspended(db::CellLibrary& cells) : cells_(cells), recorder_(cells.recorder()) {
    cells_.set_recorder(nullptr);
  }
  UndoSuspended(const UndoSuspended&) = delete;
  UndoSuspended& operator=(const UndoSuspended&) = delete;
  ~UndoSuspended() { cells_.set_recorder(recorder_); }

 private:
  db::CellLibrary& cells_;
  db::ChangeRecorder* recorder_;
};

/// The names of every cell used below `root` and how many uses each has.
std::map<std::string, int> uses_below(const db::CellDef& root) {
  std::map<std::string, int> counts;
  std::set<const db::CellDef*> seen;
  std::vector<const db::CellDef*> stack{&root};
  while (!stack.empty()) {
    const db::CellDef* def = stack.back();
    stack.pop_back();
    if (!seen.insert(def).second) {
      continue;
    }
    for (const auto& use : def->uses()) {
      ++counts[use->def->name()];
      stack.push_back(use->def);
    }
  }
  return counts;
}

bool any_match(const std::vector<std::string>& patterns, const std::map<std::string, int>& cells,
               const std::string& root) {
  const auto matches = [&patterns](const std::string& name) {
    return std::any_of(patterns.begin(), patterns.end(), [&name](const std::string& p) { return glob_match(p, name); });
  };
  return matches(root) || std::any_of(cells.begin(), cells.end(), [&matches](const auto& c) { return matches(c.first); });
}

std::string join(const std::vector<std::string>& items) {
  std::string out;
  for (const std::string& item : items) {
    out += (out.empty() ? "" : ", ") + item;
  }
  return out.empty() ? "(no pattern)" : out;
}

/// One required step (seal ring or fill) whose port is unavailable: an
/// existing cell, a draft skip, or the error naming the step.
struct StepOutcome {
  bool skipped = false;
  std::optional<diag::Diagnostic> error;
};

StepOutcome unavailable_step(std::string_view step, std::string_view code, const std::vector<std::string>& patterns,
                             const AssemblyRequest& request, const std::map<std::string, int>& cells,
                             const std::string& root, std::vector<diag::Diagnostic>& warnings) {
  if (any_match(patterns, cells, root)) {
    return {};
  }
  const std::string why = std::string{step} + " required by " + request.profile.id + ": the " + std::string{step} +
                          " generator is not available in this build and no cell matches " + join(patterns);
  if (request.draft) {
    warnings.push_back(diag::make_native(pcodes::kDraft, "draft export: " + why + "; the package is never ready"));
    return {true, std::nullopt};
  }
  return {false, diag::make_native(code, why)};
}

diag::Status check_identification(const AssemblyRequest& request, const std::map<std::string, int>& cells) {
  const Requires& r = request.profile.requirements;
  const bool wanted = r.identification_option.empty() || request.option == r.identification_option;
  if (r.identification_cells.empty() || !wanted) {
    return diag::Done{};
  }
  for (const std::string& name : r.identification_cells) {
    const auto it = cells.find(name);
    const int count = it == cells.end() ? 0 : it->second;
    if (count != 1) {
      const std::string state = count == 0 ? "is missing" : "is used " + std::to_string(count) + " times";
      return diag::make(pcodes::kIdentificationCell, "identification cell " + name + " " + state + " in " +
                                                          request.top + "; exactly one instance is required");
    }
  }
  return diag::Done{};
}

const Slot* find_slot(const ProgramProfile& profile, const std::string& name) {
  const auto it = std::find_if(profile.slots.begin(), profile.slots.end(), [&name](const Slot& s) { return s.name == name; });
  return it == profile.slots.end() ? nullptr : &*it;
}

/// Makes the scratch cell `request.top` with one instance of `design`.
diag::Outcome<db::CellDef*> make_scratch(const AssemblyRequest& request, db::CellDef& design,
                                          editor::EditorState& editor) {
  if (design.name() == request.top || editor.cells.find(request.top) != nullptr) {
    return diag::make(pcodes::kWrapperName, "the assembled top " + request.top + " needs its own name: cell " +
                                                request.top + " already exists (Q-TAPEOUT-157)");
  }
  auto made = editor.cells.create(request.top, editor.technology->plane_count());
  if (!made) {
    return made.error();
  }
  db::PlaceOptions options;
  options.id = "design";
  if (auto placed = db::place(*made.value(), design, options); !placed) {
    (void)editor.cells.remove(*made.value());
    return placed.error();
  }
  db::update_bounding_boxes(*made.value(), *editor.technology);
  return made.value();
}

struct PortSteps {
  bool seal = false;
  bool fill = false;
};

diag::Status run_ports(const AssemblyRequest& request, const PortSteps& steps, db::CellDef& scratch) {
  if (steps.seal) {
    const Slot* slot = find_slot(request.profile, request.slot);
    const Slot fallback{request.slot, std::nullopt, std::nullopt, std::nullopt, std::nullopt};
    if (auto placed = request.ports.seal_ring->place(scratch, request.profile, slot != nullptr ? *slot : fallback);
        !placed) {
      return placed.error();
    }
  }
  if (steps.fill) {
    if (auto filled = request.ports.fill->ensure(scratch, request.profile); !filled) {
      return filled.error();
    }
  }
  return diag::Done{};
}

// The fill of the design cell itself (a fill cell below it is not known to
// belong to this layout).
FillFreshness design_fill(const editor::EditorState& editor, const db::CellDef& design) {
  switch (fill::status(editor, design)) {
    case fill::FillStatus::current:
      return FillFreshness::current;
    case fill::FillStatus::stale:
      return FillFreshness::stale;
    case fill::FillStatus::none:
      break;
  }
  return FillFreshness::unknown;
}

bool port_available(const auto& port) {
  return port != nullptr && port->available();
}

/// Whether the fill port runs: not when the design has its own current fill
/// (or a fill cell Hefesto did not make); a stale one is the error, because
/// export never edits the user's cell (Q-TAPEOUT-343).
diag::Outcome<bool> plan_fill(const AssemblyRequest& request, const editor::EditorState& editor,
                              const db::CellDef& design) {
  if (!has_own_fill(design, request.profile.requirements.fill_cell)) {
    return true;
  }
  if (fill::status(editor, design) == fill::FillStatus::stale) {
    return diag::make(pcodes::kFillStale, "the fill of " + design.name() +
                                              " is stale: the layout changed after its fill was made, or the fill was "
                                              "not made by fillgen; run `fillgen run` and export again");
  }
  return false;
}

/// Which required steps a port runs; a step whose port is unavailable is
/// passed by an existing cell, skipped in a draft, or the error.
diag::Outcome<PortSteps> plan_steps(const AssemblyRequest& request, const std::map<std::string, int>& cells,
                                    const editor::EditorState& editor, const db::CellDef& design,
                                    AssemblyResult& result) {
  const Requires& r = request.profile.requirements;
  const std::string& design_name = design.name();
  PortSteps steps;
  // A cell the layout already has passes the step even when the port could
  // generate one: no second seal ring or fill (Q-TAPEOUT-332).
  steps.seal = r.seal_ring && port_available(request.ports.seal_ring) && !any_match(r.seal_ring_cell, cells, design_name);
  const bool fill_port = r.fill && port_available(request.ports.fill);
  if (fill_port) {
    auto runs = plan_fill(request, editor, design);
    if (!runs) {
      return runs.error();
    }
    steps.fill = runs.value();
  }
  if (r.seal_ring && !steps.seal) {
    auto step = unavailable_step("seal ring", codes::kSealRingUnavailable, r.seal_ring_cell, request, cells,
                                 design_name, result.warnings);
    if (step.error) {
      return *step.error;
    }
    result.seal_ring_skipped = step.skipped;
  }
  if (r.fill && !fill_port) {
    auto step =
        unavailable_step("fill", codes::kFillUnavailable, r.fill_cell, request, cells, design_name, result.warnings);
    if (step.error) {
      return *step.error;
    }
    result.fill_skipped = step.skipped;
  }
  return steps;
}

}  // namespace

bool has_own_fill(const db::CellDef& design, const std::vector<std::string>& patterns) {
  std::map<const db::CellDef*, int> children;
  for (const auto& use : design.uses()) {
    children[use->def] += use->array.is_array() ? 2 : 1;  // an array is more than one use
  }
  return std::any_of(children.begin(), children.end(), [&](const auto& child) {
    // Not a structured binding: the lambda below uses def, which Clang before 16 rejects.
    const db::CellDef* const def = child.first;
    const int count = child.second;
    if (def == nullptr) {
      return false;
    }
    if (fill::is_fill_cell(design, *def)) {
      return true;
    }
    return (count == 1 || !def->uses().empty()) &&
           std::any_of(patterns.begin(), patterns.end(), [&](const auto& p) { return glob_match(p, def->name()); });
  });
}

bool glob_match(std::string_view pattern, std::string_view name) noexcept {
  std::size_t p = 0;
  std::size_t n = 0;
  std::size_t star = std::string_view::npos;
  std::size_t resume = 0;
  while (n < name.size()) {
    if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == name[n])) {
      ++p;
      ++n;
    } else if (p < pattern.size() && pattern[p] == '*') {
      star = p++;
      resume = n;
    } else if (star != std::string_view::npos) {
      p = star + 1;
      n = ++resume;
    } else {
      return false;
    }
  }
  while (p < pattern.size() && pattern[p] == '*') {
    ++p;
  }
  return p == pattern.size();
}

diag::Outcome<AssemblyResult> assemble_top(const AssemblyRequest& request, editor::EditorState& editor) {
  const std::string& design_name = request.design_cell.empty() ? request.top : request.design_cell;
  db::CellDef* design = editor.cells.find(design_name);
  if (design == nullptr) {
    return diag::make(pcodes::kTopMissing, "cell " + design_name + " is not in the layout");
  }
  const std::map<std::string, int> cells = uses_below(*design);
  AssemblyResult result;
  result.assembled_top = design_name;
  auto planned = plan_steps(request, cells, editor, *design, result);
  if (!planned) {
    return planned.error();
  }
  const PortSteps steps = planned.value();
  if (auto ids = check_identification(request, cells); !ids) {
    return ids.error();
  }
  if (request.profile.requirements.fill) {
    result.fill = steps.fill ? FillFreshness::current : design_fill(editor, *design);
  }
  if (!steps.seal && !steps.fill) {
    return result;
  }
  UndoSuspended undo{editor.cells};
  auto scratch = make_scratch(request, *design, editor);
  if (!scratch) {
    return scratch.error();
  }
  result.assembled_top = request.top;
  result.scratch = true;
  if (auto ran = run_ports(request, steps, *scratch.value()); !ran) {
    discard_assembly(result, editor);
    return ran.error();
  }
  db::update_bounding_boxes(*scratch.value(), *editor.technology);
  return result;
}

void discard_assembly(const AssemblyResult& result, editor::EditorState& editor) {
  if (!result.scratch) {
    return;
  }
  UndoSuspended undo{editor.cells};
  if (db::CellDef* scratch = editor.cells.find(result.assembled_top); scratch != nullptr) {
    while (!scratch->uses().empty()) {
      (void)db::remove_use(*scratch->uses().back());
    }
    (void)editor.cells.remove(*scratch);
  }
}

}  // namespace hefesto::tapeout::shuttle
