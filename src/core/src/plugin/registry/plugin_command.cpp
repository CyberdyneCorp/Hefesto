// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plugin` command (plugin/registry/plugin_command.hpp).
// Owner: LOADER (m13-plugins design D3, D8).

#include "hefesto/plugin/registry/plugin_command.hpp"

#include <nlohmann/json.hpp>

#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/host_access.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/plugin/not_implemented.hpp"
#include "hefesto/plugin/registry/codes.hpp"

namespace hefesto::plugin {

namespace {

constexpr std::string_view kSynopsis = "plugin list [-json] | info <id> | enable <id> | disable <id> | verify <id|file>";

std::string_view kind_name(manifest::Kind kind) {
  return kind == manifest::Kind::native ? "native" : "script";
}

std::string join(const std::vector<std::string>& items) {
  std::string out;
  for (const auto& item : items) {
    out += (out.empty() ? "" : " ") + item;
  }
  return out;
}

hefesto::cmd::CommandResult usage() {
  return hefesto::cmd::CommandResult::failure(hefesto::diag::make(hefesto::diag::codes::kCmdUsage, "usage: " + std::string{kSynopsis}));
}

hefesto::cmd::CommandResult no_runtime() {
  return hefesto::cmd::CommandResult::failure(
      hefesto::diag::make(registry::codes::kLoadState, "plugin: this session has no plugin runtime"));
}

hefesto::cmd::CommandResult status_result(const hefesto::diag::Status& status) {
  return status ? hefesto::cmd::CommandResult::success() : hefesto::cmd::CommandResult::failure(status.error());
}

hefesto::cmd::CommandResult run_list(Runtime* runtime, const std::vector<std::string>& args) {
  const bool json = args.size() == 2 && args[1] == "-json";
  if (args.size() > 2 || (args.size() == 2 && !json)) {
    return usage();
  }
  const std::vector<PluginInfo> plugins = runtime != nullptr ? runtime->list() : std::vector<PluginInfo>{};
  return hefesto::cmd::CommandResult::success(json ? format_list_json(plugins) : format_list_text(plugins));
}

hefesto::cmd::CommandResult run_on_id(Runtime* runtime, const std::vector<std::string>& args) {
  if (args.size() != 2) {
    return usage();
  }
  const std::string& sub = args[0];
  if (sub == "verify") {
    return hefesto::cmd::CommandResult::failure(not_implemented("plugin verify"));
  }
  if (runtime == nullptr) {
    return no_runtime();
  }
  if (sub == "enable") {
    return status_result(runtime->enable(args[1]));
  }
  if (sub == "disable") {
    return status_result(runtime->disable(args[1]));
  }
  const auto info = runtime->info(args[1]);
  if (!info) {
    return hefesto::cmd::CommandResult::failure(
        hefesto::diag::make(registry::codes::kLoadUnknownPlugin, "no plugin " + args[1] + " is installed"));
  }
  return hefesto::cmd::CommandResult::success(format_info(*info));
}

hefesto::cmd::CommandResult plugin_handler(hefesto::cmd::CommandContext& ctx, const hefesto::cmd::Invocation& invocation) {
  if (auto refused = hefesto::cmd::refuse_host_access(invocation, "plugin", hefesto::cmd::HostAccess::trust)) {
    return *refused;
  }
  const auto& args = invocation.args;
  if (args.empty()) {
    return usage();
  }
  Runtime* runtime = runtime_for(ctx.registry());
  if (args[0] == "list") {
    return run_list(runtime, args);
  }
  if (args[0] == "info" || args[0] == "enable" || args[0] == "disable" || args[0] == "verify") {
    return run_on_id(runtime, args);
  }
  return usage();
}

}  // namespace

std::string format_list_text(const std::vector<PluginInfo>& plugins) {
  std::string out;
  for (const auto& p : plugins) {
    out += (out.empty() ? "" : "\n") + p.id + "\t" + p.version + "\t" + std::string{kind_name(p.kind)} + "\t" +
           std::string{state_name(p.state)} + "\t" + std::string{registry::trust_name(p.trust)};
  }
  return out;
}

std::string format_list_json(const std::vector<PluginInfo>& plugins) {
  nlohmann::ordered_json array = nlohmann::ordered_json::array();
  for (const auto& p : plugins) {
    array.push_back({{"id", p.id},
                     {"version", p.version},
                     {"kind", kind_name(p.kind)},
                     {"state", state_name(p.state)},
                     {"trust", registry::trust_name(p.trust)}});
  }
  return array.dump();
}

std::string format_info(const PluginInfo& p) {
  std::string out = "id " + p.id + "\nversion " + p.version + "\nname " + p.name + "\nprefix " + p.prefix +
                    "\nkind " + std::string{kind_name(p.kind)} + "\nstate " + std::string{state_name(p.state)} +
                    "\ntrust " + std::string{registry::trust_name(p.trust)} + "\nroot " +
                    std::string{registry::root_kind_name(p.root)} + "\npath " + p.dir.generic_string() +
                    "\npermissions " + join(p.permissions) + "\ngranted " + join(p.granted) + "\ndependencies " +
                    join(p.dependencies);
  for (const auto& d : p.diagnostics) {
    out += "\ndiagnostic " + d.code + " " + d.text;
  }
  return out;
}

bool register_plugin_command(hefesto::cmd::CommandRegistry& registry) {
  return !registry
              .add(hefesto::cmd::CommandSpec{"plugin", std::string{kSynopsis},
                                    "List, inspect, enable or disable installed plugins. Installing, removing and "
                                    "updating need consent: use `hefesto-cli plugin` or the desktop's Plugin Manager.",
                                    plugin_handler})
              .has_value();
}

}  // namespace hefesto::plugin
