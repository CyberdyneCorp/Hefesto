// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// overlay::Store: the session's published plugin overlay datasets
// (capability plugin-api, Requirements "Overlays", "Plugins in headless
// runs"; design D18, D20). One per session, owned by the plugin runtime.
// Plugins publish from any thread (a worker computing a density map); the
// desktop overlay host reads datasets() to draw the 2D overlay layer and the
// 3D view's overlay source, and redraws when revision() moves. The store
// keeps immutable datasets (shared_ptr<const Dataset>), so a reader never
// sees a half-written one. Nothing in a dataset is written into a cell.
//
// Headless runs keep publishing and clearing (the datasets stay computable
// through commands); only drawing is inert, and that is the host's.
//
// Hooks for RUNTIME's overlay_publish / overlay_clear host functions
// (bridge::Services), any-thread:
//   publish_from_value(slot, value)  the plugin must declare `overlay`
//                                    (PLUGIN-REG-001, HF_E_UNDECLARED); at most
//                                    kMaxDatasetsPerPlugin ids (PLUGIN-REG-004,
//                                    HF_E_LIMIT); same id replaces
//   clear_from_value(slot, value)    a STRING id clears that dataset
//                                    (PLUGIN-OVL-003, HF_E_NOT_FOUND when not
//                                    published); a null value or NONE clears all
// The store is passed or bound to the slot with bind() (unbound: HF_E_STATE).
// Disabling a plugin calls remove_plugin(id).
//
// Owner: OVERLAY (openspec/changes/m13-plugins design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"
#include "hefesto/plugin/overlay/dataset.hpp"

namespace hefesto::plugin::abi {
struct PluginSlot;
}

namespace hefesto::plugin::overlay {

/// A dataset with the plugin that published it.
struct Published {
  std::string plugin;
  std::shared_ptr<const Dataset> dataset;
};

class Store {
 public:
  Store() = default;
  explicit Store(bool headless) : headless_{headless} {}

  [[nodiscard]] bool headless() const noexcept { return headless_; }

  /// Publishes (or replaces, same id) `dataset` for `plugin`; PLUGIN-REG-004
  /// for a new id past kMaxDatasetsPerPlugin.
  [[nodiscard]] hefesto::diag::Status publish(const std::string& plugin, Dataset dataset);
  /// Clears one dataset; PLUGIN-OVL-003 when `plugin` has none with `id`.
  [[nodiscard]] hefesto::diag::Status clear(std::string_view plugin, std::string_view id);
  /// Clears every dataset of `plugin` (clear-all, disable, unload).
  void remove_plugin(std::string_view plugin);

  [[nodiscard]] std::size_t count(std::string_view plugin) const;
  [[nodiscard]] std::shared_ptr<const Dataset> find(std::string_view plugin, std::string_view id) const;
  /// Every published dataset, sorted by (plugin, id).
  [[nodiscard]] std::vector<Published> datasets() const;
  [[nodiscard]] std::uint64_t revision() const;

 private:
  using Sets = std::map<std::string, std::shared_ptr<const Dataset>, std::less<>>;
  bool headless_ = false;
  mutable std::mutex mutex_;
  std::map<std::string, Sets, std::less<>> plugins_;
  std::uint64_t revision_ = 0;
};

/// Binds (nullptr: unbinds) the session's store to `slot`; not owned.
void bind(const abi::PluginSlot& slot, Store* store);
[[nodiscard]] Store* store_of(const abi::PluginSlot& slot);

[[nodiscard]] hf_status publish_from_value(Store& store, abi::PluginSlot& slot, const hf_value* value);
[[nodiscard]] hf_status publish_from_value(abi::PluginSlot& slot, const hf_value* value);
[[nodiscard]] hf_status clear_from_value(Store& store, abi::PluginSlot& slot, const hf_value* value);
[[nodiscard]] hf_status clear_from_value(abi::PluginSlot& slot, const hf_value* value);

}  // namespace hefesto::plugin::overlay
