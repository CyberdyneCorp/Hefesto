// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Creating objects: `place`, `label`, `wire` and the graphics options
// `line`, `box`, `arc`, `polygon` and `text` (capability schematic-editing
// "Document model", "Wires", "Placing instances", "Labels and ports",
// "Graphics and text"; schematic-command "Subcommand table"). New objects
// are appended to their list ("Created objects appended"). Coordinates are
// taken as given: the pointer snap of "Snap and grid" is applied by the
// front end before it issues the command, so a replayed log gives the same
// file.
//
// Owner: EDIT.

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/lib/reference.hpp"
#include "hefesto/schem/edit/wires.hpp"
#include "hefesto/schem/net/connectivity.hpp"
#include "hefesto/schem/sym/instance.hpp"
#include "internal.hpp"

namespace hefesto::schem::editimpl {

namespace {

using cmdimpl::FlagSpec;
using cmdimpl::ParsedArgs;

struct Orientation {
  int rotation = 0;
  int flip = 0;
};

// A rotation is 0..3 and a flip 0 or 1 ("Document model"), for instances,
// labels and texts alike.
std::optional<int> rotation_value(std::string_view text) {
  const auto r = int_value(text);
  if (!r || *r < 0 || *r > 3) return std::nullopt;
  return r;
}

std::optional<int> flip_value(std::string_view text) {
  const auto f = int_value(text);
  if (!f || (*f != 0 && *f != 1)) return std::nullopt;
  return f;
}

std::optional<Orientation> orientation(const ParsedArgs& parsed, std::size_t rot_flag, std::size_t flip_flag) {
  Orientation o;
  if (parsed.has(rot_flag)) {
    const auto r = rotation_value(*parsed.flags[rot_flag]);
    if (!r) return std::nullopt;
    o.rotation = *r;
  }
  if (parsed.has(flip_flag)) {
    const auto f = flip_value(*parsed.flags[flip_flag]);
    if (!f) return std::nullopt;
    o.flip = *f;
  }
  return o;
}

// The `-layer` value, else the session's current layer ("Graphics and
// text", `schematic layer`).
std::optional<int> layer(EditContext& ec, const ParsedArgs& parsed, std::size_t flag) {
  if (!parsed.has(flag)) return ec.session().edit.layer;
  const auto value = int_value(*parsed.flags[flag]);
  if (!value || *value < 0 || *value >= kLayerCount) return std::nullopt;
  return value;
}

std::string props_flag(const ParsedArgs& parsed, std::size_t flag) {
  return parsed.has(flag) ? *parsed.flags[flag] : std::string{};
}

platform::Path folder_of(const Document& doc) {
  return doc.path.empty() ? cmdimpl::absolute_path(".") : doc.path.parent_path();
}

// The reference written for a symbol chosen by `typed` ("Symbol
// references": the shortest form); as typed when no file was found.
std::string written_reference(EditContext& ec, const Symbol& symbol, const std::string& typed) {
  if (symbol.placeholder || symbol.file.empty()) return typed;
  return shortest_reference(symbol.file, folder_of(ec.doc()), ec.session().search_path);
}

struct NewInstance {
  std::string reference;
  Point origin;
  Orientation orientation;
  std::optional<std::string> props;  // nullopt: the symbol template
  std::optional<std::string> lab;
};

// Appends an instance with a unique name (InstanceNamer over the session's
// bus budget, Q-SCHEM-41) and returns its name.
std::string add_instance(EditContext& ec, const NewInstance& request) {
  Document& doc = ec.doc();
  const Symbol& symbol = ec.session().symbols.resolve(Reference{request.reference}, doc, ec.resolve_context());
  InstanceNamer names(doc, &ec.session().bus_budget);
  std::string props =
      request.props ? names.unique_properties(*request.props) : new_instance_properties(symbol, names);
  // The net name as typed: escaped so that it reads back unchanged (a `"`
  // or `\` was stored raw and changed or broke the property string).
  if (request.lab) props = set_token(props, "lab", cmdimpl::encoded_value(*request.lab));
  InstanceRecord record;
  record.symbol = written_reference(ec, symbol, request.reference);
  record.origin = request.origin;
  record.rotation = request.orientation.rotation;
  record.flip = request.orientation.flip;
  record.props = std::move(props);
  doc.instances.push_back(std::move(record));
  ec.changed();
  return get_token(doc.instances.back().props, "name").value_or(std::string{});
}

// After "Auto-trim": the first wire on the line of the placed wire `p1`-`p2`
// that holds `p1` (the placed wire, the run it joined, or its first piece).
std::size_t wire_holding(const Document& doc, Point p1, Point p2) {
  const auto on_line = [&](Point p) { return (p2.x - p1.x) * (p.y - p1.y) == (p2.y - p1.y) * (p.x - p1.x); };
  for (std::size_t i = 0; i < doc.wires.size(); ++i) {
    const WireRecord& w = doc.wires[i];
    if (touches(p1, w.p1, w.p2) && on_line(w.p1) && on_line(w.p2)) return i;
  }
  return doc.wires.size() - 1;
}

cmd::CommandResult index_result(std::size_t size) {
  return cmd::CommandResult::success(static_cast<std::int64_t>(size - 1));
}

cmd::CommandResult place_body(EditContext& ec, std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-rot", true}, FlagSpec{"-flip", true}, FlagSpec{"-props", true}};
  const auto parsed = cmdimpl::parse_args(args, kFlags, "place");
  if (!parsed) return fail(parsed.error());
  const auto& p = parsed.value();
  const auto xy = numbers(p.positional, 1, 2);
  const auto o = orientation(p, 0, 1);
  if (p.positional.size() != 3 || !xy || !o) return usage("place");
  NewInstance request{p.positional[0], {(*xy)[0], (*xy)[1]}, *o, std::nullopt, std::nullopt};
  if (p.has(2)) request.props = *p.flags[2];
  return cmd::CommandResult::success(add_instance(ec, request));
}

// `-kind` of `label`: the system-library symbol of each kind.
constexpr std::array<std::string_view, 5> kLabelKinds{"pin", "wire", "ipin", "opin", "iopin"};
constexpr std::array<std::string_view, 5> kLabelSymbols{"lab_pin.sym", "lab_wire.sym", "ipin.sym", "opin.sym",
                                                        "iopin.sym"};

cmd::CommandResult label_body(EditContext& ec, std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-kind", true}, FlagSpec{"-rot", true}, FlagSpec{"-flip", true}};
  const auto parsed = cmdimpl::parse_args(args, kFlags, "label");
  if (!parsed) return fail(parsed.error());
  const auto& p = parsed.value();
  const auto xy = numbers(p.positional, 0, 2);
  const auto o = orientation(p, 1, 2);
  if (p.positional.size() != 3 || !xy || !o) return usage("label");
  std::size_t kind = 0;
  if (p.has(0)) {
    const auto found = cmdimpl::match_keyword(*p.flags[0], kLabelKinds);
    if (!found) return fail(found.error());
    kind = found.value();
  }
  const NewInstance request{std::string{kLabelSymbols.at(kind)}, {(*xy)[0], (*xy)[1]}, *o, std::nullopt,
                            p.positional[2]};
  return cmd::CommandResult::success(add_instance(ec, request));
}

// "Attach labels to instance": the points of `doc` a pin can connect to
// besides wires, the pins of every instance.
std::vector<Point> all_pin_points(EditContext& ec) {
  std::vector<Point> points;
  for (const InstanceRecord& instance : ec.doc().instances) {
    const std::vector<Point> pins = pin_points(instance, ec.symbol(instance));
    points.insert(points.end(), pins.begin(), pins.end());
  }
  return points;
}

// A pin point is connected when a wire touches it or another pin is there
// (its own pin counts once).
bool connected_point(const Document& doc, Point p, const std::vector<Point>& pins) {
  for (const WireRecord& wire : doc.wires) {
    if (touches(p, wire.p1, wire.p2)) return true;
  }
  return std::count(pins.begin(), pins.end(), p) > 1;
}

// The orientation of a `lab_pin` (its text left of its pin) pointing away
// from `centre`: flipped on the right, turned up above and down below.
Orientation away_from(Point centre, Point pin) {
  const double dx = pin.x - centre.x;
  const double dy = pin.y - centre.y;
  if (std::fabs(dx) >= std::fabs(dy)) return {0, dx > 0 ? 1 : 0};
  return {dy < 0 ? 1 : 3, 0};
}

// `attach [-prefix <text>]`: one `lab_pin` per unconnected pin of each
// selected instance, named after the pin; returns the placed labels' names.
cmd::CommandResult attach_body(EditContext& ec, std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-prefix", true}};
  const auto parsed = cmdimpl::parse_args(args, kFlags, "attach");
  if (!parsed) return fail(parsed.error());
  if (!parsed.value().positional.empty()) return usage("attach");
  const std::string prefix = props_flag(parsed.value(), 0);
  const std::vector<Point> pins = all_pin_points(ec);
  std::vector<NewInstance> labels;
  for (const ObjectRef& ref : ec.selection()) {
    if (ref.kind != ObjectKind::instance || ref.index >= ec.doc().instances.size()) continue;
    const InstanceRecord& instance = ec.doc().instances[ref.index];
    const Symbol& symbol = ec.symbol(instance);
    const Rect box = bounds(ec.doc(), ref, &symbol);
    const Point centre{(box.min.x + box.max.x) / 2, (box.min.y + box.max.y) / 2};
    const std::vector<Point> points = pin_points(instance, symbol);
    for (std::size_t i = 0; i < points.size(); ++i) {
      if (connected_point(ec.doc(), points[i], pins)) continue;
      labels.push_back({"lab_pin.sym", points[i], away_from(centre, points[i]), std::nullopt,
                        prefix + symbol.pins[i].name});
    }
  }
  cmd::Value::List names;
  for (const NewInstance& label : labels) names.emplace_back(add_instance(ec, label));
  return cmd::CommandResult::success(cmd::Value{std::move(names)});
}

cmd::CommandResult wire_body(EditContext& ec, std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-props", true}};
  const auto parsed = cmdimpl::parse_args(args, kFlags, "wire");
  if (!parsed) return fail(parsed.error());
  const auto c = numbers(parsed.value().positional, 0, 4);
  if (parsed.value().positional.size() != 4 || !c) return usage("wire");
  const Point p1{(*c)[0], (*c)[1]};
  const Point p2{(*c)[2], (*c)[3]};
  ec.doc().wires.push_back({p1, p2, props_flag(parsed.value(), 0)});
  ec.changed();
  if (!ec.session().edit.auto_trim) return index_result(ec.doc().wires.size());
  trim_wires(ec.doc());
  ec.selection().clear();  // indices of wires changed
  return cmd::CommandResult::success(static_cast<std::int64_t>(wire_holding(ec.doc(), p1, p2)));
}

constexpr std::array kGraphicFlags{FlagSpec{"-layer", true}, FlagSpec{"-props", true}};

// `line` and `box`: two corners.
cmd::CommandResult segment_body(EditContext& ec, std::span<const std::string> args, ObjectKind kind) {
  const std::string_view option = kind == ObjectKind::line ? "line" : "box";
  const auto parsed = cmdimpl::parse_args(args, kGraphicFlags, option);
  if (!parsed) return fail(parsed.error());
  const auto c = numbers(parsed.value().positional, 0, 4);
  const auto l = layer(ec, parsed.value(), 0);
  if (parsed.value().positional.size() != 4 || !c || !l) return usage(option);
  std::vector<LineRecord>& list = kind == ObjectKind::line ? ec.doc().lines : ec.doc().boxes;
  list.push_back({*l, {(*c)[0], (*c)[1]}, {(*c)[2], (*c)[3]}, props_flag(parsed.value(), 1)});
  ec.changed();
  return index_result(list.size());
}

cmd::CommandResult arc_body(EditContext& ec, std::span<const std::string> args) {
  const auto parsed = cmdimpl::parse_args(args, kGraphicFlags, "arc");
  if (!parsed) return fail(parsed.error());
  const auto c = numbers(parsed.value().positional, 0, 5);
  const auto l = layer(ec, parsed.value(), 0);
  if (parsed.value().positional.size() != 5 || !c || !l) return usage("arc");
  ec.doc().arcs.push_back({*l, {(*c)[0], (*c)[1]}, (*c)[2], (*c)[3], (*c)[4], props_flag(parsed.value(), 1)});
  ec.changed();
  return index_result(ec.doc().arcs.size());
}

cmd::CommandResult polygon_body(EditContext& ec, std::span<const std::string> args) {
  const auto parsed = cmdimpl::parse_args(args, kGraphicFlags, "polygon");
  if (!parsed) return fail(parsed.error());
  const auto& positional = parsed.value().positional;
  const auto c = numbers(positional, 0, positional.size());
  const auto l = layer(ec, parsed.value(), 0);
  if (positional.size() < 4 || positional.size() % 2 != 0 || !c || !l) return usage("polygon");
  PolygonRecord polygon{*l, {}, props_flag(parsed.value(), 1)};
  for (std::size_t i = 0; i < c->size(); i += 2) polygon.points.push_back({(*c)[i], (*c)[i + 1]});
  ec.doc().polygons.push_back(std::move(polygon));
  ec.changed();
  return index_result(ec.doc().polygons.size());
}

cmd::CommandResult text_body(EditContext& ec, std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-props", true}};
  const auto parsed = cmdimpl::parse_args(args, kFlags, "text");
  if (!parsed) return fail(parsed.error());
  const auto& positional = parsed.value().positional;
  const auto xy = numbers(positional, 0, 2);
  const auto scale = numbers(positional, 4, 2);
  const auto rot = positional.size() == 7 ? rotation_value(positional[2]) : std::nullopt;
  const auto flip = positional.size() == 7 ? flip_value(positional[3]) : std::nullopt;
  if (positional.size() != 7 || !xy || !scale || !rot || !flip) return usage("text");
  TextRecord text{positional[6], {(*xy)[0], (*xy)[1]}, *rot, *flip, (*scale)[0], (*scale)[1],
                  props_flag(parsed.value(), 0)};
  ec.doc().texts.push_back(std::move(text));
  ec.changed();
  return index_result(ec.doc().texts.size());
}

}  // namespace

cmd::CommandResult op_place(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, place_body);
}

cmd::CommandResult op_label(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, label_body);
}

cmd::CommandResult op_attach(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, attach_body);
}

cmd::CommandResult op_wire(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, wire_body);
}

cmd::CommandResult op_line(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, [](EditContext& ec, auto args) { return segment_body(ec, args, ObjectKind::line); });
}

cmd::CommandResult op_box(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, [](EditContext& ec, auto args) { return segment_body(ec, args, ObjectKind::box); });
}

cmd::CommandResult op_arc(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, arc_body);
}

cmd::CommandResult op_polygon(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, polygon_body);
}

cmd::CommandResult op_text(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, text_body);
}

}  // namespace hefesto::schem::editimpl
