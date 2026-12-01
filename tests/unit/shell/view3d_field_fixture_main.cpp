// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Test-only app for the window test "3D tab with the current density
// overlay" (openspec/changes/m10-3d-view task 15.4, SHELL): the product
// shell (hefesto::shell::run) with a fixture FieldSource bound through
// set_field_source_factory, so the capture needs no simulation run (M9's
// sim::OverlayFeed reads a finished run's vectors since M9 R5). Built only with HEFESTO_TEST_DESKTOP_WINDOW; the shipped `hefesto`
// app has no such hook (no environment variable, no hidden command).
//
// The fixture gives current density on the metal1 and metal2 wires the
// capture paints on view3d_tab.tech's cell (tests/unit/shell/CMakeLists.txt):
// one sample per segment, values in the product unit (mA/µm) and shown unrecomputed.

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/shell/shell.hpp"
#include "hefesto/shell/view3d_overlay.hpp"
#include "hefesto/view3d/overlay/field.hpp"

namespace {

namespace ov = hefesto::view3d::overlay;
using hefesto::db::Rect;

class FixtureCurrentDensity final : public ov::FieldSource {
 public:
  FixtureCurrentDensity(std::optional<hefesto::tech::TileType> m1, std::optional<hefesto::tech::TileType> m2)
      : m1_(m1), m2_(m2) {}

  [[nodiscard]] std::vector<ov::FieldQuantity> quantities() const override {
    return {ov::FieldQuantity::current_density};
  }

  [[nodiscard]] hefesto::diag::Outcome<ov::FieldSet> load(ov::FieldQuantity quantity) const override {
    ov::FieldSet set;
    set.quantity = quantity;
    set.run_id = "fixture-tran";
    // set.unit left empty: the legend shows the product unit, default_unit() (mA/µm).
    set.qualifier = "approximate";
    // metal1 (10, 10)-(110, 20): ten segments, the current rising to the right.
    for (int i = 0; i < 10; ++i) {
      set.samples.push_back({Rect{10 + 10 * i, 10, 20 + 10 * i, 20}, m1_, "m1.s" + std::to_string(i),
                             0.15 + 0.2 * static_cast<double>(i)});
    }
    // metal2 (90, -10)-(105, 50): six segments, the current falling upwards.
    for (int i = 0; i < 6; ++i) {
      set.samples.push_back({Rect{90, -10 + 10 * i, 105, 10 * i}, m2_, "m2.s" + std::to_string(i),
                             2.4 - 0.35 * static_cast<double>(i)});
    }
    return set;
  }

 private:
  std::optional<hefesto::tech::TileType> m1_;
  std::optional<hefesto::tech::TileType> m2_;
};

std::optional<hefesto::tech::TileType> type_named(const hefesto::shell::FieldSourceContext& context,
                                                  std::string_view name) {
  if (context.editor == nullptr || !context.editor->technology) return std::nullopt;
  return context.editor->technology->find_type(name).id;
}

}  // namespace

int main(int argc, char** argv) {
  hefesto::shell::set_field_source_factory(
      [](const hefesto::shell::FieldSourceContext& context) -> std::shared_ptr<const ov::FieldSource> {
        return std::make_shared<FixtureCurrentDensity>(type_named(context, "metal1"), type_named(context, "metal2"));
      });
  return hefesto::shell::run(argc, argv);
}
