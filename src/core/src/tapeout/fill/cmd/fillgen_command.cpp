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
// - `fillgen run` and `fillgen clear` answer CORE-NOTIMPL-011 until the fill
//   flows land (tasks.md 5, 7.1); their options are checked first.
//
// Owner: COMMANDS.

#include <array>
#include <string>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/cmd/commands.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/not_implemented.hpp"
#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"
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

// `run` and `clear`: options checked, then CORE-NOTIMPL-011 (fill flows).
CommandResult fill_run(const std::vector<std::string>& args) {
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
  if (!words.value().positional.empty() || (layers && *layers != "x99" && *layers != "x28")) {
    return usage(kFillgenSynopsis);
  }
  return fail(not_implemented("fillgen " + args.front() + " (fill flows, tasks.md 5 and 7.1)"));
}

}  // namespace

CommandResult run_fillgen(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  const std::string_view sub = inv.args.empty() ? std::string_view{} : std::string_view{inv.args.front()};
  if (sub == "run" || sub == "clear") {
    return fill_run(inv.args);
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
