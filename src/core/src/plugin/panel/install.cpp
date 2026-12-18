// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/panel: the hooks RUNTIME's register_panel and panel_set host
// functions call (bridge::Services), and the per-slot registry binding
// (see hefesto/plugin/panel/registry.hpp). The host functions themselves,
// their thread class and permission check belong to RUNTIME; this module
// installs none. Owner: PANEL (openspec/changes/m13-plugins design D20).

#include <array>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/bridge/registration.hpp"
#include "hefesto/plugin/panel/codes.hpp"
#include "hefesto/plugin/panel/registry.hpp"
#include "plugin/panel/value_reader.hpp"

namespace hefesto::plugin::panel {

namespace {

constexpr detail::RefusalCodes kCodes{codes::kMalformed, codes::kLimit};
constexpr std::array<std::string_view, 2> kSetKeys{"panel", "values"};

std::mutex& bindings_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::map<const abi::PluginSlot*, Registry*>& bindings() {
  static std::map<const abi::PluginSlot*, Registry*> map;
  return map;
}

hf_status status_for(std::string_view code) noexcept {
  if (code == codes::kLimit) {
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

struct SetValues {
  std::string panel;
  std::vector<std::pair<std::string, Scalar>> values;
};

/// The head of an update ("panel" or "set").
std::string head_of(const hf_value& value) {
  const detail::ListView items{value, "panel update", UINT64_MAX};
  if (items.size() == 0) {
    detail::refuse_malformed("panel update is an empty list");
  }
  return detail::text_of(items[0], "panel update head", abi::kMaxDescriptorString);
}

Scalar scalar_or_refuse(const hf_value& value) {
  auto scalar = read_scalar(&value, abi::kMaxStringArgument);
  if (!scalar.ok()) {
    throw detail::Refusal{scalar.error().code == codes::kLimit, scalar.error().text};
  }
  return std::move(scalar).value();
}

SetValues read_set(const hf_value& value) {
  const detail::PropertyList props{value, "panel update", kSetKeys};
  if (props.head() != "set") {
    detail::refuse_malformed("panel update head must be `panel` or `set`, not `" + props.head() + "`");
  }
  SetValues out;
  out.panel = detail::text_of(props.require("panel"), props.key_name("panel"), abi::kMaxDescriptorString);
  const detail::ListView pairs{props.require("values"), props.key_name("values"), kMaxVariables};
  for (std::uint64_t k = 0; k < pairs.size(); ++k) {
    const detail::ListView pair{pairs[k], "panel update value", 2};
    if (pair.size() != 2) {
      detail::refuse_malformed("panel update value must be [NAME VALUE]");
    }
    std::string name = detail::text_of(pair[0], "panel update variable", abi::kMaxDescriptorString);
    out.values.emplace_back(std::move(name), scalar_or_refuse(pair[1]));
  }
  return out;
}

}  // namespace

void bind(const abi::PluginSlot& slot, Registry* registry) {
  const std::scoped_lock lock{bindings_mutex()};
  if (registry == nullptr) {
    bindings().erase(&slot);
  } else {
    bindings()[&slot] = registry;
  }
}

Registry* registry_of(const abi::PluginSlot& slot) {
  const std::scoped_lock lock{bindings_mutex()};
  const auto it = bindings().find(&slot);
  return it == bindings().end() ? nullptr : it->second;
}

hf_status register_from_value(Registry& registry, abi::PluginSlot& slot, const hf_value* value) {
  if (const hf_status ok =
          bridge::begin_registration(slot, abi::ExtensionKind::panel, kMaxPanelsPerPlugin, "register_panel");
      ok != HF_OK) {
    return ok;
  }
  auto tree = read_tree(value);
  if (!tree.ok()) {
    return report(slot, "register_panel", tree.error());
  }
  if (auto added = registry.add(slot.id, std::move(tree).value()); !added.ok()) {
    return report(slot, "register_panel", added.error());
  }
  ++slot.registrations[abi::ExtensionKind::panel];
  return HF_OK;
}

hf_status register_from_value(abi::PluginSlot& slot, const hf_value* value) {
  Registry* registry = registry_of(slot);
  return registry == nullptr ? HF_E_STATE : register_from_value(*registry, slot, value);
}

hf_status set_from_value(Registry& registry, abi::PluginSlot& slot, const hf_value* value) {
  auto head = detail::catch_refusal<std::string>(kCodes, [value] { return head_of(detail::read_value(value, "panel update")); });
  if (!head.ok()) {
    return report(slot, "panel_set", head.error());
  }
  if (head.value() == "panel") {
    auto tree = read_tree(value);
    if (!tree.ok()) {
      return report(slot, "panel_set", tree.error());
    }
    auto replaced = registry.replace(slot.id, std::move(tree).value());
    return replaced.ok() ? HF_OK : report(slot, "panel_set", replaced.error());
  }
  auto update = detail::catch_refusal<SetValues>(kCodes, [value] { return read_set(detail::read_value(value, "panel update")); });
  if (!update.ok()) {
    return report(slot, "panel_set", update.error());
  }
  auto set = registry.set_values(slot.id, update.value().panel, update.value().values);
  return set.ok() ? HF_OK : report(slot, "panel_set", set.error());
}

hf_status set_from_value(abi::PluginSlot& slot, const hf_value* value) {
  Registry* registry = registry_of(slot);
  return registry == nullptr ? HF_E_STATE : set_from_value(*registry, slot, value);
}

}  // namespace hefesto::plugin::panel
