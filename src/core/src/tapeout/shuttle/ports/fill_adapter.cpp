// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// FillSessionPort: the shuttle FillPort onto fill::generate and fill::apply
// (openspec/changes/m13-tapeout-shuttle design.md D4, D7). See the header.
//
// Owner: INTEGRATION.

#include "hefesto/tapeout/shuttle/ports/fill_adapter.hpp"

#include <algorithm>
#include <utility>

#include "hefesto/cmd/context.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/cmd/commands.hpp"
#include "hefesto/tapeout/shuttle/codes.hpp"
#include "hefesto/ui/state.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

bool lists(const std::vector<LayerRef>& layers, fill::GdsPair gds) {
  return std::any_of(layers.begin(), layers.end(),
                     [&](const LayerRef& l) { return l.layer == gds.layer && l.datatype == gds.datatype; });
}

/// Whether the program takes the recipe's fill only after the x/28 remap.
bool needs_x28(const fill::Recipe& recipe, const ProgramProfile& profile) {
  const std::vector<LayerRef>& valid = profile.layers.valid;
  return !valid.empty() && !recipe.x28_map.empty() &&
         std::none_of(recipe.x28_map.begin(), recipe.x28_map.end(),
                      [&](const fill::GdsRemap& m) { return lists(valid, m.from); }) &&
         std::any_of(recipe.x28_map.begin(), recipe.x28_map.end(),
                     [&](const fill::GdsRemap& m) { return lists(valid, m.to); });
}

diag::Diagnostic unavailable(const ProgramProfile& profile, const std::string& why) {
  return diag::make(codes::kFillUnavailable, "fill required by " + profile.id + ": " + why);
}

/// Removes `dir` and the files directly in it (best effort).
void remove_folder(platform::FileSystem& files, const std::filesystem::path& dir) {
  if (diag::Outcome<std::vector<platform::Path>> entries = files.list(dir); entries.ok()) {
    for (const platform::Path& entry : entries.value()) {
      (void)files.remove(entry);
    }
  }
  (void)files.remove(dir);
}

}  // namespace

FillSessionPort::FillSessionPort(cmd::CommandContext& ctx, editor::EditorState& editor,
                                 std::filesystem::path fill_root)
    : ctx_(ctx), editor_(editor), fill_root_(std::move(fill_root)) {}

FillSessionPort::~FillSessionPort() {
  const undo::ScopedSuspend quiet{editor_.undo};
  for (const std::string& name : cells_) {
    db::CellDef* cell = editor_.cells.find(name);
    if (cell == nullptr || !editor_.cells.check_removable(*cell).ok()) {
      continue;
    }
    while (!cell->uses().empty()) {
      (void)db::remove_use(*cell->uses().back());
    }
    (void)editor_.cells.remove(*cell);
  }
  if (!run_dir_.empty()) {
    remove_folder(ctx_.services().files, run_dir_);
  }
}

bool FillSessionPort::available() const {
  return editor_.technology != nullptr && fill::session_recipe(ctx_, editor_).ok();
}

diag::Outcome<FillState> FillSessionPort::ensure(db::CellDef& top, const ProgramProfile& profile) {
  if (fill::status(editor_, top) == fill::FillStatus::current) {
    return FillState::fresh;
  }
  diag::Outcome<fill::SessionRecipe> found = fill::session_recipe(ctx_, editor_);
  if (!found.ok()) {
    return unavailable(profile, found.error().text);
  }
  fill::SessionRecipe& session = found.value();
  for (diag::Diagnostic note : session.rejected) {
    note.severity = diag::Severity::warning;
    ctx_.emit(note);
  }
  if (needs_x28(session.recipe, profile)) {
    session.recipe.options.gds_layers = fill::GdsLayers::x28;
  }
  fill::FillRequest request;
  request.session = &editor_;
  request.top = &top;
  request.recipe = &session.recipe;
  request.rules = session.rules ? &*session.rules : nullptr;
  request.controls.limits = session.limits;
  request.controls.cancel = &ui::state(editor_).interrupt_pending;
  request.host = fill::FillHost{&ctx_.registry(), &ctx_.services(), ctx_.project().compat.magic_compat};
  if (session.recipe.kind == fill::RecipeKind::magic_tiled_style && run_dir_.empty()) {
    diag::Outcome<platform::Path> made = ctx_.services().files.create_private_directory(fill_root_, "run-");
    if (!made.ok()) {
      return unavailable(profile, "no private folder could be made under " + fill_root_.string() + ": " +
                                      made.error().text);
    }
    run_dir_ = made.value();
  }
  if (!run_dir_.empty()) {
    request.controls.output_dir = run_dir_;
  }
  diag::Outcome<fill::FillResult> filled = fill::generate(request);
  if (!filled.ok()) {
    return unavailable(profile, filled.error().code + ": " + filled.error().text);
  }
  for (const diag::Diagnostic& note : filled.value().notes) {
    ctx_.emit(note);
  }
  std::vector<std::string> made{filled.value().plan.cell_name};
  const std::vector<std::string>& tiles = filled.value().plan.tile_cells;
  made.insert(made.end(), tiles.begin(), tiles.end());
  const undo::ScopedSuspend quiet{editor_.undo};
  if (diag::Status applied = fill::apply(editor_, top, std::move(filled).value()); !applied.ok()) {
    return unavailable(profile, applied.error().code + ": " + applied.error().text);
  }
  cells_.insert(cells_.end(), made.begin(), made.end());
  return FillState::regenerated;
}

}  // namespace hefesto::tapeout::shuttle
