// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/bridge: the host functions this module implements, installed into
// each plugin's table by abi::install_all_host_functions
// (hefesto/plugin/abi/host_installers.hpp): register_command and
// run_command (design D9, D10; Q-PLUGIN-11, -12, -13, -16), the shared
// registration checks of bridge/registration.hpp, and (round 2) the panel and
// overlay functions, which call the PANEL and OVERLAY workstreams' hooks in
// Services (an empty hook answers CORE-NOTIMPL-014).
// Owner: CMD.

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/abi/struct_reader.hpp"
#include "hefesto/plugin/bridge/codes.hpp"
#include "hefesto/plugin/bridge/descriptor.hpp"
#include "hefesto/plugin/bridge/invoke.hpp"
#include "hefesto/plugin/bridge/registration.hpp"
#include "hefesto/plugin/bridge/result.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/bridge/values.hpp"
#include "hefesto/plugin/not_implemented.hpp"
#include "hefesto/plugin/perm/command_class.hpp"
#include "hefesto/plugin/perm/require.hpp"

namespace hefesto::plugin::bridge {

namespace abi_codes = hefesto::plugin::codes;

hf_status refuse(abi::PluginSlot& slot, hefesto::diag::Diagnostic failure) {
  const hf_status status = abi::status_of(failure);
  slot.emitter.emit_host(std::move(failure));
  return status;
}

hf_status begin_registration(abi::PluginSlot& slot, abi::ExtensionKind kind, std::uint32_t cap,
                             std::string_view function) {
  const std::string what = std::string{function} + ": ";
  if (!slot.in_init) {
    slot.emitter.emit_host(hefesto::diag::make(abi_codes::kRegOutsideInit, what + "registrations are accepted "
                                                                                  "only while init runs"));
    return HF_E_STATE;
  }
  if (!slot.declares(kind)) {
    slot.emitter.emit_host(hefesto::diag::make(abi_codes::kRegUndeclared,
                                               what + "the manifest does not declare the extension kind \"" +
                                                   std::string{abi::extension_kind_id(kind)} + "\""));
    return HF_E_UNDECLARED;
  }
  if (slot.registrations[kind] >= cap) {
    slot.emitter.emit_host(hefesto::diag::make(abi_codes::kRegLimit, what + "the plugin already registered " +
                                                                         std::to_string(cap) + " of this kind"));
    return HF_E_LIMIT;
  }
  return HF_OK;
}

namespace {

std::vector<hefesto::diag::Diagnostic> records_of(std::vector<plugin::diag::PluginDiagnostic> records) {
  std::vector<hefesto::diag::Diagnostic> out;
  out.reserve(records.size());
  for (auto& r : records) {
    out.push_back(plugin::diag::with_origin(std::move(r)));
  }
  return out;
}

/// Calls the plugin's C handler with the parsed arguments.
PluginInvoke native_invoke(abi::PluginSlot& slot, hf_command_fn fn, void* user, std::string full_name) {
  return [&slot, fn, user, full_name = std::move(full_name)](const ArgList& args,
                                                             hefesto::cmd::CommandContext&) -> PluginReply {
    PluginReply reply;
    if (!abi::may_call_host(slot.state)) {
      reply.status = HF_E_STATE;
      return reply;
    }
    const std::vector<hf_value> values = to_plugin_args(args);
    const hf_command_call call{sizeof(hf_command_call), static_cast<std::uint32_t>(values.size()), values.data(),
                               hf_str{full_name.data(), full_name.size()}};
    hf_value result = make_value(HF_VALUE_NONE);
    slot.emitter.begin_callback();
    reply.status = invoke(slot, fault::CallbackKind::command, [&] { return fn(slot.ctx(), user, &call, &result); });
    reply.diagnostics = records_of(slot.emitter.end_callback());
    reply.ok = reply.status == HF_OK;
    if (reply.ok) {
      reply.value = from_plugin_value(&result, full_name);
    }
    abi::release_plugin_buffer(slot, result.owner_token);
    return reply;
  };
}

hf_status register_command_impl(hf_ctx ctx, const hf_command_desc* raw) {
  abi::PluginSlot& slot = *abi::slot_of(ctx);
  Services* services = services_of(slot);
  if (services == nullptr || services->commands == nullptr || services->session == nullptr) {
    return HF_E_STATE;
  }
  if (const hf_status ok = begin_registration(slot, abi::ExtensionKind::command, kMaxCommandsPerPlugin,
                                              "register_command");
      ok != HF_OK) {
    return ok;
  }
  auto desc = read_command_desc(raw, slot.prefix);
  if (!desc.ok()) {
    return refuse(slot, desc.error());
  }
  const auto copy = abi::read_struct<hf_command_desc>(raw);  // fields past struct_size are null
  if (copy->handler == nullptr) {
    return refuse(slot, hefesto::diag::make(abi_codes::kRegMalformed, "register_command: the handler is null"));
  }
  std::string full_name = desc.value().full_name();
  PluginInvoke invoke = native_invoke(slot, copy->handler, copy->user, full_name);
  if (auto failed = register_plugin_command(*services->commands, *services->session, std::move(desc).value(),
                                            std::move(invoke))) {
    slot.emitter.emit_host(*failed);
    return HF_E_INVALID_ARG;
  }
  ++slot.registrations[abi::ExtensionKind::command];
  return HF_OK;
}

hf_status run_status(RunStatus status) noexcept {
  switch (status) {
    case RunStatus::ok:
      return HF_OK;
    case RunStatus::failed:
    case RunStatus::refused:
      return HF_E_INVALID_ARG;
    case RunStatus::not_found:
      return HF_E_NOT_FOUND;
    case RunStatus::wrong_thread:
      return HF_E_WRONG_THREAD;
    case RunStatus::recursion:
      return HF_E_RECURSION;
    case RunStatus::limit:
      return HF_E_LIMIT;
    case RunStatus::denied:
      return HF_E_PERMISSION;
    case RunStatus::no_session:
      return HF_E_STATE;
  }
  return HF_E_INTERNAL;
}

// The result text, owned by the slot until host->release(owner).
void hand_out_text(abi::PluginSlot& slot, std::string text, hf_str* result, hf_buffer* owner) {
  auto* held = new std::string(std::move(text));  // NOLINT(cppcoreguidelines-owning-memory): adopted below
  slot.allocations.adopt(held, [held] { delete held; });  // NOLINT(cppcoreguidelines-owning-memory)
  *result = hf_str{held->data(), held->size()};
  *owner = reinterpret_cast<hf_buffer>(held);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
}

hf_status run_command_impl(hf_ctx ctx, hf_str line, hf_str* result, hf_buffer* owner) {
  abi::PluginSlot& slot = *abi::slot_of(ctx);
  Services* services = services_of(slot);
  if (services == nullptr || services->session == nullptr) {
    return HF_E_STATE;
  }
  if (result != nullptr && owner == nullptr) {
    return HF_E_INVALID_ARG;
  }
  const auto text = abi::check_str(line, abi::kMaxStringArgument, "run_command line");
  if (!text.ok()) {
    if (!services->session->acts_for_command_thread()) {
      return HF_E_WRONG_THREAD;
    }
    // A bad command line is a bad argument (PLUGIN-CMD-002), not a
    // registration failure; the status (HF_E_LIMIT past 1 MiB) is kept.
    const hf_status status = abi::status_of(text.error());
    hefesto::diag::Diagnostic failure = text.error();
    failure.code = std::string{codes::kBadArgument};
    slot.emitter.emit_host(std::move(failure));
    return status;
  }
  RunOutcome outcome =
      run_command(*services->session, text.value(), class_check_for(slot, *services), slot.compat.magic_compat);
  if (outcome.status == RunStatus::wrong_thread) {
    return HF_E_WRONG_THREAD;  // no side effect from a foreign thread
  }
  if (outcome.status != RunStatus::ok && outcome.status != RunStatus::failed) {
    for (auto& d : outcome.result.diagnostics) {
      slot.emitter.emit_host(std::move(d));
    }
  }
  if (result != nullptr) {
    hand_out_text(slot, format_result(outcome.result.value), result, owner);
  }
  return run_status(outcome.status);
}

// ---- panels and overlays: the PANEL and OVERLAY hooks (round 2) ----------

// The checks of one hook-backed function, then the hook.
struct HookCall {
  const ValueHook Services::* hook;
  perm::Kind permission;
  std::string_view function;
};

hf_status call_hook(hf_ctx ctx, const hf_value* value, const HookCall& call) {
  abi::PluginSlot& slot = *abi::slot_of(ctx);
  Services* services = services_of(slot);
  if (services == nullptr) {
    return HF_E_STATE;
  }
  if (const hf_status allowed = perm::require_or_report(slot, call.permission, call.function); allowed != HF_OK) {
    return allowed;
  }
  const ValueHook& hook = services->*call.hook;
  if (!hook) {
    slot.emitter.emit_host(not_implemented("host function " + std::string{call.function}));
    return HF_E_UNSUPPORTED;
  }
  return hook(slot, value);
}

hf_status register_panel_impl(hf_ctx ctx, const hf_value* panel) {
  abi::PluginSlot& slot = *abi::slot_of(ctx);
  if (services_of(slot) == nullptr) {
    return HF_E_STATE;
  }
  if (const hf_status allowed = perm::require_or_report(slot, perm::Kind::ui_panel, "register_panel");
      allowed != HF_OK) {
    return allowed;
  }
  if (const hf_status ok = begin_registration(slot, abi::ExtensionKind::panel, kMaxPanelsPerPlugin, "register_panel");
      ok != HF_OK) {
    return ok;
  }
  const hf_status status = call_hook(ctx, panel, {&Services::register_panel, perm::Kind::ui_panel, "register_panel"});
  if (status == HF_OK) {
    ++slot.registrations[abi::ExtensionKind::panel];
  }
  return status;
}

hf_status panel_set_impl(hf_ctx ctx, const hf_value* update) {
  return call_hook(ctx, update, {&Services::panel_set, perm::Kind::ui_panel, "panel_set"});
}

hf_status overlay_publish_impl(hf_ctx ctx, const hf_value* dataset) {
  abi::PluginSlot& slot = *abi::slot_of(ctx);
  if (!slot.declares(abi::ExtensionKind::overlay)) {
    slot.emitter.emit_host(hefesto::diag::make(abi_codes::kRegUndeclared,
                                               "overlay_publish: the manifest does not declare the extension kind "
                                               "\"overlay\""));
    return HF_E_UNDECLARED;
  }
  return call_hook(ctx, dataset, {&Services::overlay_publish, perm::Kind::ui_overlay, "overlay_publish"});
}

hf_status overlay_clear_impl(hf_ctx ctx, const hf_value* which) {
  return call_hook(ctx, which, {&Services::overlay_clear, perm::Kind::ui_overlay, "overlay_clear"});
}

}  // namespace

ClassCheck class_check_for(abi::PluginSlot& slot, const Services& services) {
  if (services.class_check) {
    return services.class_check;
  }
  return [&slot, &services](const hefesto::cmd::Invocation& invocation) {
    ClassVerdict verdict;
    if (auto admitted = perm::admit(slot, invocation, services.project_root); !admitted.ok()) {
      verdict.refusal = admitted.error();
      return verdict;
    }
    verdict.read = perm::classify(invocation) == perm::CommandClass::read;
    return verdict;
  };
}

void install_host_functions(abi::HostFunctionTable& table) {
  table.set<HF_FN_REGISTER_COMMAND>(&register_command_impl);
  table.set<HF_FN_RUN_COMMAND>(&run_command_impl);
  table.set<HF_FN_REGISTER_PANEL>(&register_panel_impl);
  table.set<HF_FN_PANEL_SET>(&panel_set_impl);
  table.set<HF_FN_OVERLAY_PUBLISH>(&overlay_publish_impl);
  table.set<HF_FN_OVERLAY_CLEAR>(&overlay_clear_impl);
}

}  // namespace hefesto::plugin::bridge
