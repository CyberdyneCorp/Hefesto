// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `fillgen run|clear|status|recipe|nofill` (spec "Fill and density
// commands"; design D12; Q-TAPEOUT-44, -48, -49):
// - `fillgen status` prints and returns none, current or stale for the
//   window's root cell;
// - `fillgen recipe list [<pdk>]` returns {id kind default origin} per
//   recipe; `fillgen recipe show <id>` a key/value list;
// - `fillgen nofill add|remove|list [<use>...]` edits HEFESTO_NOFILL on the
//   root cell for the named uses, else the current use; `list` returns the
//   marked ids;
// - `fillgen run [<layout>]` generates fill (sky130 tiled, gf180mcu metfill;
//   a named layout is read into the session first, Q-TAPEOUT-310) and applies
//   it as one undo step; `fillgen clear` removes the fill (round 3).
//
// Owner: COMMANDS.

#include <array>
#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/gen/progress.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"
#include "hefesto/tapeout/fill/cmd/commands.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"
#include "hefesto/tapeout/fill/sky130/tiled.hpp"
#include "hefesto/ui/state.hpp"
#include "internal.hpp"

namespace hefesto::tapeout::fill::cmd_detail {

namespace {

constexpr std::array<std::string_view, 3> kRunValues = {"-recipe", "-gds_layers", "-o"};
constexpr std::array<std::string_view, 1> kRunFlags = {"-keep"};

std::string kind_name(RecipeKind kind) {
  switch (kind) {
    case RecipeKind::magic_tiled_style:
      return "magic-tiled-style";
    case RecipeKind::magic_paint_style:
      return "magic-paint-style";
    case RecipeKind::native:
      break;
  }
  return "native";
}

std::string status_name(FillStatus status) {
  switch (status) {
    case FillStatus::current:
      return "current";
    case FillStatus::stale:
      return "stale";
    case FillStatus::none:
      break;
  }
  return "none";
}

db::CellDef* require_root(const editor::EditorState& editor, diag::Diagnostic& error) {
  db::CellDef* top = root_cell(editor);
  if (top == nullptr) {
    error = diag::make(codes::kNoRecipe, "fillgen: no layout is open.");
  }
  return top;
}

CommandResult fill_status(const editor::EditorState& editor) {
  diag::Diagnostic error;
  const db::CellDef* top = require_root(editor, error);
  if (top == nullptr) {
    return fail(error);
  }
  return CommandResult::success(cmd::Value{status_name(status(editor, *top))});
}

cmd::Value recipe_row(const Recipe& r) {
  return cmd::Value::List{r.id, kind_name(r.kind), std::int64_t{r.is_default ? 1 : 0}, r.origin};
}

cmd::Value recipe_details(const Recipe& r) {
  cmd::Value::List layers;
  for (const FillLayer& l : r.layers) {
    layers.emplace_back(l.name);
  }
  return cmd::Value::List{"id",       r.id,        "kind",       kind_name(r.kind),
                          "tech",     r.tech,      "style",      r.style,
                          "rule_set", r.rule_set,  "gds_layers", r.options.gds_layers == GdsLayers::x28 ? "x28" : "x99",
                          "layers",   cmd::Value{std::move(layers)}, "origin", r.origin};
}

CommandResult fill_recipe(cmd::CommandContext& ctx, const editor::EditorState& editor, const Words& words) {
  const std::string action = words.positional.empty() ? std::string{} : words.positional.front();
  const bool list = action == "list" && words.positional.size() <= 2;
  if (!list && !(action == "show" && words.positional.size() == 2)) {
    return usage(kFillgenSynopsis);
  }
  const std::string variant = list && words.positional.size() == 2 ? words.positional[1] : pdk_variant(editor);
  diag::Outcome<RecipeCatalog> catalog = catalog_for(ctx, editor, variant);
  if (!catalog.ok()) {
    return fail(catalog.error());
  }
  if (!list) {
    const Recipe* recipe = find_recipe(catalog.value(), words.positional[1]);
    return recipe != nullptr ? CommandResult::success(recipe_details(*recipe))
                             : fail(diag::make(codes::kNoRecipe, "Unknown fill recipe '" + words.positional[1] + "'."));
  }
  cmd::Value::List rows;
  for (const Recipe& r : catalog.value().recipes) {
    rows.push_back(recipe_row(r));
  }
  return CommandResult::success(cmd::Value{std::move(rows)});
}

CommandResult fill_nofill(editor::EditorState& editor, const Words& words) {
  const std::string action = words.positional.empty() ? std::string{} : words.positional.front();
  if (action != "add" && action != "remove" && action != "list") {
    return usage(kFillgenSynopsis);
  }
  diag::Diagnostic error;
  db::CellDef* top = require_root(editor, error);
  if (top == nullptr) {
    return fail(error);
  }
  if (action != "list") {
    std::vector<std::string> uses(words.positional.begin() + 1, words.positional.end());
    if (uses.empty() && !editor.current_use.empty()) {
      uses.push_back(editor.current_use);
    }
    if (uses.empty()) {
      return fail(diag::make(codes::kNoFillUse, "fillgen nofill " + action + ": no use named or current."));
    }
    for (const std::string& use : uses) {
      if (diag::Status set = set_nofill(editor, *top, use, action == "add"); !set.ok()) {
        return fail(set.error());
      }
    }
  }
  cmd::Value::List ids;
  for (const std::string& id : nofill_uses(*top)) {
    ids.emplace_back(id);
  }
  return CommandResult::success(cmd::Value{std::move(ids)});
}

bool is_mag_file(const std::string& word) {
  const std::string_view w{word};
  return w.ends_with(".mag") || w.ends_with(".mag.gz");
}

// The top cell of `fillgen run <layout>`: the cell named after the file
// (generate_fill.py's top), read into the session first when it is not
// there yet (Q-TAPEOUT-310).
diag::Outcome<db::CellDef*> layout_top(cmd::CommandContext& ctx, editor::EditorState& editor,
                                       const std::string& layout) {
  const std::string stem = layout_stem(layout);
  if (!ctx.services().files.exists(std::filesystem::path{layout})) {
    // `load` of a missing file would make an empty cell to fill.
    return diag::make(codes::kNoRecipe, "fillgen run: no layout file '" + layout + "'.");
  }
  if (db::CellDef* top = editor.cells.find(stem); top != nullptr) {
    return top;
  }
  const std::filesystem::path path{layout};
  const std::vector<std::string> read = is_mag_file(layout)
                                            ? std::vector<std::string>{"load", (path.parent_path() / stem).string()}
                                            : std::vector<std::string>{"gds", "read", layout};
  const CommandResult done = run_nested(ctx, read);
  db::CellDef* top = editor.cells.find(stem);
  if (!done.ok() || top == nullptr) {
    return diag::make(codes::kNoRecipe, "fillgen run: no top cell '" + stem + "' after reading " + layout + ".");
  }
  return top;
}

// The recipe of the run: -recipe, else the PDK's default; then the
// command line's -gds_layers and -keep (Q-TAPEOUT-79).
diag::Outcome<Recipe> run_recipe(cmd::CommandContext& ctx, const editor::EditorState& editor, const Words& words) {
  const std::string variant = pdk_variant(editor);
  diag::Outcome<RecipeCatalog> catalog = catalog_for(ctx, editor, variant);
  if (!catalog.ok()) {
    return catalog.error();
  }
  const std::optional<std::string> id = words.value("-recipe");
  const Recipe* recipe = id ? find_recipe(catalog.value(), *id) : default_recipe(catalog.value(), variant);
  if (recipe == nullptr) {
    return diag::make(codes::kNoRecipe, id ? "Unknown fill recipe '" + *id + "'."
                                           : "No fill recipe for the PDK '" + variant + "'.");
  }
  Recipe out = *recipe;
  if (const std::optional<std::string> layers = words.value("-gds_layers")) {
    out.options.gds_layers = *layers == "x28" ? GdsLayers::x28 : GdsLayers::x99;
  }
  out.options.keep_tiles = out.options.keep_tiles || words.flag("-keep");
  return out;
}

// generate() through the session's long-operation host when present
// (progress per tile, Cancel), else directly; the interrupt flag cancels.
diag::Outcome<FillResult> run_generate(editor::EditorState& editor, FillRequest request) {
  std::atomic<bool>& interrupt = ui::state(editor).interrupt_pending;
  request.controls.cancel = &interrupt;
  const mask::ProgressHost& job = editor.mask.write_host;
  if (!job) {
    return generate(request);
  }
  diag::Outcome<FillResult> out = diag::make(codes::kFillCancelled, "Fill generation was cancelled.");
  (void)job("fillgen " + request.top->name(), [&](const mask::Progress* progress) {
    if (progress != nullptr) {
      request.controls.progress = [progress](std::uint64_t done, std::uint64_t total) {
        progress->update(total > 0 ? static_cast<double>(done) / static_cast<double>(total) : 0.0);
      };
      request.controls.cancel = progress->cancel != nullptr ? progress->cancel : &interrupt;
    }
    out = generate(request);
    return out ? CommandResult::success() : CommandResult::failure(out.error());
  });
  return out;
}

diag::Outcome<db::CellDef*> run_top(cmd::CommandContext& ctx, editor::EditorState& editor, const Words& words) {
  if (!words.positional.empty()) {
    return layout_top(ctx, editor, words.positional.front());
  }
  diag::Diagnostic error;
  db::CellDef* top = require_root(editor, error);
  if (top == nullptr) {
    return error;
  }
  return top;
}

// Whether `fillgen run <layout>` reads the file: not when the session holds
// the file's cell with unsaved edits, whose fill and digest would then
// describe different layouts; that cell is filled from the session, as
// `fillgen run` without a layout fills it (Q-TAPEOUT-317).
bool fill_from_file(const editor::EditorState& editor, const Words& words) {
  if (words.positional.empty()) {
    return false;
  }
  const db::CellDef* open = editor.cells.find(layout_stem(words.positional.front()));
  return open == nullptr || !open->flags().modified;
}

// `fillgen run [<layout>] [-recipe <id>] [-gds_layers x99|x28] [-keep]
// [-o <dir>]`: generate, then apply as one undo step. Result: `pass`, or
// `fail` when a window stays below its minimum (TAPEOUT-FILLGEN-007).
CommandResult fill_generate(cmd::CommandContext& ctx, editor::EditorState& editor, const Words& words) {
  const bool from_file = fill_from_file(editor, words);
  diag::Outcome<db::CellDef*> top = run_top(ctx, editor, words);
  if (!top.ok()) {
    return fail(top.error());
  }
  diag::Outcome<Recipe> recipe = run_recipe(ctx, editor, words);
  if (!recipe.ok()) {
    return fail(recipe.error());
  }
  FillRequest request;
  request.session = &editor;
  request.top = top.value();
  request.recipe = &recipe.value();
  request.controls.keep_tiles = recipe.value().options.keep_tiles;
  if (const std::optional<std::string> out = words.value("-o")) {
    request.controls.output_dir = std::filesystem::path{*out};
  }
  request.host = FillHost{&ctx.registry(), &ctx.services(), ctx.project().compat.magic_compat};
  if (from_file) {
    request.layout = std::filesystem::path{words.positional.front()};
  }
  diag::Outcome<FillResult> result = run_generate(editor, std::move(request));
  if (!result.ok()) {
    return fail(result.error());
  }
  for (const diag::Diagnostic& note : result.value().notes) {
    ctx.emit(note);
  }
  const bool short_window = !result.value().shortfalls.empty();
  if (diag::Status applied = apply(editor, *top.value(), std::move(result).value()); !applied.ok()) {
    return fail(applied.error());
  }
  return CommandResult::success(cmd::Value{short_window ? "fail" : "pass"});
}

// `run` and `clear`: options checked, then the fill flows (round 3).
CommandResult fill_run(cmd::CommandContext& ctx, const std::vector<std::string>& args) {
  const bool run = args.front() == "run";
  diag::Outcome<Words> words = split_words(args, 1, run ? std::span<const std::string_view>{kRunValues}
                                                        : std::span<const std::string_view>{},
                                           run ? std::span<const std::string_view>{kRunFlags}
                                               : std::span<const std::string_view>{},
                                           kFillgenSynopsis);
  if (!words.ok()) {
    return fail(words.error());
  }
  const std::optional<std::string> layers = words.value().value("-gds_layers");
  const std::size_t most = run ? 1 : 0;
  if (words.value().positional.size() > most || (layers && *layers != "x99" && *layers != "x28")) {
    return usage(kFillgenSynopsis);
  }
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return fail(editor.error());
  }
  if (run) {
    return fill_generate(ctx, *editor.value(), words.value());
  }
  diag::Diagnostic error;
  db::CellDef* top = require_root(*editor.value(), error);
  if (top == nullptr) {
    return fail(error);
  }
  const diag::Status cleared = clear_fill(*editor.value(), *top);
  return cleared.ok() ? CommandResult::success(cmd::Value{status_name(status(*editor.value(), *top))})
                      : fail(cleared.error());
}

}  // namespace

CommandResult run_fillgen(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  const std::string_view sub = inv.args.empty() ? std::string_view{} : std::string_view{inv.args.front()};
  if (sub == "run" || sub == "clear") {
    return fill_run(ctx, inv.args);
  }
  if (sub != "status" && sub != "recipe" && sub != "nofill") {
    return usage(kFillgenSynopsis);
  }
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return fail(editor.error());
  }
  if (sub == "status") {
    return inv.args.size() == 1 ? fill_status(*editor.value()) : usage(kFillgenSynopsis);
  }
  diag::Outcome<Words> words = split_words(inv.args, 1, {}, {}, kFillgenSynopsis);
  if (!words.ok()) {
    return fail(words.error());
  }
  return sub == "recipe" ? fill_recipe(ctx, *editor.value(), words.value()) : fill_nofill(*editor.value(), words.value());
}

}  // namespace hefesto::tapeout::fill::cmd_detail
