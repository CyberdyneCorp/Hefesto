// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `nets` and `net <instance> <pin>` (capability schematic-command
// "Subcommand table": all net names, or the net on one pin, after
// connectivity). Both read the connectivity of the active document as net
// highlighting does (document_nets(), NETLIST's name_nets over one
// schematic); neither changes the document nor records an undo step.
//
// Net names are given as connectivity names them, an automatic name without
// its `#` (`net1`), a bus as written (`A[3:0]`): the form `xschem
// translate` gives `@@<pin>`. `nets` lists each name once, sorted.
//
// Owner: EDIT.

#include <set>
#include <string>

#include "internal.hpp"

namespace hefesto::schem::editimpl {

namespace {

std::string shown_net(const std::string& net) {
  return net.starts_with('#') ? net.substr(1) : net;
}

cmd::CommandResult nets_body(EditContext& ec, std::span<const std::string> args) {
  if (!args.empty()) return usage("nets");
  const DocumentNets d = document_nets(ec);
  std::set<std::string> names;
  for (const std::string& net : d.naming.wire_nets) {
    if (!net.empty()) names.insert(shown_net(net));
  }
  for (const auto& pins : d.naming.pin_nets) {
    for (const std::string& net : pins) {
      if (!net.empty()) names.insert(shown_net(net));
    }
  }
  cmd::Value::List list(names.begin(), names.end());
  return cmd::CommandResult::success(std::move(list));
}

cmd::CommandResult net_body(EditContext& ec, std::span<const std::string> args) {
  if (args.size() != 2) return usage("net");
  const auto index = cmdimpl::find_instance(ec.doc(), args[0]);
  if (!index) return fail(cmdimpl::kNoObject, "schematic: no instance \"" + args[0] + "\"");
  const DocumentNets d = document_nets(ec);
  const NetInstance& instance = d.nets.instances.at(*index);
  for (std::size_t p = 0; p < instance.pins.size(); ++p) {
    if (instance.pins[p].name != args[1]) continue;
    const auto& pins = d.naming.pin_nets.at(*index);
    return cmd::CommandResult::success(p < pins.size() ? shown_net(pins[p]) : std::string{});
  }
  return fail(cmdimpl::kNoObject, "schematic: no pin \"" + args[1] + "\" on instance \"" + args[0] + "\"");
}

}  // namespace

cmd::CommandResult op_nets(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_view(ctx, inv, nets_body);
}

cmd::CommandResult op_net(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_view(ctx, inv, net_body);
}

}  // namespace hefesto::schem::editimpl
