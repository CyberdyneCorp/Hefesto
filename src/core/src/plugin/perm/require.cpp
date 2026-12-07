// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: PERM (openspec/changes/m13-plugins design D13).

#include "hefesto/plugin/perm/require.hpp"

#include <string>

#include "hefesto/plugin/perm/codes.hpp"

namespace hefesto::plugin::perm {

hefesto::diag::Diagnostic permission_refused(const abi::PluginSlot& slot, std::string_view function,
                                             std::string_view permission) {
  return hefesto::diag::make(codes::kSecPermission, "plugin " + slot.id + ": " + std::string{function} +
                                                        " needs permission " + std::string{permission});
}

hefesto::diag::Status require(const abi::PluginSlot& slot, const Permission& permission, std::string_view function) {
  if (slot.granted.covers(permission)) {
    return hefesto::diag::Done{};
  }
  return permission_refused(slot, function, permission.text());
}

hefesto::diag::Status require(const abi::PluginSlot& slot, Kind kind, std::string_view function) {
  return require(slot, Permission{kind, {}, false}, function);
}

hf_status require_or_report(abi::PluginSlot& slot, const Permission& permission, std::string_view function) {
  auto status = require(slot, permission, function);
  if (status) {
    return HF_OK;
  }
  slot.emitter.emit_host(status.error());
  return HF_E_PERMISSION;
}

hf_status require_or_report(abi::PluginSlot& slot, Kind kind, std::string_view function) {
  return require_or_report(slot, Permission{kind, {}, false}, function);
}

}  // namespace hefesto::plugin::perm
