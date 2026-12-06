// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Native loading as a host service (capability plugin-security-and-
// platforms, Requirement "Native library dependency resolution"; Q-PLUGIN-10;
// openspec/changes/m13-plugins design D4, D7, task 6.5). The core never maps
// a library itself (no dlfcn.h in the core): hefesto-cli and the desktop
// implement NativeLoader in src/cli/plugin_loader_posix.cpp; the iPadOS host
// provides none.
//
// plan_native_load() is the core's half of the rule: it reads the plugin
// library's dependency list (loader::dependencies), accepts each dependency
// only when it is a file in the plugin's own bin/<platform>/ directory or on
// the system allow list (loader/system_libs.cpp), refuses run paths other
// than $ORIGIN (ELF) or @loader_path (Mach-O) and any @executable_path, and
// returns the absolute paths to map, plugin-local dependencies first in
// depth-first post-order and the plugin library last. Refusals are
// PLUGIN-LOAD-006 naming the dependency.
//
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/loader/dependencies.hpp"

namespace hefesto::plugin {

/// An opaque mapped library (the host's dlopen handle). Never closed: a
/// native library stays mapped until the process exits (plugin-api "Plugin
/// lifecycle").
struct LibraryHandle {
  std::uintptr_t value = 0;
  friend bool operator==(LibraryHandle, LibraryHandle) = default;
};

class NativeLoader {
 public:
  NativeLoader() = default;
  NativeLoader(const NativeLoader&) = delete;
  NativeLoader& operator=(const NativeLoader&) = delete;
  virtual ~NativeLoader() = default;

  /// Maps the library at an absolute path with immediate binding and local
  /// symbol scope; PLUGIN-LOAD-102 with the system's reason on failure.
  [[nodiscard]] virtual hefesto::diag::Outcome<LibraryHandle> open(const platform::Path& absolute_path) = 0;
  /// The address of an exported symbol; PLUGIN-LOAD-103 when absent.
  [[nodiscard]] virtual hefesto::diag::Outcome<void*> symbol(LibraryHandle handle, std::string_view name) = 0;
  /// The platform name of the manifests (`linux-x86_64`, `macos-arm64`, ...).
  [[nodiscard]] virtual std::string platform() const = 0;
};

/// The platform this core was compiled for, as manifests name it; empty on
/// a platform outside the matrix.
[[nodiscard]] std::string_view build_platform() noexcept;

namespace loader {

/// True when `dependency` is on the host's system-library allow list for
/// `platform` (Linux: glibc, libstdc++, libgcc_s and libm sonames; macOS:
/// paths under /usr/lib/ and /System/Library/).
[[nodiscard]] bool is_system_library(std::string_view dependency, std::string_view platform);

/// Most libraries one plugin may map (its own and its local dependencies).
inline constexpr std::size_t kMaxLocalLibraries = 256;

[[nodiscard]] hefesto::diag::Outcome<std::vector<platform::Path>> plan_native_load(platform::FileSystem& files,
                                                                          const platform::Path& library,
                                                                          std::string_view platform,
                                                                          const DependencyLimits& limits = {});

}  // namespace loader

}  // namespace hefesto::plugin
