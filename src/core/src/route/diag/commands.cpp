// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `*iroute` (debug, help, parms) and `*mzroute` (debug, dumpEstimates,
// dumpTags, help, numberLine, parms, plane, version): the developer
// diagnostics of the routers (capability router-maze-iroute "Interactive
// router diagnostics"; design D12). Informative: they print, set the
// session's debug flags and never change the layout. Magic's texts are
// kept, with these differences (Q-LEGACY-124, -125):
//   - `dumpEstimates` prints the estimate plane the last route kept, which
//     it keeps only when `*iroute debug noclean` is set (Magic skips
//     MZClean then); without it Magic's "No estimate plane!" lines, as
//     LEG-MZ-13 shows. A tile is named by its 1-based position in the
//     plane's enumeration order, printed with Magic's `%lx` (hexadecimal
//     without `0x`: the tenth tile is `tile a`), not by its memory address;
//   - the spacing and bloat columns of `parms` list the defined types only
//     (as Q-LEGACY-35 for `iroute spacings`). The effective width and the
//     bloats are Magic's with magic-compat ON (zero until a route derives
//     them for the irouter copy); OFF shows the derived values always;
//   - the `--more--` pager line is printed but never waits for input;
//   - `plane` has nothing to show: the blockage planes belong to each
//     route call (design D4) and no `__BLOCK` cell exists; `dumpTags` finds
//     no tags after a route for the same reason.
//
// Ported from Magic VLSI 8.3.694 irouter/irTestCmd.c, mzrouter/
// mzTestCmd.c, mzrouter/mzDebug.c (MZPrintRLs, MZPrintRCs, mzPrintRT,
// mzDumpTags), mzrouter/mzEstimate.c (mzDumpEstimates), mzrouter/
// mzNumLine.c and debug/debugFlags.c (DebugShow, DebugSet), Copyright (C)
// 1985, 1987, 1990 Michael H. Arnold, Walter S. Scott and the Regents of
// the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#include "hefesto/route/diag/commands.hpp"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "db/edit_util.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tech/technology.hpp"
#include "route/iroute/internal.hpp"

namespace hefesto::route {

namespace {

using iroute_detail::Console;
using iroute_detail::long_name;
using iroute_detail::lookup;

constexpr std::string_view kDiagReport = "ROUTE-DIAG-001";
constexpr std::string_view kDiagError = "ROUTE-DIAG-002";

/// One `*iroute` / `*mzroute` call.
struct DiagRequest {
  editor::EditorState& editor;
  IrouteSession& session;
  Console& out;
  const cmd::Invocation& inv;
  std::string_view command;  // "*iroute" or "*mzroute"
  bool magic_compat = true;

