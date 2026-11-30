// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the 3D overlay readers (M10 task 15.3;
// hefesto-3d-visualization "Parasitic and field overlays";
// hefesto-testing-strategy "Parser fuzzing"): the input is written as
// /w/top.res.ext and /w/top.ext in memory, read with
// view3d::overlay::read_resistance and read_capacitance (both magic-compat
// settings, selected by the first byte's bit 0), and turned into scenes
// against an editor with no technology (no geometry; the endpoint and
// value paths run). Round 8: the network's resist edges are also fed to a
// SimFieldSource as edge currents (density = the resistance, every third
// one without density, one unknown node) and drawn with field_scene.
//
// Resource caps (harness; standing rule of 2026-11-25): inputs above
// 64 KiB are ignored; the readers run with their E1/E2 defaults.
//
// Owner: OVERLAY (M10 round 7).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/cell/search_path.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/view3d/client/session.hpp"
#include "hefesto/view3d/overlay/capacitance.hpp"
#include "hefesto/view3d/overlay/resistance.hpp"
#include "hefesto/view3d/overlay/sim_field.hpp"

namespace {

namespace ov = hefesto::view3d::overlay;

constexpr std::size_t kMaxInput = std::size_t{64} << 10;

/// The network's edges as M9 edge currents.
std::vector<hefesto::sim::EdgeCurrent> edge_currents(const ov::ResistanceNetwork& net) {
  std::vector<hefesto::sim::EdgeCurrent> out;
  for (std::size_t i = 0; i < net.edges.size(); ++i) {
    hefesto::sim::EdgeCurrent e{"n", net.edges[i].a, net.edges[i].b, 1.0, net.edges[i].ohms, std::nullopt};
    if (i % 3 == 2) {
      e.linear_density.reset();
    }
    out.push_back(std::move(e));
  }
  out.push_back(hefesto::sim::EdgeCurrent{"n", "(none)", "(none)", 0.0, 1.0, std::nullopt});
  return out;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  if (size > kMaxInput) {
    return 0;
  }
  const hefesto::fuzz::Split in = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  const bool compat = (in.mode & 0x01U) == 0;
  hefesto::platform::MemoryFileSystem fs;
  (void)fs.write_atomic("/w/top.res.ext", std::string{in.rest});
  (void)fs.write_atomic("/w/top.ext", std::string{in.rest});
  hefesto::cell::SearchPaths paths{{"/w"}, {}, {}};
  hefesto::cell::PathVariables vars;
  hefesto::diag::CollectingSink sink;
  hefesto::cell::LookupContext ctx{fs, paths, vars, sink};
  const hefesto::editor::EditorState editor;
  hefesto::view3d::WindowState window;
  window.cell = "top";
  const hefesto::view3d::MeshModel mesh;

  ov::CapacitanceOptions cap_options;
  cap_options.magic_compat = compat;
  const auto caps = ov::read_capacitance(ctx, "top", cap_options);
  ov::ResistanceOptions res_options;
  res_options.magic_compat = compat;
  const auto net = ov::read_resistance(ctx, "top", res_options);
  if (net.ok()) {
    (void)ov::resistance_scene(mesh, editor, window, net.value(), caps.ok() ? &caps.value() : nullptr);
    const auto currents = edge_currents(net.value());
    ov::SimFieldOptions sim_options;
    sim_options.time = 1e-9;
    const ov::SimFieldSource source([&currents](double) { return currents; }, net.value(), nullptr, sim_options,
                                    caps.ok() ? &caps.value() : nullptr);
    const auto set = source.load(ov::FieldQuantity::current_density);
    if (set.ok()) {
      (void)ov::field_scene(mesh, editor, window, set.value());
    }
  }
  if (caps.ok()) {
    (void)ov::coupling_scene(mesh, editor, window, caps.value(), 0.0);
    (void)ov::capacitance_scene(mesh, editor, window, caps.value());
  }
  return 0;
}
