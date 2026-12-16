// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The host side of hf_host_api (openspec/changes/m13-plugins design D5).
//
// Every function pointer a plugin receives is a trampoline (abi/host_api.cpp)
// that finds the calling plugin through its hf_ctx, refuses a call from a
// plugin that is not loaded (HF_E_STATE), checks the function's permission
// (perm::require; PLUGIN-SEC-001), and then calls the implementation stored
// in the plugin's HostFunctionTable. The implementations are installed by
// each module's install_host_functions (abi/host_installers.hpp):
//
//   void install_host_functions(abi::HostFunctionTable& table) {
//     table.set<HF_FN_RUN_COMMAND>(&run_command_impl);
//   }
//
// An implementation has exactly the slot's C signature, is called only with
// a valid ctx, and must not throw (a throw becomes HF_E_INTERNAL). A slot no
// module set answers HF_E_UNSUPPORTED with CORE-NOTIMPL-014.
//
// Owner: ABI.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "hefesto/plugin.h"
#include "hefesto/plugin/perm/permission.hpp"

namespace hefesto::plugin::abi {

/// The host functions of API 1.0 (provisional; round 2 appended 22-30), in
/// HF_FN_* order: X(index, member).
#define HEFESTO_PLUGIN_HOST_FUNCTIONS(X)                    \
  X(HF_FN_RELEASE, release)                                 \
  X(HF_FN_EMIT_DIAGNOSTIC, emit_diagnostic)                 \
  X(HF_FN_HAS_FN, has_fn)                                   \
  X(HF_FN_HOST_VERSION, host_version)                       \
  X(HF_FN_REGISTER_COMMAND, register_command)               \
  X(HF_FN_REGISTER_IMPORTER, register_importer)             \
  X(HF_FN_REGISTER_EXPORTER, register_exporter)             \
  X(HF_FN_RUN_COMMAND, run_command)                         \
  X(HF_FN_SNAPSHOT_OPEN, snapshot_open)                     \
  X(HF_FN_SNAPSHOT_TECH, snapshot_tech)                     \
  X(HF_FN_SNAPSHOT_CELL_FIND, snapshot_cell_find)           \
  X(HF_FN_SNAPSHOT_CELL_INFO, snapshot_cell_info)           \
  X(HF_FN_SNAPSHOT_CHILDREN, snapshot_children)             \
  X(HF_FN_SNAPSHOT_PAINT_BEGIN, snapshot_paint_begin)       \
  X(HF_FN_PAINT_ITER_NEXT, paint_iter_next)                 \
  X(HF_FN_SNAPSHOT_LABELS, snapshot_labels)                 \
  X(HF_FN_SNAPSHOT_PROPERTIES, snapshot_properties)         \
  X(HF_FN_SNAPSHOT_SELECTION, snapshot_selection)           \
  X(HF_FN_ISTREAM_READ, istream_read)                       \
  X(HF_FN_ISTREAM_SEEK, istream_seek)                       \
  X(HF_FN_ISTREAM_SIZE, istream_size)                       \
  X(HF_FN_OSTREAM_WRITE, ostream_write)                     \
  X(HF_FN_POST_COMMAND, post_command)                       \
  X(HF_FN_SUBMIT_TASK, submit_task)                         \
  X(HF_FN_TASK_PROGRESS, task_progress)                     \
  X(HF_FN_TASK_CANCELLED, task_cancelled)                   \
  X(HF_FN_REGISTER_PANEL, register_panel)                   \
  X(HF_FN_PANEL_SET, panel_set)                             \
  X(HF_FN_OVERLAY_PUBLISH, overlay_publish)                 \
  X(HF_FN_OVERLAY_CLEAR, overlay_clear)                     \
  X(HF_FN_TEST_DEPRECATED, test_deprecated)

inline constexpr std::uint32_t kHostFunctionCount = HF_FN_COUNT_1_0;

// hf_host_api::test_deprecated is HF_DEPRECATED on purpose (PLUGIN-VER-03);
// the host's own uses of it (traits, table, trampoline) are not deprecated
// uses, so they are compiled between these two macros.
#if defined(__GNUC__) || defined(__clang__)
#define HEFESTO_PLUGIN_ALLOW_DEPRECATED_BEGIN \
  _Pragma("GCC diagnostic push") _Pragma("GCC diagnostic ignored \"-Wdeprecated-declarations\"")
#define HEFESTO_PLUGIN_ALLOW_DEPRECATED_END _Pragma("GCC diagnostic pop")
#else
#define HEFESTO_PLUGIN_ALLOW_DEPRECATED_BEGIN
#define HEFESTO_PLUGIN_ALLOW_DEPRECATED_END
#endif

/// Type, name and permission of host function `I`.
template <std::uint32_t I>
struct HostFn;

#define HEFESTO_PLUGIN_HOST_FN_TRAITS(index, member)                                     \
  template <>                                                                            \
  struct HostFn<index> {                                                                 \
    using type = decltype(hf_host_api::member);                                          \
    static constexpr std::string_view name = #member;                                    \
  };                                                                                     \
  static_assert(offsetof(hf_host_api, member) == offsetof(hf_host_api, release) +        \
                                                     (index) * sizeof(void (*)(void)),   \
                "HF_FN_" #member " does not match its position in hf_host_api");
HEFESTO_PLUGIN_ALLOW_DEPRECATED_BEGIN
HEFESTO_PLUGIN_HOST_FUNCTIONS(HEFESTO_PLUGIN_HOST_FN_TRAITS)
HEFESTO_PLUGIN_ALLOW_DEPRECATED_END
#undef HEFESTO_PLUGIN_HOST_FN_TRAITS

/// The function's name in hf_host_api ("run_command"); "" past the table.
[[nodiscard]] std::string_view host_function_name(std::uint32_t index) noexcept;

/// The permission the trampoline checks before calling function `index`,
/// nullopt when the function needs none of its own (run_command checks the
/// command's class instead, perm/command_class.hpp). The values follow the
/// comments of hefesto/plugin.h.
[[nodiscard]] std::optional<perm::Kind> host_function_permission(std::uint32_t index) noexcept;

/// The implementations of one plugin's host functions.
class HostFunctionTable {
 public:
  template <std::uint32_t I>
  void set(typename HostFn<I>::type fn) noexcept {
    static_assert(I < kHostFunctionCount);
    impl_[I] = reinterpret_cast<Erased>(fn);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  }

  /// The implementation of `I`, or nullptr when no module set it.
  template <std::uint32_t I>
  [[nodiscard]] typename HostFn<I>::type get() const noexcept {
    static_assert(I < kHostFunctionCount);
    return reinterpret_cast<typename HostFn<I>::type>(impl_[I]);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  }

  /// Whether a module set function `index` (has_fn answers this).
  [[nodiscard]] bool implemented(std::uint32_t index) const noexcept {
    return index < kHostFunctionCount && impl_[index] != nullptr;
  }

 private:
  using Erased = void (*)();
  std::array<Erased, kHostFunctionCount> impl_{};
};

}  // namespace hefesto::plugin::abi
