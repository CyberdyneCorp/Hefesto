// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// An in-process fake native plugin for the ABI-level tests of bridge, cmd,
// io and snapshot: a PluginSession plus an abi::PluginSlot (viafix,
// org.example.viafix 1.2.0) whose host table is the real one, with the
// session's bridge::Services bound and commands, importers and exporters
// declared. Plugins are hand-built hf_* structs with C callbacks; the
// registry and the loader are not involved (LOADER owns the lifecycle).
// Owner: CMD (openspec/changes/m13-plugins design D3).

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "abi/test_slot.hpp"
#include "bridge/plugin_session.hpp"
#include "hefesto/plugin/bridge/services.hpp"

namespace hefesto::plugin::test {

inline hf_str str(std::string_view text) noexcept {
  return hf_str{text.data(), text.size()};
}

class AbiSession {
 public:
  explicit AbiSession(bool magic_compat = true) : session(magic_compat), slot(magic_compat) {
    services.session = &session.session();
    services.commands = &session.commands();
    services.formats = &session.formats();
    bridge::bind(*slot, &services);
    for (const auto kind : {abi::ExtensionKind::command, abi::ExtensionKind::importer, abi::ExtensionKind::exporter}) {
      slot->declare(kind);
    }
    slot->granted = perm::PermissionSet::all_fixed();
  }
  ~AbiSession() { bridge::bind(*slot, nullptr); }
  AbiSession(const AbiSession&) = delete;
  AbiSession& operator=(const AbiSession&) = delete;

  [[nodiscard]] const hf_host_api& host() const { return slot.host(); }
  [[nodiscard]] hf_ctx ctx() { return slot.ctx(); }

  /// Runs `register_fn` as the plugin's init would.
  template <typename Fn>
  hf_status in_init(Fn&& register_fn) {
    slot->in_init = true;
    const hf_status status = register_fn();
    slot->in_init = false;
    return status;
  }

  PluginSession session;
  TestSlot slot;
  bridge::Services services;
};

/// An hf_arg_desc with struct_size set.
inline hf_arg_desc arg(std::string_view name, std::int32_t type, bool required = true) {
  hf_arg_desc a{};
  a.struct_size = sizeof(hf_arg_desc);
  a.type = type;
  a.name = str(name);
  a.required = required ? 1U : 0U;
  a.default_value.struct_size = sizeof(hf_value);
  return a;
}

/// An hf_command_desc with struct_size set.
inline hf_command_desc command(std::string_view name, hf_command_fn fn, void* user = nullptr,
                               const std::vector<hf_arg_desc>* args = nullptr, bool mutates = false) {
  hf_command_desc d{};
  d.struct_size = sizeof(hf_command_desc);
  d.flags = mutates ? HF_COMMAND_MUTATES : 0U;
  d.name = str(name);
  d.handler = fn;
  d.user = user;
  if (args != nullptr) {
    d.args = args->data();
    d.arg_count = static_cast<std::uint32_t>(args->size());
  }
  return d;
}

/// An hf_format_desc with struct_size set.
inline hf_format_desc format(std::string_view id, const std::vector<hf_str>& extensions) {
  hf_format_desc f{};
  f.struct_size = sizeof(hf_format_desc);
  f.data_kind = HF_DATA_LAYOUT;
  f.id = str(id);
  f.display_name = str("Rectangle CSV");
  f.extensions = extensions.data();
  f.extension_count = static_cast<std::uint32_t>(extensions.size());
  return f;
}

}  // namespace hefesto::plugin::test
