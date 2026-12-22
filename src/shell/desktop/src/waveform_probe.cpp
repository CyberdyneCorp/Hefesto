// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probing between the waveform viewer, the layout and the schematic
// (hefesto/shell/waveform_probe.hpp).
//
// Owner: SHELL (M9 R10, task 17.2).

#include "hefesto/shell/waveform_probe.hpp"

#include <utility>

#include "hefesto/lvs/cmd/probe.hpp"
#include "hefesto/schem/sim/crossprobe.hpp"
#include "hefesto/shell/lvs_probe.hpp"

namespace hefesto::shell {

TraceHighlight trace_layout_highlight(const sim::Job& job, std::string_view vector, const db::CellDef& root,
                                      const tech::Technology& tech, bool magic_compat) {
  const diag::Outcome<sim::NetHighlight> net = sim::trace_highlight(job, vector);
  if (!net.ok()) return TraceHighlight{{}, net.error().text, true};
  const sim::NetHighlight& h = net.value();
  if (h.cell != root.name()) {
    return TraceHighlight{{}, "Net " + h.layout_name + " of " + h.cell + " is not in the shown layout " + root.name(),
                          true};
  }
  std::vector<lvs::LayoutRef> places;
  places.reserve(h.points.size());
  for (const sim::LayoutPoint& p : h.points) places.push_back(lvs::LayoutRef{p.use_path, p.point, {}, {}});
  LvsProbeAreas found = lvs_probe_areas(root, tech, lvs::ObjectRef::Kind::net, places, magic_compat, h.cell);
  if (found.areas.empty()) return TraceHighlight{{}, "Net " + h.layout_name + ": no paint found", true};
  return TraceHighlight{std::move(found.areas), "Net " + h.layout_name + " (" + std::string{vector} + ")", false};
}

std::vector<std::string> trace_schematic_lines(const schem::Session& session, const schem::Document& document,
                                               std::string_view vector) {
  const schem::LevelNamesAt top_level = [&](const schem::HierPath& path) -> std::optional<schem::LevelNames> {
    if (!path.elements.empty()) return std::nullopt;
    return schem::level_names(session, document);
  };
  const std::optional<schem::VectorNet> net = schem::vector_net(vector, top_level);
  if (!net || !net->path.elements.empty()) return {};
  return {"schematic hilight clear", "schematic hilight net " + net->net};
}

std::string selected_paint_type(const db::CellDef& selection, db::Point point, const tech::Technology& tech) {
  for (std::size_t plane = tech::kFirstUserPlane; plane < selection.plane_count(); ++plane) {
    const tech::TileType type = selection.plane(static_cast<tech::PlaneId>(plane)).type_at(point);
    if (type != tech::kSpace) return std::string{tech.type_name(type)};
  }
  return {};
}

sim::ProbeTarget layout_probe_target(const db::CellDef& root, const db::Rect& box, std::string type,
                                     const sim::NodeNaming& naming) {
  sim::ProbeTarget target;
  target.kind = sim::ProbeTarget::Kind::layout_net;
  target.layout.root = &root;
  target.layout.point = sim::LayoutPoint{{}, db::Point{(box.x0 + box.x1) / 2, (box.y0 + box.y1) / 2}};
  target.layout.naming = naming;
  target.layout.type = std::move(type);
  return target;
}

}  // namespace hefesto::shell
