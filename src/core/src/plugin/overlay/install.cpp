// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/overlay: the hooks RUNTIME's overlay_publish and overlay_clear host
// functions call (bridge::Services), any-thread, and the per-slot store
// binding (see hefesto/plugin/overlay/store.hpp). The host functions
// themselves belong to RUNTIME; this module installs none.
// Owner: OVERLAY (openspec/changes/m13-plugins design D20).

#include <map>
#include <mutex>
#include <string>
#include <utility>

#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/overlay/codes.hpp"
#include "hefesto/plugin/overlay/store.hpp"
#include "plugin/panel/value_reader.hpp"

namespace hefesto::plugin::overlay {

namespace {

constexpr detail::RefusalCodes kCodes{codes::kMalformed, codes::kLimit};

std::mutex& bindings_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::map<const abi::PluginSlot*, Store*>& bindings() {
  static std::map<const abi::PluginSlot*, Store*> map;
  return map;
}

hf_status status_for(std::string_view code) noexcept {
  if (code == codes::kLimit || code == hefesto::plugin::codes::kRegLimit) {
    return HF_E_LIMIT;
  }
  return code == codes::kUnknown ? HF_E_NOT_FOUND : HF_E_INVALID_ARG;
}

hf_status report(abi::PluginSlot& slot, std::string_view function, hefesto::diag::Diagnostic failure) {
  failure.text = std::string{function} + ": " + failure.text;
  const hf_status status = status_for(failure.code);
  slot.emitter.emit_host(std::move(failure));
  return status;
}

/// The dataset id a clear names; empty for clear-all (a null value or NONE).
std::string clear_target(const hf_value* raw) {
  if (raw == nullptr) {
    return {};
  }
  const hf_value value = detail::read_value(raw, "overlay_clear value");
  if (value.kind == HF_VALUE_NONE) {
    return {};
  }
  std::string id = detail::text_of(value, "overlay_clear value", kMaxText);
  if (id.empty()) {
    detail::refuse_malformed("overlay_clear value is an empty id");
  }
  return id;
}

}  // namespace

void bind(const abi::PluginSlot& slot, Store* store) {
  const std::scoped_lock lock{bindings_mutex()};
  if (store == nullptr) {
    bindings().erase(&slot);
  } else {
    bindings()[&slot] = store;
  }
}

Store* store_of(const abi::PluginSlot& slot) {
  const std::scoped_lock lock{bindings_mutex()};
  const auto it = bindings().find(&slot);
  return it == bindings().end() ? nullptr : it->second;
}

hf_status publish_from_value(Store& store, abi::PluginSlot& slot, const hf_value* value) {
  if (!slot.declares(abi::ExtensionKind::overlay)) {
    slot.emitter.emit_host(hefesto::diag::make(hefesto::plugin::codes::kRegUndeclared,
                                               "overlay_publish: the manifest does not declare the extension "
                                               "kind \"overlay\""));
    return HF_E_UNDECLARED;
  }
  auto dataset = read_dataset(value);
  if (!dataset.ok()) {
    return report(slot, "overlay_publish", dataset.error());
  }
  auto published = store.publish(slot.id, std::move(dataset).value());
  return published.ok() ? HF_OK : report(slot, "overlay_publish", published.error());
}

hf_status publish_from_value(abi::PluginSlot& slot, const hf_value* value) {
  Store* store = store_of(slot);
  return store == nullptr ? HF_E_STATE : publish_from_value(*store, slot, value);
}

hf_status clear_from_value(Store& store, abi::PluginSlot& slot, const hf_value* value) {
  auto target = detail::catch_refusal<std::string>(kCodes, [value] { return clear_target(value); });
  if (!target.ok()) {
    return report(slot, "overlay_clear", target.error());
  }
  if (target.value().empty()) {
    store.remove_plugin(slot.id);
    return HF_OK;
  }
  auto cleared = store.clear(slot.id, target.value());
  return cleared.ok() ? HF_OK : report(slot, "overlay_clear", cleared.error());
}

hf_status clear_from_value(abi::PluginSlot& slot, const hf_value* value) {
  Store* store = store_of(slot);
  return store == nullptr ? HF_E_STATE : clear_from_value(*store, slot, value);
}

}  // namespace hefesto::plugin::overlay
