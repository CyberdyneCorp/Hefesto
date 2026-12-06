// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Services bound to plugin slots (see services.hpp).
// Owner: CMD (openspec/changes/m13-plugins design D3).

#include "hefesto/plugin/bridge/services.hpp"

#include <map>
#include <mutex>

namespace hefesto::plugin::bridge {

namespace {

std::mutex& bindings_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::map<const abi::PluginSlot*, Services*>& bindings() {
  static std::map<const abi::PluginSlot*, Services*> map;
  return map;
}

}  // namespace

void bind(const abi::PluginSlot& slot, Services* services) {
  const std::scoped_lock lock{bindings_mutex()};
  if (services == nullptr) {
    bindings().erase(&slot);
  } else {
    bindings()[&slot] = services;
  }
}

Services* services_of(const abi::PluginSlot& slot) {
  const std::scoped_lock lock{bindings_mutex()};
  const auto it = bindings().find(&slot);
  return it == bindings().end() ? nullptr : it->second;
}

}  // namespace hefesto::plugin::bridge
