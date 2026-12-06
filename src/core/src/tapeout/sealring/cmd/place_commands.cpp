// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `sealring wrap` and `sealring find` ("Seal ring command", "Wrap chip for
// every recipe", "Seal ring recognition"; design D8, D9, D11; Q-TAPEOUT-38,
// -39, -40, -42). Hefesto-native: no magic-compat branch.
// Owner: CMD.

#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/diag_codes.hpp"
#include "hefesto/ui/state.hpp"
#include "tapeout/sealring/cmd/subcommands.hpp"

namespace hefesto::tapeout::sealring::detail {

namespace {

using cmd::CommandResult;

CommandResult fail(diag::Diagnostic error) {
  return CommandResult::raised(std::move(error));
}

struct WrapArgs {
  std::optional<std::string> recipe;
  bool force = false;
};

diag::Outcome<WrapArgs> parse_wrap(const cmd::Invocation& inv) {
  WrapArgs args;
  for (std::size_t i = 1; i < inv.args.size(); ++i) {
    const std::string& word = inv.args[i];
    if (word == "-force") {
      args.force = true;
    } else if (!word.starts_with("-") && !args.recipe) {
      args.recipe = word;
    } else {
      return diag::make(codes::kUsage, "Usage: sealring wrap [<recipe>] [-force]");
    }
  }
  return args;
}

// The named recipe, or the technology's only one.
diag::Outcome<Recipe> wrap_recipe(const editor::EditorState& editor, const std::optional<std::string>& name) {
  const std::vector<Recipe> recipes = recipes_for(*editor.technology);
  if (name) {
    return find_recipe(recipes, *name, editor.technology->name());
  }
  if (recipes.size() == 1) {
    return recipes.front();
  }
  return find_recipe(recipes, "", editor.technology->name());
}

Decimal microns(db::Coord units, double nm_per_unit) {
  return Decimal{static_cast<std::int64_t>(std::llround(static_cast<double>(units) * nm_per_unit * 1000.0))};
}

// The request for the edit cell's boundary: the chip area (not -outer), in
// the working folder, with the program profile's ring width when it names one.
diag::Outcome<RingRequest> wrap_request(const editor::EditorState& editor, Recipe& recipe, bool force) {
  if (editor.edit_cell == nullptr) {
    return diag::make(codes::kUsage, "sealring wrap: no edit cell");
  }
  const ProgramSealPolicy policy = program_seal_policy(editor);
  if (auto allowed = check_program_policy(policy); !allowed) {
    return allowed.error();
  }
  if (policy.ring_width_nm && recipe.kind == Kind::native_gf180) {
    recipe.ring_per_side_nm = *policy.ring_width_nm;
  }
  const db::Rect boundary = place::chip_boundary(*editor.edit_cell);
  const double per_unit = place::nm_per_unit(editor);
  RingRequest request;
  request.recipe = recipe.name;
  request.width = microns(boundary.x1 - boundary.x0, per_unit);
  request.height = microns(boundary.y1 - boundary.y0, per_unit);
  request.force = force;
  return validate(recipe, request);
}

std::string um3(db::Coord units, double per_unit) {
  std::array<char, 32> text{};
  (void)std::snprintf(text.data(), text.size(), "%.3f", static_cast<double>(units) * per_unit / 1000.0);
  return text.data();
}

cmd::Value rect_value(const db::Rect& r, double per_unit) {
  return cmd::Value{cmd::Value::List{um3(r.x0, per_unit), um3(r.y0, per_unit), um3(r.x1, per_unit),
                                     um3(r.y1, per_unit)}};
}

}  // namespace

CommandResult run_wrap(cmd::CommandContext& ctx, editor::EditorState& editor, const cmd::Invocation& inv) {
  auto args = parse_wrap(inv);
  if (!args) {
    return fail(args.error());
  }
  auto recipe = wrap_recipe(editor, args.value().recipe);
  if (!recipe) {
    return fail(recipe.error());
  }
  auto request = wrap_request(editor, recipe.value(), args.value().force);
  if (!request) {
    return fail(request.error());
  }
  const CancelToken cancel{&ui::state(editor).interrupt_pending};
  auto wrapped = place::wrap_chip(ctx, editor, recipe.value(), request.value(), cancel);
  if (!wrapped) {
    return fail(wrapped.error());
  }
  return CommandResult::success(cmd::Value{wrapped.value().sealed_cell});
}

CommandResult run_find(const editor::EditorState& editor, const cmd::Invocation& inv) {
  if (inv.args.size() > 2) {
    return fail(diag::make(codes::kUsage, "Usage: sealring find [<cell>]"));
  }
  const db::CellDef* top = editor.edit_cell;
  if (inv.args.size() == 2) {
    top = editor.cells.find(inv.args[1]);
    if (top == nullptr) {
      return fail(diag::make(codes::kUsage, "sealring find: no cell named \"" + inv.args[1] + "\""));
    }
  }
  if (top == nullptr) {
    return CommandResult::success(cmd::Value{cmd::Value::List{}});
  }
  const auto ring = place::find_seal_ring(editor, *top);
  if (!ring) {
    return CommandResult::success(cmd::Value{cmd::Value::List{}});
  }
  const double per_unit = place::nm_per_unit(editor);
  return CommandResult::success(cmd::Value{cmd::Value::List{ring->recipe, ring->instance,
                                                            rect_value(ring->outer, per_unit),
                                                            rect_value(ring->inner, per_unit)}});
}

}  // namespace hefesto::tapeout::sealring::detail