  [[nodiscard]] int argc() const noexcept { return static_cast<int>(inv.args.size()) + 1; }
  [[nodiscard]] std::string_view argv(int i) const {
    return i == 0 ? command : std::string_view{inv.args[static_cast<std::size_t>(i - 1)]};
  }
  [[nodiscard]] const tech::Technology* tech() const { return editor.technology.get(); }
};

using DiagHandler = void (*)(DiagRequest&);

struct DiagSubcommand {
  std::string_view name;
  DiagHandler handler;
  std::string_view comment;
  std::string_view usage;
};

// --- debug flags (DebugShow, DebugSet) ---------------------------------------

struct DebugFlag {
  std::string_view name;
  bool* value;
};

void debug_show(DiagRequest& q, std::span<const DebugFlag> flags) {
  for (const DebugFlag& f : flags) {
    std::array<char, 64> line{};
    (void)std::snprintf(line.data(), line.size(), "%-5.5s ", *f.value ? "TRUE" : "FALSE");
    q.out.print(std::string{line.data()} + std::string{f.name} + "\n");
  }
}

void debug_set(DiagRequest& q, std::span<const DebugFlag> flags, std::string_view client, std::string_view flag,
               bool value) {
  std::array<std::string_view, 4> names{};
  for (std::size_t i = 0; i < flags.size() && i < names.size(); ++i) {
    names[i] = flags[i].name;
  }
  const int which = lookup(flag, std::span<const std::string_view>{names.data(), flags.size()});
  if (which >= 0) {
    *flags[static_cast<std::size_t>(which)].value = value;
    return;
  }
  q.out.error(kDiagError,
              "Unrecognized flag '" + std::string{flag} + "' for client '" + std::string{client} + "' (ignored)");
  std::string valid = "Valid flags are:  ";
  for (const DebugFlag& f : flags) {
    valid += std::string{f.name} + " ";
  }
  q.out.error(kDiagError, std::move(valid));
}

/// irDebugTstCmd / mzDebugTstCmd. `bad_value` is the error of an
/// unparseable value (Magic's irouter names the flag there).
void debug_cmd(DiagRequest& q, std::span<const DebugFlag> flags, std::string_view client, std::string bad_value) {
  if (q.argc() > 4) {
    q.out.print("Too many args on '" + std::string{q.command} + " debug'\n");
    return;
  }
  if (q.argc() < 4) {
    debug_show(q, flags);
    return;
  }
  bool value = false;
  q.out.print(iroute_detail::noisy_bool(q.out, value, q.argv(3)));
  if (iroute_detail::magic_bool(q.argv(3))) {
    q.out.print("\n");
    debug_set(q, flags, client, q.argv(2), value);
  } else {
    q.out.error(kDiagError, std::move(bad_value));
  }
}

void iroute_debug(DiagRequest& q) {
  const std::array<DebugFlag, 2> flags = {{{"endpts", &q.session.iroute_debug.end_points},
                                           {"noclean", &q.session.iroute_debug.no_clean}}};
  debug_cmd(q, flags, "irouter", "Unknown boolean value " + std::string{q.argc() > 2 ? q.argv(2) : ""});
}

void mzroute_debug(DiagRequest& q) {
  const std::array<DebugFlag, 2> flags = {{{"steppath", &q.session.maze_debug.step_path},
                                           {"maze", &q.session.maze_debug.maze}}};
  debug_cmd(q, flags, "mzrouter",
            "Bad boolean value " + std::string{q.argc() > 3 ? q.argv(3) : ""} + "---try true or false.");
}

// --- parms (MZPrintRLs, MZPrintRCs) -----------------------------------------

/// TxMore(""): the pager line; nothing is read.
void more(DiagRequest& q) {
  q.out.print(" --more-- (Hit <RETURN> to continue)");
}

std::string spacing_list(const tech::Technology& tech, const RouteType& route) {
  std::string text;
  for (std::size_t i = 0; i < route.spacing.size(); ++i) {
    if (route.spacing[i] >= 0) {
      text += long_name(tech, static_cast<tech::TileType>(i)) + "(" + std::to_string(route.spacing[i]) + ") ";
    }
  }
  if (route.subcell_spacing >= 0) {
    text += "SUBCELL(" + std::to_string(route.subcell_spacing) + ") ";
  }
  return text;
}

/// A route type with what mzComputeDerivedParms derives from it
/// (mzSubrs.c): a layer stands alone, a contact takes the maximum over
/// itself and its two layers. `computed` is false while Magic would still
/// show the zeroed values of the technology load (magic-compat ON before
/// the first route, Q-LEGACY-125).
struct DerivedType {
  std::array<const RouteType*, 3> parts{};
  bool computed = true;
};

constexpr std::size_t kSubcellSlot = static_cast<std::size_t>(-1);

int slot_spacing(const RouteType& r, std::size_t slot) {
  if (slot == kSubcellSlot) {
    return r.subcell_spacing;
  }
  return slot < r.spacing.size() ? r.spacing[slot] : -1;
}

/// rt_bloatBot (`top` false) or rt_bloatTop of `slot`; -1 when no part has
/// a spacing rule for it.
int bloat(const DerivedType& d, std::size_t slot, bool top) {
  int value = -1;
  for (const RouteType* part : d.parts) {
    const int spacing = part != nullptr ? slot_spacing(*part, slot) : -1;
    if (spacing >= 0) {
      value = std::max(value, top ? spacing : part->width + spacing - 1);
    }
  }
  return value;
}

/// rt_effWidth.
int eff_width(const DerivedType& d) {
  int width = 0;
  for (const RouteType* part : d.parts) {
    width = part != nullptr ? std::max(width, part->width) : width;
  }
  return width;
}

/// mzPrintRT's bloat line: the defined types whose bloat is set (all of
/// them, as 0, before the values are derived), then SUBCELL when the route
/// type has a subcell spacing.
std::string bloat_list(const tech::Technology& tech, const DerivedType& d, bool top) {
  const RouteType& own = *d.parts[0];
  std::string text;
  for (std::size_t i = 0; i < own.spacing.size(); ++i) {
    const int value = d.computed ? bloat(d, i, top) : 0;
    if (value >= 0) {
      text += long_name(tech, static_cast<tech::TileType>(i)) + "(" + std::to_string(value) + ") ";
    }
  }
  if (own.subcell_spacing >= 0) {
    text += "SUBCELL(" + std::to_string(d.computed ? bloat(d, kSubcellSlot, top) : 0) + ") ";
  }
  return text;
}

/// mzPrintRT. `next` is the next route type of the style's list.
std::string route_type_text(const tech::Technology& tech, const DerivedType& d, const RouteType* next) {
  const RouteType& route = *d.parts[0];
  std::string text = "\tROUTETYPE:\n";
  text += "\t\ttileType = " + long_name(tech, route.type) + "\n";
  text += std::string{"\t\tactive = "} + (route.active ? "TRUE" : "FALSE") + "\n";
  text += "\t\twidth = " + std::to_string(route.width) + "\n";
  text += "\t\tspacing = " + spacing_list(tech, route) + "\n";
  text += "\t\teffWidth = " + std::to_string(d.computed ? eff_width(d) : 0) + "\n";
  text += bloat_list(tech, d, false) + "\n";
  text += bloat_list(tech, d, true) + "\n";
  text += "\t\tnext = " + (next != nullptr ? long_name(tech, next->type) : std::string{"(nil)"}) + "\n";
  return text;
}

/// The route type after `ref` in the style's list, or nullptr.
const RouteType* next_type(const MazeStyle& style, RouteTypeRef ref) {
  for (std::size_t i = 0; i + 1 < style.types.size(); ++i) {
    if (style.types[i] == ref) {
      return &style.route_type(style.types[i + 1]);
    }
  }
  return nullptr;
}

std::string layer_text(const tech::Technology& tech, const MazeStyle& style, std::size_t n, bool computed) {
  const RouteLayer& layer = style.layers[n];
  std::string text = "ROUTE LAYER:\n";
  const DerivedType derived{{&layer.route, nullptr, nullptr}, computed};
  text += route_type_text(tech, derived, next_type(style, RouteTypeRef{RouteTypeRef::Kind::layer, n}));
  const tech::PlaneId plane = tech.home_plane(layer.route.type).value_or(0);
  text += "\tplaneNum = " + std::to_string(plane) + " (" + std::string{tech.plane_name(plane)} + ")\n";
  text += "\tcontactL = ";
  for (const RouteContact& c : style.contacts) {
    if (c.layer1 == n || c.layer2 == n) {
      const std::size_t other = c.layer1 == n ? c.layer2 : c.layer1;
      text += long_name(tech, c.route.type) + "(to " + long_name(tech, style.layers[other].route.type) + ") ";
    }
  }
  text += "\n\thCost = " + std::to_string(layer.h_cost) + "\n\tvCost = " + std::to_string(layer.v_cost) +
          "\n\tjogCost = " + std::to_string(layer.jog_cost) + "\n\thintCost = " + std::to_string(layer.hint_cost) +
          "\n";
  return text;
}

std::string contact_text(const tech::Technology& tech, const MazeStyle& style, std::size_t n, bool computed) {
  const RouteContact& c = style.contacts[n];
  std::string text = "ROUTE CONTACT:\n";
  const DerivedType derived{{&c.route, &style.layers[c.layer1].route, &style.layers[c.layer2].route}, computed};
  text += route_type_text(tech, derived, next_type(style, RouteTypeRef{RouteTypeRef::Kind::contact, n}));
  text += "\trLayer1 = " + long_name(tech, style.layers[c.layer1].route.type) + "\n";
  text += "\trLayer2 = " + long_name(tech, style.layers[c.layer2].route.type) + "\n";
  text += "\tcost = " + std::to_string(c.cost) + "\n";
  return text;
}

/// MZPrintRLs, TxMore(""), MZPrintRCs. With magic-compat ON the derived
/// values (effWidth, the bloats) are Magic's: zero until a route has
/// derived them for the irouter copy (MZInitRoute); OFF shows them always.
void print_parms(DiagRequest& q, const MazeStyle* style, bool computed) {
  const tech::Technology* tech = q.tech();
  const std::size_t layers = style != nullptr && tech != nullptr ? style->layers.size() : 0;
  const std::size_t contacts = style != nullptr && tech != nullptr ? style->contacts.size() : 0;
  for (std::size_t n = 0; n < layers; ++n) {
    q.out.print(layer_text(*tech, *style, n, computed));
    if (n + 1 < layers) {
      more(q);
    }
  }
  more(q);
  for (std::size_t n = 0; n < contacts; ++n) {
    q.out.print(contact_text(*tech, *style, n, computed));
    if (n + 1 < contacts) {
      more(q);
    }
  }
}

/// mzRouteLayers: the irouter copy after a route (MZInitRoute), else the
/// last style the technology defined.
const MazeStyle* maze_parms(const IrouteSession& session) {
  if (session.routed && session.irouter) {
    return &*session.irouter;
  }
  return session.styles.styles.empty() ? nullptr : &session.styles.styles.back();
}

void iroute_parms(DiagRequest& q) {
  print_parms(q, q.session.irouter ? &*q.session.irouter : nullptr, !q.magic_compat || q.session.routed);
}

void mzroute_parms(DiagRequest& q) {
  print_parms(q, maze_parms(q.session), !q.magic_compat || q.session.routed);
}

// --- help -------------------------------------------------------------------

void diag_help(DiagRequest& q, std::span<const DiagSubcommand> table, std::span<const std::string_view> names) {
  if (q.argc() == 2) {
    std::string text;
    for (const DiagSubcommand& s : table) {
      text += std::string{q.command} + " " + std::string{s.name} + " - " + std::string{s.comment} + "\n";
    }
    q.out.print(text + "\n" + std::string{q.command} + " help [subcmd] - Print usage info for subcommand.\n");
    return;
  }
  const int which = lookup(q.argv(2), names);
  if (which >= 0) {
    const DiagSubcommand& s = table[static_cast<std::size_t>(which)];
    q.out.print(std::string{q.command} + " " + std::string{s.name} + " - " + std::string{s.comment} + "\n");
    q.out.print("Usage:  " + std::string{q.command} + " " + std::string{s.usage} + "\n");
    return;
  }
  if (which == -1) {
    q.out.error(kDiagError, "Ambiguous " + std::string{q.command} + " subcommand: \"" + std::string{q.argv(2)} + "\"");
    return;
  }
  q.out.error(kDiagError, "Unrecognized iroute subcommand: \"" + std::string{q.argv(2)} + "\"");
  std::string valid = "Valid " + std::string{q.command} + " subcommands are:  ";
  for (const std::string_view name : names) {
    valid += " " + std::string{name};
  }
  q.out.error(kDiagError, std::move(valid));
}

// --- *mzroute dumpEstimates, dumpTags, numberLine, plane, version ------------

/// The box of a dump, or nullopt after "No Box.".
std::optional<db::Rect> dump_box(DiagRequest& q, std::string_view what) {
  if (q.argc() > 2) {
    q.out.print("Too many args on '*mzroute " + std::string{what} + "'\n");
    return std::nullopt;
  }
  if (!q.editor.box) {
    q.out.error(kDiagError, "No Box.");
    return std::nullopt;
  }
  return *q.editor.box;
}

std::string estimate_tile_text(std::size_t ordinal, const maze::EstimateTile& t) {
  std::array<char, 256> line{};
  (void)std::snprintf(line.data(), line.size(), "\ntile %zx\t\t  (x: %d to %d, y: %d to %d)\n", ordinal, t.rect.x0,
                      t.rect.x1, t.rect.y0, t.rect.y1);
  std::string text = line.data();
  text += "\thcost = " + std::to_string(t.h_cost) + ", vcost = " + std::to_string(t.v_cost) + " \n\tEstimates:\n";
  for (const maze::EstimateTerm& e : t.estimates) {
    (void)std::snprintf(line.data(), line.size(), "\t\t%" PRId64 " + ABS(x - %d)*%d + ABS(y - %d)*%d\n", e.cost0,
                        e.x0, e.h_cost, e.y0, e.v_cost);
    text += line.data();
  }
  return text;
}

void dump_estimates(DiagRequest& q) {
  const std::optional<db::Rect> box = dump_box(q, "dumpEstimates");
  if (!box) {
    return;
  }
  if (!q.session.estimates) {
    q.out.print("No estimate plane!\n(Must ``:*ir deb noclean true'' and do a route first.)\n");
    return;
  }
  std::size_t ordinal = 0;
  for (const maze::EstimateTile& t : *q.session.estimates) {
    ++ordinal;
    if (db::overlap(t.rect, *box)) {
      q.out.print(estimate_tile_text(ordinal, t));
    }
  }
}

void dump_tags(DiagRequest& q) {
  if (!dump_box(q, "dumpTags")) {
    return;
  }
  if (!q.session.routed) {
    q.out.print("Can not dump tags, until mzRouteUse is initialed.\n(Do an iroute first.)\n");
  }
}

/// mzNLInit, mzNLInsert, mzNLGetContainingInterval.
class NumberLine {
 public:
  NumberLine() : entries_{-static_cast<std::int64_t>(db::kInfinity), static_cast<std::int64_t>(db::kInfinity)} {}

