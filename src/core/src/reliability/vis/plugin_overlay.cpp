// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The datasets as plugin-host overlays (vis/plugin_overlay.hpp).
//
// Owner: VIS.

#include "hefesto/reliability/vis/plugin_overlay.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "hefesto/plugin/overlay/store.hpp"

namespace hefesto::reliability {

namespace {

/// The corners of one rectangle.
constexpr std::size_t kPointsPerRegion = 2;

std::int64_t to_unit(double um, double um_per_unit) {
  const double v = um_per_unit > 0.0 ? um / um_per_unit : um;
  return std::llround(std::clamp(v, -1e15, 1e15));
}

}  // namespace

diag::Status StoreOverlayHost::publish(plugin::overlay::Dataset dataset) {
  return store_.publish(std::string{kOverlayPublisher}, std::move(dataset));
}

void StoreOverlayHost::clear() {
  store_.remove_plugin(kOverlayPublisher);
}

plugin::overlay::Dataset to_plugin_dataset(const VisDataset& dataset, const std::string& cell, double um_per_unit) {
  plugin::overlay::Dataset out;
  out.id = std::string{view3d::overlay::quantity_name(dataset.quantity)};
  out.name = out.id + " (" + dataset.run_id + (dataset.qualifier.empty() ? "" : ", " + dataset.qualifier) + ")";
  out.unit = dataset.unit;
  out.kind = plugin::overlay::Kind::region_scalars;
  out.min = dataset.min;
  out.max = dataset.max;
  out.colour_map = "heat";
  out.cell = cell;
  for (const Region& r : dataset.regions) {
    if (!std::isfinite(r.value)) {
      continue;
    }
    if ((out.items.size() + 1) * kPointsPerRegion > plugin::overlay::kMaxPoints) {
      break;  // the host's cap ("Plugin input limits")
    }
    plugin::overlay::Item item;
    item.rect = true;
    item.geometry = {{to_unit(r.rect.x1, um_per_unit), to_unit(r.rect.y1, um_per_unit)},
                     {to_unit(r.rect.x2, um_per_unit), to_unit(r.rect.y2, um_per_unit)}};
    item.label = r.key;
    item.values = {r.value};
    out.items.push_back(std::move(item));
  }
  return out;
}

diag::Status publish_overlays(OverlayHost* host, const std::vector<VisDataset>& sets, const std::string& cell,
                              double um_per_unit) {
  if (host == nullptr) {
    return diag::Done{};
  }
  host->clear();
  for (const VisDataset& set : sets) {
    if (!set.unavailable.empty() || set.regions.empty()) {
      continue;
    }
    if (diag::Status st = host->publish(to_plugin_dataset(set, cell, um_per_unit)); !st.ok()) {
      return st;
    }
  }
  return diag::Done{};
}

}  // namespace hefesto::reliability
