// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// How a plugin's host function table is assembled
// (openspec/changes/m13-plugins design D3, D5). Each round-1 module has one
// install_host_functions in its own install.cpp, created as a no-op by
// SCAFFOLD; the owning workstream replaces only that file. abi::
// install_all_host_functions calls them in this order: abi, diag, manifest,
// registry, loader, perm, bridge, cmd, io, snapshot, then round 2's thread
// (a later one may override an earlier one's slot, which none does). Later
// rounds append their module here and in abi/host_installers.cpp; the
// panel and overlay functions are the bridge's, over hooks in
// bridge::Services.
//
// Owner: ABI (created by SCAFFOLD).

#pragma once

#include "hefesto/plugin/abi/host_table.hpp"
#include "hefesto/plugin/abi/negotiate.hpp"
#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/namespaces.hpp"

namespace hefesto::plugin::abi {
void install_host_functions(HostFunctionTable& table);
}  // namespace hefesto::plugin::abi
namespace hefesto::plugin::diag {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::diag
namespace hefesto::plugin::manifest {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::manifest
namespace hefesto::plugin::registry {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::registry
namespace hefesto::plugin::loader {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::loader
namespace hefesto::plugin::perm {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::perm
namespace hefesto::plugin::bridge {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::bridge
namespace hefesto::plugin::cmd {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::cmd
namespace hefesto::plugin::io {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::io
namespace hefesto::plugin::snapshot {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::snapshot
namespace hefesto::plugin::thread {
void install_host_functions(abi::HostFunctionTable& table);
}  // namespace hefesto::plugin::thread

namespace hefesto::plugin::abi {

/// Calls every module's install_host_functions on `table`, in the order of
/// the file comment.
void install_all_host_functions(HostFunctionTable& table);

/// Builds `slot`'s hf_host_api: the version fields from `host`, every
/// function pointer a trampoline, and slot.functions filled by
/// install_all_host_functions. Called once per plugin, before
/// hf_plugin_entry; the result is slot.host_api.
const hf_host_api& make_host_table(PluginSlot& slot, const HostVersion& host = HostVersion::current());

}  // namespace hefesto::plugin::abi