  void insert(std::int64_t x) {
    const auto [low, high] = bounds(x);
    if (low != high) {
      entries_.insert(entries_.begin() + static_cast<std::ptrdiff_t>(high), x);
    }
  }
  [[nodiscard]] std::pair<std::int64_t, std::int64_t> containing(std::int64_t x) const {
    const std::size_t low = bounds(x).first;
    return {entries_[low], entries_[low + 1]};
  }

 private:
  [[nodiscard]] std::pair<std::size_t, std::size_t> bounds(std::int64_t x) const {
    std::size_t low = 0;
    std::size_t high = entries_.size() - 1;
    while (high - low > 1) {
      const std::size_t mid = low + (high - low) / 2;
      if (entries_[mid] <= x) {
        low = mid;
      }
      if (entries_[mid] >= x) {
        high = mid;
      }
    }
    return {low, high};
  }

  std::vector<std::int64_t> entries_;
};

void number_line(DiagRequest& q) {
  NumberLine line;
  for (const std::int64_t x : {10, 10, -10, 0, 20, -20, 0}) {
    q.out.print("Inserting " + std::to_string(x) + "\n");
    line.insert(x);
  }
  for (const std::int64_t x : {35, -35, 0, 5, 12, -12, 20}) {
    const auto [a, b] = line.containing(x);
    q.out.print("query = " + std::to_string(x) + ",  result = (" + std::to_string(a) + ", " + std::to_string(b) +
                ")\n");
  }
}

void plane_cmd(DiagRequest& q) {
  if (q.argc() != 3) {
    q.out.error(kDiagError, "Usage:  *mzroute plane route-layermakes corresponding blockage plane visible)");
    // Magic's second TxError ends "\n " (mzTestCmd.c): a partial line of one blank.
    diag::Diagnostic blank = diag::make(kDiagError, " ");
    blank.no_newline = true;
    q.out.emit(blank);
    return;
  }
  const tech::Technology* tech = q.tech();
  const std::string name{q.argv(2)};
  const tech::Lookup<tech::TileType> found =
      tech != nullptr ? tech->find_type(name) : tech::Lookup<tech::TileType>{};
  if (!found.ok()) {
    const bool ambiguous = found.error == tech::LookupError::ambiguous;
    q.out.print("`" + name + (ambiguous ? "' is ambiguous\n" : "' type not recognized\n"));
    return;
  }
  const MazeStyle* style = maze_parms(q.session);
  const bool route_type = style != nullptr && std::any_of(style->types.begin(), style->types.end(),
                                                          [&](RouteTypeRef ref) {
                                                            return style->route_type(ref).type == *found.id;
                                                          });
  if (!route_type) {
    q.out.print("`" + name + "' is not a routeType - so there is no associated blockage plane.\n");
  }
}

void version_cmd(DiagRequest& q) {
  q.out.print(q.argc() == 2 ? "\tMzrouter version 0.6\n" : "Too many args on 'mzroute version'\n");
}

constexpr std::array<DiagSubcommand, 3> kIrouteTests = {{
    {"debug", iroute_debug, "set or clear debug flags", "debug [flag] [value]"},
    {"help", nullptr, "summarize *iroute subcommands", "help [subcommand]"},
    {"parms", iroute_parms, "print internal data structures", "parms"},
}};
constexpr std::array<std::string_view, 3> kIrouteNames = {"debug", "help", "parms"};

constexpr std::array<DiagSubcommand, 8> kMazeTests = {{
    {"debug", mzroute_debug, "set or clear debug flags", "debug [flag] [value]"},
    {"dumpEstimates", dump_estimates, "print global estimate info for tiles under box", "dumpEstimates"},
    {"dumpTags", dump_tags, "print tag info on data tiles under box", "dumpTags"},
    {"help", nullptr, "summarize *mzroute subcommands", "help [subcommand]"},
    {"numberLine", number_line, "exercise numberline code", "numberLine"},
    {"parms", mzroute_parms, "print internal data structures", "parms"},
    {"plane", plane_cmd, "make internal tile plane visible", "plane [plane]"},
    {"version", version_cmd, "identify mzrouter version", "version"},
}};
constexpr std::array<std::string_view, 8> kMazeNames = {"debug",      "dumpEstimates", "dumpTags", "help",
                                                       "numberLine", "parms",         "plane",    "version"};

/// IRTest / MZTest.
void dispatch(DiagRequest& q, std::span<const DiagSubcommand> table, std::span<const std::string_view> names) {
  if (q.argc() == 1) {
    q.out.print("Must specify subcommand.  (type '" + std::string{q.command} + " help' for summary)\n");
    return;
  }
  const int which = lookup(q.argv(1), names);
  if (which == -1) {
    q.out.error(kDiagError, "Ambiguous subcommand: \"" + std::string{q.argv(1)} + "\"");
    return;
  }
  if (which < 0) {
    q.out.error(kDiagError, "Unrecognized subcommand: \"" + std::string{q.argv(1)} + "\"");
    std::string valid = "Valid subcommands:";
    for (const std::string_view name : names) {
      valid += " " + std::string{name};
    }
    q.out.error(kDiagError, std::move(valid));
    return;
  }
  const DiagSubcommand& s = table[static_cast<std::size_t>(which)];
  if (s.handler == nullptr) {
    diag_help(q, table, names);
  } else {
    s.handler(q);
  }
}

cmd::CommandResult run_diag(cmd::CommandContext& ctx, const cmd::Invocation& inv, std::string_view command,
                            std::span<const DiagSubcommand> table, std::span<const std::string_view> names) {
  diag::Outcome<editor::EditorState*> found = cmd::require_editor(ctx);
  if (!found.ok()) {
    return cmd::CommandResult::failure(found.error());
  }
  editor::EditorState& editor = *found.value();
  Console out(ctx.sink(), false, kDiagReport);
  DiagRequest q{editor, editor.iroute, out, inv, command, ctx.project().compat.magic_compat};
  dispatch(q, table, names);
  out.finish();
  return cmd::CommandResult::success();
}

}  // namespace

bool register_route_diag_commands(cmd::CommandRegistry& registry) {
  cmd::CommandSpec iroute{"*iroute", "*iroute [cmd [args]]",
                          "Debugging commands of the interactive router (capability router-maze-iroute).",
                          [](cmd::CommandContext& ctx, const cmd::Invocation& inv) {
                            return run_diag(ctx, inv, "*iroute", kIrouteTests, kIrouteNames);
                          }};
  cmd::CommandSpec mzroute{"*mzroute", "*mzroute [cmd [args]]",
                           "Debugging commands of the maze router (capability router-maze-iroute).",
                           [](cmd::CommandContext& ctx, const cmd::Invocation& inv) {
                             return run_diag(ctx, inv, "*mzroute", kMazeTests, kMazeNames);
                           }};
  bool ok = !registry.add(std::move(iroute)).has_value();
  ok = !registry.add(std::move(mzroute)).has_value() && ok;
  return ok;
}

}  // namespace hefesto::route
