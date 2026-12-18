// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The trampolines behind every hf_host_api function pointer and the per-plugin
// table (openspec/changes/m13-plugins design D5; abi/host_table.hpp).
//
// Owner: ABI.

#include <algorithm>
#include <array>
#include <cstring>
#include <string>

#include "hefesto/diag/codes.hpp"
#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/not_implemented.hpp"
#include "hefesto/plugin/perm/require.hpp"

namespace hefesto::plugin::abi {

namespace {

constexpr auto kNames = [] {
  std::array<std::string_view, kHostFunctionCount> names{};
#define HEFESTO_PLUGIN_HOST_FN_NAME(index, member) names[index] = HostFn<index>::name;
  HEFESTO_PLUGIN_HOST_FUNCTIONS(HEFESTO_PLUGIN_HOST_FN_NAME)
#undef HEFESTO_PLUGIN_HOST_FN_NAME
  return names;
}();

/// The checks every call passes before its implementation: a plugin that is
/// not loaded gets HF_E_STATE, a missing permission HF_E_PERMISSION.
hf_status enter(PluginSlot& slot, std::uint32_t index) {
  if (!may_call_host(slot.state)) {
    return HF_E_STATE;
  }
  if (const auto permission = host_function_permission(index)) {
    return perm::require_or_report(slot, *permission, kNames[index]);
  }
  return HF_OK;
}

hf_status unsupported(PluginSlot& slot, std::uint32_t index) {
  slot.emitter.emit_host(not_implemented("host function " + std::string{kNames[index]}));
  return HF_E_UNSUPPORTED;
}

hf_status internal_error(PluginSlot& slot, std::uint32_t index) noexcept {
  try {
    slot.emitter.emit_host(hefesto::diag::make(hefesto::diag::codes::kCmdInternal,
                                               "host function " + std::string{kNames[index]} + " failed internally"));
  } catch (...) {  // NOLINT(bugprone-empty-catch): nothing may escape to the plugin
  }
  return HF_E_INTERNAL;
}

template <std::uint32_t I, class Fn>
struct Trampoline;

template <std::uint32_t I, class... A>
struct Trampoline<I, hf_status (*)(hf_ctx, A...)> {
  static hf_status call(hf_ctx ctx, A... args) noexcept {
    PluginSlot* slot = slot_of(ctx);
    if (slot == nullptr) {
      return HF_E_INVALID_ARG;
    }
    try {
      if (const hf_status entry = enter(*slot, I); entry != HF_OK) {
        return entry;
      }
      const auto impl = slot->functions.get<I>();
      return impl == nullptr ? unsupported(*slot, I) : impl(ctx, args...);
    } catch (...) {
      return internal_error(*slot, I);
    }
  }
};

void fill_version(hf_host_api& api, const HostVersion& host) {
  api.struct_size = sizeof(hf_host_api);
  api.version_major = host.major;
  api.version_minor = host.minor;
  const std::size_t count = std::min<std::size_t>(host.supported.size(), HF_HOST_MAX_MAJORS);
  api.supported_major_count = static_cast<std::uint32_t>(count);
  for (std::size_t i = 0; i < count; ++i) {
    api.supported_majors[i] = host.supported[i].first;
  }
  api.build_id = host.build_id;
}

}  // namespace

std::string_view host_function_name(std::uint32_t index) noexcept {
  return index < kHostFunctionCount ? kNames[index] : std::string_view{};
}

std::optional<perm::Kind> host_function_permission(std::uint32_t index) noexcept {
  switch (index) {
    case HF_FN_SNAPSHOT_OPEN:
    case HF_FN_SNAPSHOT_TECH:
    case HF_FN_SNAPSHOT_CELL_FIND:
    case HF_FN_SNAPSHOT_CELL_INFO:
    case HF_FN_SNAPSHOT_CHILDREN:
    case HF_FN_SNAPSHOT_PAINT_BEGIN:
    case HF_FN_PAINT_ITER_NEXT:
    case HF_FN_SNAPSHOT_LABELS:
    case HF_FN_SNAPSHOT_PROPERTIES:
    case HF_FN_SNAPSHOT_SELECTION:
      return perm::Kind::layout_read;
    default:
      return std::nullopt;
  }
}

const hf_host_api& make_host_table(PluginSlot& slot, const HostVersion& host) {
  slot.functions = HostFunctionTable{};
  install_all_host_functions(slot.functions);
  hf_host_api api{};
  fill_version(api, host);
#define HEFESTO_PLUGIN_HOST_FN_TRAMPOLINE(index, member) \
  api.member = &Trampoline<index, decltype(hf_host_api::member)>::call;
  HEFESTO_PLUGIN_ALLOW_DEPRECATED_BEGIN
  HEFESTO_PLUGIN_HOST_FUNCTIONS(HEFESTO_PLUGIN_HOST_FN_TRAMPOLINE)
  HEFESTO_PLUGIN_ALLOW_DEPRECATED_END
#undef HEFESTO_PLUGIN_HOST_FN_TRAMPOLINE
  // memcpy, not `=`: the implicit copy assignment names the deprecated
  // test_deprecated member, which clang reports at the struct.
  std::memcpy(&slot.host_api, &api, sizeof api);
  return slot.host_api;
}

}  // namespace hefesto::plugin::abi
