// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for plugin overlay datasets (capability plugin-api,
// Requirements "Overlays", "Plugin input limits"; m13-plugins design D14,
// D20, task 15.1). The input is an hf_value tree written as text
// (tests/unit/plugin/panel/value_text.hpp), published through the
// overlay_publish hook into a store and then given to overlay_clear. A
// refusal must carry a PLUGIN-OVL code and its status; an accepted dataset
// must respect every cap and the layout rules of
// hefesto/plugin/overlay/dataset.hpp. Owner: OVERLAY.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "../unit/plugin/abi/test_slot.hpp"
#include "../unit/plugin/panel/value_text.hpp"
#include "fuzz_common.hpp"
#include "hefesto/plugin/overlay/store.hpp"

namespace {

namespace overlay = hefesto::plugin::overlay;

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

std::size_t geometry_points(const overlay::Item& item) {
  return item.geometry.empty() ? 1 : item.geometry.size();
}

void check_item(const overlay::Dataset& d, const overlay::Item& item) {
  const std::size_t steps = std::max<std::size_t>(1, d.times.size());
  require(d.kind == overlay::Kind::markers ? item.values.empty() : item.values.size() == steps);
  require(item.label.size() <= overlay::kMaxText);
  switch (d.kind) {
    case overlay::Kind::region_scalars:
      require(item.rect ? item.geometry.size() == 2 : item.geometry.size() >= 3);
      require(item.geometry.size() <= overlay::kMaxPolygonVertices);
      break;
    case overlay::Kind::markers:
      require(item.geometry.size() == (item.rect ? 2U : 1U));
      break;
    case overlay::Kind::edges:
      require(item.geometry.size() == 2 && !item.rect);
      break;
    case overlay::Kind::net_scalars:
      require(item.geometry.empty());
      break;
  }
  if (item.rect) {
    require(item.geometry[0].x <= item.geometry[1].x && item.geometry[0].y <= item.geometry[1].y);
  }
}

void check_dataset(const overlay::Dataset& d) {
  require(!d.id.empty() && d.id.size() <= overlay::kMaxText);
  require(std::isfinite(d.min) && std::isfinite(d.max) && d.min <= d.max);
  require(d.times.size() <= overlay::kMaxTimeSteps);
  require(std::is_sorted(d.times.begin(), d.times.end()));
  require(d.items.size() * std::max<std::size_t>(1, d.times.size()) <= overlay::kMaxSamples);
  require(d.kind == overlay::Kind::net_scalars || !d.cell.empty());
  std::size_t points = 0;
  for (const overlay::Item& item : d.items) {
    check_item(d, item);
    points += geometry_points(item);
  }
  require(points <= overlay::kMaxPoints);
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  using hefesto::plugin::test::ValueText;
  const auto value = ValueText::parse(hefesto::fuzz::as_text(data, size));
  if (!value) {
    return 0;
  }
  hefesto::plugin::test::TestSlot slot{false, "org.example.fuzz", "fuzz"};
  slot->declare(hefesto::plugin::abi::ExtensionKind::overlay);
  overlay::Store store;
  const hf_status status = overlay::publish_from_value(store, *slot, value->root());
  if (status != HF_OK) {
    require(status == HF_E_INVALID_ARG || status == HF_E_LIMIT);
    require(slot.seen->size() == 1);
    require(slot.seen->back().diagnostic.code == (status == HF_E_LIMIT ? "PLUGIN-OVL-002" : "PLUGIN-OVL-001"));
    require(store.count("org.example.fuzz") == 0);
  } else {
    const auto all = store.datasets();
    require(all.size() == 1);
    check_dataset(*all[0].dataset);
  }
  const hf_status cleared = overlay::clear_from_value(store, *slot, value->root());
  require(cleared == HF_OK || cleared == HF_E_INVALID_ARG || cleared == HF_E_LIMIT || cleared == HF_E_NOT_FOUND);
  return 0;
}
