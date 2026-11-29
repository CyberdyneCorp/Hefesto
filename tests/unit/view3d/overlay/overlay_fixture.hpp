// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared helpers of the view3d/overlay tests: a command session (the
// extract tests' fixture) on the restest technology of golden case
// NL-RES-01 with its inverter-and-wire cell `wire` loaded, the window and
// mesh the overlay builders take, a lookup context over the session's
// files, and the captured Magic outputs of NL-RES-01 (wire.ext,
// wire.res.ext).
//
// Owner: OVERLAY (round 7).

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../../extract/command/run_fixture.hpp"
#include "hefesto/cell/search_path.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/view3d/client/scene.hpp"
#include "hefesto/view3d/client/session.hpp"
#include "hefesto/view3d/mesh/mesh_model.hpp"
#include "hefesto/view3d/overlay/scene.hpp"

namespace hefesto::view3d::overlay::test {

inline constexpr std::string_view kTags = "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]";

inline std::string nl_res01(const std::string& relative) {
  return extcmd_test::read_source("tests/golden/NETLIST/cases/NL-RES-01/" + relative);
}

inline std::string data_file(const std::string& name) {
  return extcmd_test::read_source("tests/data/view3d/overlay/" + name);
}

/// The restest technology with a metal1 sidewall coupling rule, so
/// extraction writes `cap` records between neighbouring wires.
inline std::string coupling_tech() {
  std::string tech = nl_res01("input/restest.tech");
  const std::string anchor = "    areacap metal1 100\n";
  const std::size_t at = tech.find(anchor);
  REQUIRE(at != std::string::npos);
  tech.insert(at + anchor.size(), "    sidewall metal1 space space metal1 40\n    sidehalo 4\n");
  return tech;
}

/// A session on restest (or `tech_text`), magic-compat as given.
struct OverlaySession {
  explicit OverlaySession(bool magic_compat, const std::string& tech_text = nl_res01("input/restest.tech"))
      : s(magic_compat, true, "/w", tech_text) {}

  extcmd_test::Session s;
  diag::CollectingSink sink;
  cell::LookupContext ctx{s.files(), s.editor.search_paths, s.editor.path_variables, sink};

  /// Loads NL-RES-01's `wire` cell.
  void load_wire() { s.load("wire", nl_res01("input/wire.mag")); }

  /// The window of `cell` (no cut box unless given).
  [[nodiscard]] static WindowState window(const std::string& cell, std::optional<db::Rect> cut = std::nullopt) {
    WindowState w;
    w.cell = cell;
    w.cut_box = cut;
    return w;
  }

  /// A mesh of the given scale (the builders read only units_per_root).
  [[nodiscard]] static MeshModel mesh(std::int32_t units_per_root = 1) {
    MeshModel m;
    m.units_per_root = units_per_root;
    return m;
  }

  [[nodiscard]] tech::TileType type(std::string_view name) const {
    const auto found = s.editor.technology->find_type(name);
    REQUIRE(found.ok());
    return *found.id;
  }

  [[nodiscard]] LayerStack stack(bool magic_compat) const { return layout_stack(s.editor, magic_compat); }
};

/// The indices of the prisms whose value index is `value`.
inline std::vector<std::size_t> prisms_of(const OverlayScene& scene, std::size_t value) {
  std::vector<std::size_t> out;
  for (std::size_t i = 0; i < scene.prism_values.size(); ++i) {
    if (scene.prism_values[i] == value) {
      out.push_back(i);
    }
  }
  return out;
}

/// The index in scene.dataset.values of `key`.
inline std::size_t value_of(const OverlayScene& scene, std::string_view key) {
  const auto& values = scene.dataset.values;
  const auto it = std::find_if(values.begin(), values.end(), [&](const Value& v) { return v.key == key; });
  REQUIRE(it != values.end());
  return static_cast<std::size_t>(it - values.begin());
}

}  // namespace hefesto::view3d::overlay::test
