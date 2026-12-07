// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plugin` command (capability plugin-packaging-and-distribution,
// Requirement "Plugin command"; Q-PLUGIN-22; openspec/changes/m13-plugins
// design D8, task 6.7):
//   plugin list [-json]    one line per installed version: id, version,
//                          kind, state, trust (tab-separated), or JSON
//   plugin info <id>       the active (else newest) version's details
//   plugin enable <id>     enables now and records the decision
//   plugin disable <id>    disables now and records the decision
//   plugin verify <id|file>  CORE-NOTIMPL until the PACKAGE workstream (R3)
// Installing, removing and updating are not subcommands: they need consent
// (the hefesto-cli argv mode and the desktop, later rounds). The command is
// refused, as a sandbox error naming the script line, when run by a plugin
// or from a sandboxed PDK or project script (any origin that may not reach
// the host, hefesto::cmd::may_reach_host); typed lines, `-c` lines and the GUI may
// use it.
//
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <string>
#include <vector>

#include "hefesto/plugin/registry/runtime.hpp"

namespace hefesto::cmd {
class CommandRegistry;
}

namespace hefesto::plugin {

[[nodiscard]] bool register_plugin_command(hefesto::cmd::CommandRegistry& registry);

/// `plugin list` as text: `<id>\t<version>\t<kind>\t<state>\t<trust>` lines.
[[nodiscard]] std::string format_list_text(const std::vector<PluginInfo>& plugins);
/// `plugin list -json`: an array of {id, version, kind, state, trust}.
[[nodiscard]] std::string format_list_json(const std::vector<PluginInfo>& plugins);
/// `plugin info`: one `<key> <value>` line per field.
[[nodiscard]] std::string format_info(const PluginInfo& info);

}  // namespace hefesto::plugin
