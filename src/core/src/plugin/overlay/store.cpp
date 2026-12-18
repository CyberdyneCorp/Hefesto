// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// overlay::Store (see hefesto/plugin/overlay/store.hpp).
// Owner: OVERLAY (openspec/changes/m13-plugins design D20).

#include "hefesto/plugin/overlay/store.hpp"

#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/overlay/codes.hpp"

namespace hefesto::plugin::overlay {

hefesto::diag::Status Store::publish(const std::string& plugin, Dataset dataset) {
  const std::scoped_lock lock{mutex_};
  Sets& sets = plugins_[plugin];
  if (!sets.contains(dataset.id) && sets.size() >= kMaxDatasetsPerPlugin) {
    return hefesto::diag::make(hefesto::plugin::codes::kRegLimit, "the plugin already published " +
                                                          std::to_string(kMaxDatasetsPerPlugin) + " datasets");
  }
  std::string id = dataset.id;
  sets[std::move(id)] = std::make_shared<const Dataset>(std::move(dataset));
  ++revision_;
  return hefesto::diag::Done{};
}

hefesto::diag::Status Store::clear(std::string_view plugin, std::string_view id) {
  const std::scoped_lock lock{mutex_};
  if (const auto p = plugins_.find(plugin); p != plugins_.end()) {
    if (const auto it = p->second.find(id); it != p->second.end()) {
      p->second.erase(it);
      ++revision_;
      return hefesto::diag::Done{};
    }
  }
  return hefesto::diag::make(codes::kUnknown, "plugin " + std::string{plugin} + " has published no dataset `" +
                                                  std::string{id} + "`");
}

void Store::remove_plugin(std::string_view plugin) {
  const std::scoped_lock lock{mutex_};
  if (const auto it = plugins_.find(plugin); it != plugins_.end()) {
    plugins_.erase(it);
    ++revision_;
  }
}

std::size_t Store::count(std::string_view plugin) const {
  const std::scoped_lock lock{mutex_};
  const auto it = plugins_.find(plugin);
  return it == plugins_.end() ? 0 : it->second.size();
}

std::shared_ptr<const Dataset> Store::find(std::string_view plugin, std::string_view id) const {
  const std::scoped_lock lock{mutex_};
  const auto p = plugins_.find(plugin);
  if (p == plugins_.end()) {
    return nullptr;
  }
  const auto it = p->second.find(id);
  return it == p->second.end() ? nullptr : it->second;
}

std::vector<Published> Store::datasets() const {
  const std::scoped_lock lock{mutex_};
  std::vector<Published> out;
  for (const auto& [plugin, sets] : plugins_) {
    for (const auto& [id, dataset] : sets) {
      out.push_back(Published{plugin, dataset});
    }
  }
  return out;
}

std::uint64_t Store::revision() const {
  const std::scoped_lock lock{mutex_};
  return revision_;
}

}  // namespace hefesto::plugin::overlay
