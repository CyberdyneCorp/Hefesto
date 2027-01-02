// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The reliability datasets as overlay data of the plugin host (capability
// reliability-visualization, "Overlay datasets": "offered to plugins as
// read-only overlay data"; plugin-api "Overlays"; openspec/changes/
// m10-reliability design D12). The host stores its own copy, so a reader
// cannot change the run.
//
// Owner: VIS.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin/overlay/dataset.hpp"
#include "hefesto/reliability/vis/vis.hpp"

namespace hefesto::plugin::overlay {
class Store;
}

namespace hefesto::reliability {

/// The publisher name of the datasets in the host's store.
inline constexpr std::string_view kOverlayPublisher = "hefesto.reliability";

/// What the plugin host offers for publishing overlays.
class OverlayHost {
 public:
  OverlayHost() = default;
  OverlayHost(const OverlayHost&) = delete;
  OverlayHost& operator=(const OverlayHost&) = delete;
  OverlayHost(OverlayHost&&) = delete;
  OverlayHost& operator=(OverlayHost&&) = delete;
  virtual ~OverlayHost() = default;
  /// Publishes or replaces (same id) a dataset.
  [[nodiscard]] virtual diag::Status publish(plugin::overlay::Dataset dataset) = 0;
  /// Withdraws every dataset published here.
  virtual void clear() = 0;
};

/// A host over the session's overlay store (not owned).
class StoreOverlayHost final : public OverlayHost {
 public:
  explicit StoreOverlayHost(plugin::overlay::Store& store) : store_(store) {}
  [[nodiscard]] diag::Status publish(plugin::overlay::Dataset dataset) override;
  void clear() override;

 private:
  plugin::overlay::Store& store_;
};

/// `dataset` as region scalars of `cell` in internal units: id and name the
/// dataset's name (`ir.drop`), the run id and qualifier in the name.
/// Regions without a value are left out.
[[nodiscard]] plugin::overlay::Dataset to_plugin_dataset(const VisDataset& dataset, const std::string& cell,
                                                         double um_per_unit);

/// Replaces the published datasets by those of `sets` that are available
/// and not empty. `host` nullptr (no plugin host): nothing happens.
[[nodiscard]] diag::Status publish_overlays(OverlayHost* host, const std::vector<VisDataset>& sets,
                                            const std::string& cell, double um_per_unit);

}  // namespace hefesto::reliability
