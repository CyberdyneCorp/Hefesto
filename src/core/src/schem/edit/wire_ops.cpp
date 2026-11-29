// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `snap`, `layer`, `cut`, `break` and `trim` (schematic-command "Subcommand
// table"; capability schematic-editing "Snap and grid", "Graphics and
// text", "Wires"). `snap`, `layer` without selected graphics to move and
// `trim auto` are session state, no undo step; the wire operations are one
// undo step each.
//
// Owner: EDIT.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "hefesto/schem/edit/palette.hpp"
#include "hefesto/schem/edit/wires.hpp"
#include "internal.hpp"

namespace hefesto::schem::editimpl {

namespace {

using cmdimpl::FlagSpec;

cmd::CommandResult snap_text(const SnapSettings& settings) {
  return cmd::CommandResult::success(coordinate_text(settings.snap));
}

// `snap [<value>|half|double]`.
cmd::CommandResult snap_body(EditContext& ec, std::span<const std::string> args) {
  SnapSettings& settings = ec.session().edit.snap;
  if (args.size() > 1) return usage("snap");
  if (args.empty()) return snap_text(settings);
  if (args[0] == "half") {
    halve_snap(settings);
  } else if (args[0] == "double") {
    double_snap(settings);
  } else {
    const auto value = number(args[0]);
    if (!value || !set_snap(settings, *value)) return usage("snap");
  }
  return snap_text(settings);
}

// The layer field of a line, box, arc or polygon; nullptr for other kinds.
int* layer_of(Document& doc, ObjectRef ref) {
  switch (ref.kind) {
    case ObjectKind::line:
      return ref.index < doc.lines.size() ? &doc.lines[ref.index].layer : nullptr;
    case ObjectKind::box:
      return ref.index < doc.boxes.size() ? &doc.boxes[ref.index].layer : nullptr;
    case ObjectKind::arc:
      return ref.index < doc.arcs.size() ? &doc.arcs[ref.index].layer : nullptr;
    case ObjectKind::polygon:
      return ref.index < doc.polygons.size() ? &doc.polygons[ref.index].layer : nullptr;
    default:
      return nullptr;
  }
}

// The selected lines, boxes, arcs and polygons moved to `layer`.
void move_to_layer(EditContext& ec, int layer) {
  for (const ObjectRef& ref : ec.selection()) {
    int* target = layer_of(ec.doc(), ref);
    if (target != nullptr && *target != layer) {
      *target = layer;
      ec.changed();
    }
  }
}

// `layer [<n>]`: the current layer of new graphics; setting it also moves
// the selected graphics to it.
cmd::CommandResult layer_body(EditContext& ec, std::span<const std::string> args) {
  if (args.size() > 1) return usage("layer");
  if (!args.empty()) {
    const auto value = int_value(args[0]);
    if (!value || *value < 0 || *value >= kLayerCount) return usage("layer");
    ec.session().edit.layer = *value;
    move_to_layer(ec, *value);
  }
  return cmd::CommandResult::success(static_cast<std::int64_t>(ec.session().edit.layer));
}

// `cut <x> <y> [-nosnap]`: the first wire with (x, y) in its interior is
// split there.
cmd::CommandResult cut_body(EditContext& ec, std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-nosnap", false}};
  const auto parsed = cmdimpl::parse_args(args, kFlags, "cut");
  if (!parsed) return fail(parsed.error());
  const auto xy = numbers(parsed.value().positional, 0, 2);
  if (parsed.value().positional.size() != 2 || !xy) return usage("cut");
  Point p{(*xy)[0], (*xy)[1]};
  if (!parsed.value().has(0)) p = snap_point(p, ec.session().edit.snap.snap);
  for (std::size_t i = 0; i < ec.doc().wires.size(); ++i) {
    if (const auto added = cut_wire(ec.doc(), i, p)) {
      ec.changed();
      return cmd::CommandResult::success(
          cmd::Value::List{static_cast<std::int64_t>(i), static_cast<std::int64_t>(*added)});
    }
  }
  return fail(kNoWire, "schematic: no wire at " + parsed.value().positional[0] + " " + parsed.value().positional[1]);
}

// `break`: the selected wires split at the wire endpoints and instance pins
// touching their interior; the pieces are selected.
cmd::CommandResult break_body(EditContext& ec, std::span<const std::string> args) {
  if (!args.empty()) return usage("break");
  std::vector<std::size_t> wires;
  for (const ObjectRef& ref : ec.selection()) {
    if (ref.kind == ObjectKind::wire) wires.push_back(ref.index);
  }
  std::vector<Point> pins;
  for (const InstanceRecord& instance : ec.doc().instances) {
    const std::vector<Point> points = pin_points(instance, ec.symbol(instance));
    pins.insert(pins.end(), points.begin(), points.end());
  }
  const std::size_t before = ec.doc().wires.size();
  for (const std::size_t piece : break_wires(ec.doc(), wires, pins)) {
    ec.selection().insert({ObjectKind::wire, piece});
  }
  if (ec.doc().wires.size() != before) ec.changed();
  return cmd::CommandResult::success(selected_objects(ec));
}

// `trim auto [on|off]`: the "Auto-trim" setting (session state, default
// off; no undo step); returns 1 when on, 0 when off.
cmd::CommandResult trim_auto_body(EditContext& ec, std::span<const std::string> args) {
  bool& setting = ec.session().edit.auto_trim;
  if (args.empty() || args[0] != "auto" || args.size() > 2) return usage("trim");
  if (args.size() == 2) {
    if (args[1] != "on" && args[1] != "off") return usage("trim");
    setting = args[1] == "on";
  }
  return cmd::CommandResult::success(static_cast<std::int64_t>(setting ? 1 : 0));
}

// True when the selection holds a line, box, arc or polygon (which `layer
// <n>` moves: an edit; otherwise only the session's layer is set).
bool selects_graphics(EditContext& ec) {
  for (const ObjectRef& ref : ec.selection()) {
    if (layer_of(ec.doc(), ref) != nullptr) return true;
  }
  return false;
}

// `trim`: "Auto-trim" over the whole document; returns the number of wires.
cmd::CommandResult trim_body(EditContext& ec, std::span<const std::string> args) {
  if (!args.empty()) return usage("trim");
  const std::vector<WireRecord> before = ec.doc().wires;
  trim_wires(ec.doc());
  if (ec.doc().wires != before) {
    ec.selection().clear();  // indices of wires changed
    ec.changed();
  }
  return cmd::CommandResult::success(static_cast<std::int64_t>(ec.doc().wires.size()));
}

}  // namespace

cmd::CommandResult op_snap(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_view(ctx, inv, snap_body);
}

// `layer <n>` is an edit only when it moves selected graphics; setting the
// session's layer alone works on a read-only document too.
cmd::CommandResult op_layer(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  bool graphics = false;
  if (inv.args.size() > 1) {
    (void)run_view(ctx, inv, [&graphics](EditContext& ec, std::span<const std::string>) {
      graphics = selects_graphics(ec);
      return cmd::CommandResult::success();
    });
  }
  return graphics ? run_edit(ctx, inv, layer_body) : run_view(ctx, inv, layer_body);
}

cmd::CommandResult op_cut(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, cut_body);
}

cmd::CommandResult op_break(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, break_body);
}

cmd::CommandResult op_trim(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  if (inv.args.size() > 1) return run_view(ctx, inv, trim_auto_body);
  return run_edit(ctx, inv, trim_body);
}

}  // namespace hefesto::schem::editimpl
