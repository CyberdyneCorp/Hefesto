// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `block place | halo | supply | check | pdn` (digital-flow-mixed-signal
// "Placing block instances", "Placement halo and keep-out", "Supply hookup";
// Q-DIGITAL-11, -31, -34). Results are Tcl lists; findings are emitted as
// diagnostics of their own severity. Registering the table also installs the
// digital hooks H3 and H5 (install_place_hooks, idempotent).
//
//   block place <name> <x> <y> [<orientation>] [-name <instance>]
//                                       -> the instance name
//   block halo <name> [<microns>]       -> the halo (after setting it)
//   block supply map <instance> [<pin> <net>]...
//                                       -> {<pin> <net> ...} (effective map)
//   block supply check [<cell>]         -> {{<code> <text>} ...}
//   block supply strap <instance> <pin> <layer> <x> <y>
//                                       -> {x0 y0 x1 y1} of the strap
//   block check [<cell>]                -> halo and supply findings, as supply check
//   block pdn [<cell>]                  -> {<entry> ...} (desktop only)
//
// Owner: PLACE.

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "digital/cmd/subcommands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/db/diag_codes.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/place/place.hpp"
#include "hefesto/digital/supply/supply.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::digital::detail {

namespace {

using cmd::CommandContext;
using cmd::CommandResult;
using cmd::Invocation;
using cmd::Value;

constexpr std::string_view kPlaceUsage = "Usage: block place <name> <x> <y> [<orientation>] [-name <instance>]";
constexpr std::string_view kHaloUsage = "Usage: block halo <name> [<microns>]";
constexpr std::string_view kSupplyUsage =
    "Usage: block supply map <instance> [<pin> <net>]... | check [<cell>] | strap <instance> <pin> <layer> <x> <y>";

diag::Diagnostic no_session() {
  return diag::make(db::codes::kNoEditCell, "No layout session.");
}

/// `name` (or, when empty, the edit cell, else the current window's root).
db::CellDef* cell_named(editor::EditorState& ed, std::string_view name) {
  if (!name.empty()) {
    return ed.cells.find(name);
  }
  return ed.edit_cell != nullptr ? ed.edit_cell : ed.edit_root;
}

/// The block cell `name`, loaded through the block store on first use.
db::CellDef* block_cell(editor::EditorState& ed, std::string_view name) {
  db::CellDef* def = ed.cells.find(name);
  if (def == nullptr && block_store(ed).find(name) != nullptr) {
    (void)block_store(ed).load(ed, name);
    def = ed.cells.find(name);
  }
  return def != nullptr && block_name_of(*def) ? def : nullptr;
}

diag::Diagnostic no_block(std::string_view name) {
  return diag::make(codes::kBadName, "No block named \"" + std::string{name} + "\" is loaded.");
}

Value findings_value(CommandContext& ctx, const std::vector<diag::Diagnostic>& findings) {
  Value::List out;
  for (const diag::Diagnostic& d : findings) {
    ctx.emit(d);
    out.emplace_back(Value::List{Value{d.code}, Value{d.text}});
  }
  return Value{std::move(out)};
}

Value rect_value(const db::Rect& r) {
  return Value{Value::List{Value{std::int64_t{r.x0}}, Value{std::int64_t{r.y0}}, Value{std::int64_t{r.x1}},
                           Value{std::int64_t{r.y1}}}};
}

// --- place ---------------------------------------------------------------------

struct PlaceArgs {
  std::string block;
  DecimalPoint at;
  DefOrientation orientation = DefOrientation::n;
  std::optional<std::string> name;
};

std::optional<PlaceArgs> place_args(const Invocation& inv, std::optional<diag::Diagnostic>& error) {
  const std::vector<std::string>& a = inv.args;
  if (a.size() < 4) {
    return std::nullopt;
  }
  PlaceArgs out{a[1], DecimalPoint{a[2], a[3]}, DefOrientation::n, std::nullopt};
  for (std::size_t i = 4; i < a.size(); ++i) {
    if (a[i] == "-name" && i + 1 < a.size()) {
      out.name = a[++i];
      continue;
    }
    const auto o = parse_def_orientation(a[i]);
    if (!o) {
      error = diag::make(codes::kBadOrientation, "Unknown orientation \"" + a[i] + "\" (expected N, S, E, W, FN, "
                                                                                 "FS, FE or FW).");
      return std::nullopt;
    }
    out.orientation = *o;
  }
  return out;
}

CommandResult place_cmd(CommandContext& ctx, const Invocation& inv) {
  editor::EditorState* ed = ctx.editor();
  if (ed == nullptr) {
    return fail(no_session());
  }
  std::optional<diag::Diagnostic> error;
  const std::optional<PlaceArgs> args = place_args(inv, error);
  if (!args) {
    return error ? fail(std::move(*error)) : usage(std::string{kPlaceUsage});
  }
  db::CellDef* parent = ed->edit_cell;
  if (parent == nullptr || parent->flags().no_edit) {
    return fail(diag::make(db::codes::kNoEditCell, "No editable cell to place the block in."));
  }
  db::CellDef* block = block_cell(*ed, args->block);
  if (block == nullptr) {
    return fail(no_block(args->block));
  }
  auto placed = place_block(*ed, *parent, *block, args->at, args->orientation, args->name);
  if (!placed) {
    return fail(placed.error());
  }
  return CommandResult::success(Value{placed.value()->id});
}

// --- halo ------------------------------------------------------------------------

CommandResult halo_cmd(CommandContext& ctx, const Invocation& inv) {
  editor::EditorState* ed = ctx.editor();
  if (ed == nullptr) {
    return fail(no_session());
  }
  if (inv.args.size() < 2 || inv.args.size() > 3) {
    return usage(std::string{kHaloUsage});
  }
  if (inv.args.size() == 3) {
    if (auto set = set_block_halo(*ed, inv.args[1], inv.args[2]); !set) {
      return fail(set.error());
    }
  }
  return CommandResult::success(Value{block_halo(*ed, inv.args[1])});
}

// --- supply ----------------------------------------------------------------------

CommandResult supply_map_cmd(editor::EditorState& ed, const Invocation& inv) {
  db::CellDef* parent = cell_named(ed, {});
  if (inv.args.size() < 3 || inv.args.size() % 2 == 0 || parent == nullptr) {
    return usage(std::string{kSupplyUsage});
  }
  const std::string& instance = inv.args[2];
  if (inv.args.size() > 3) {
    SupplyMap pins;
    for (std::size_t i = 3; i + 1 < inv.args.size(); i += 2) {
      pins[inv.args[i]] = inv.args[i + 1];
    }
    if (auto set = set_supply_pins(ed, *parent, instance, pins); !set) {
      return fail(set.error());
    }
  }
  Value::List out;
  for (const auto& [pin, net] : effective_supply_map(*parent, instance)) {
    out.emplace_back(pin);
    out.emplace_back(net);
  }
  return CommandResult::success(Value{std::move(out)});
}

CommandResult supply_check_cmd(CommandContext& ctx, editor::EditorState& ed, const Invocation& inv) {
  db::CellDef* parent = cell_named(ed, inv.args.size() > 2 ? inv.args[2] : std::string{});
  if (parent == nullptr) {
    return usage(std::string{kSupplyUsage});
  }
  auto report = supply_check(ed, *parent);
  if (!report) {
    return fail(report.error());
  }
  return CommandResult::success(findings_value(ctx, report.value().findings));
}

CommandResult supply_strap_cmd(CommandContext& ctx, editor::EditorState& ed, const Invocation& inv) {
  if (inv.args.size() != 7) {
    return usage(std::string{kSupplyUsage});
  }
  const StrapRequest request{inv.args[2], inv.args[3], inv.args[4], inv.args[5], inv.args[6]};
  auto drawn = run_strap(ed, request);
  if (!drawn) {
    return fail(drawn.error());
  }
  for (const diag::Diagnostic& d : drawn.value().drc) {
    ctx.emit(d);
  }
  return CommandResult::success(rect_value(drawn.value().area));
}

CommandResult supply_cmd(CommandContext& ctx, const Invocation& inv) {
  editor::EditorState* ed = ctx.editor();
  if (ed == nullptr) {
    return fail(no_session());
  }
  const std::string_view what = inv.args.size() > 1 ? std::string_view{inv.args[1]} : std::string_view{};
  if (what == "map") {
    return supply_map_cmd(*ed, inv);
  }
  if (what == "check") {
    return supply_check_cmd(ctx, *ed, inv);
  }
  if (what == "strap") {
    return supply_strap_cmd(ctx, *ed, inv);
  }
  return usage(std::string{kSupplyUsage});
}

// --- check, pdn ----------------------------------------------------------------------

CommandResult check_cmd(CommandContext& ctx, const Invocation& inv) {
  editor::EditorState* ed = ctx.editor();
  if (ed == nullptr) {
    return fail(no_session());
  }
  db::CellDef* parent = cell_named(*ed, inv.args.size() > 1 ? inv.args[1] : std::string{});
  if (parent == nullptr || inv.args.size() > 2) {
    return usage("Usage: block check [<cell>]");
  }
  std::vector<diag::Diagnostic> all;
  for (Finding& f : halo_findings(*ed, *parent)) {
    all.push_back(std::move(f.diagnostic));
  }
  auto report = supply_check(*ed, *parent);
  if (!report) {
    return fail(report.error());
  }
  for (diag::Diagnostic& d : report.value().findings) {
    all.push_back(std::move(d));
  }
  return CommandResult::success(findings_value(ctx, all));
}

CommandResult pdn_cmd(CommandContext& ctx, const Invocation& inv) {
  editor::EditorState* ed = ctx.editor();
  if (ed == nullptr) {
    return fail(no_session());
  }
  if (block_store(*ed).platform() != HostPlatform::desktop) {
    return fail(diag::make(codes::kDesktopOnly, "block pdn is available only in the desktop app on Linux and macOS."));
  }
  db::CellDef* parent = cell_named(*ed, inv.args.size() > 1 ? inv.args[1] : std::string{});
  if (parent == nullptr || inv.args.size() > 2) {
    return usage("Usage: block pdn [<cell>]");
  }
  const PdnOutput pdn = pdn_output(*ed, *parent);
  for (const diag::Diagnostic& d : pdn.warnings) {
    ctx.emit(d);
  }
  Value::List out;
  for (const std::string& entry : pdn.entries) {
    out.emplace_back(entry);
  }
  return CommandResult::success(Value{std::move(out)});
}

}  // namespace

std::vector<Subcommand> block_place_subcommands() {
  install_place_hooks();
  return {
      {"place", "<name> <x> <y> [<orientation>] [-name <instance>]", place_cmd},
      {"halo", "<name> [<microns>]", halo_cmd},
      {"supply", "map|check|strap ...", supply_cmd},
      {"check", "[<cell>]", check_cmd},
      {"pdn", "[<cell>]", pdn_cmd},
  };
}

}  // namespace hefesto::digital::detail
