// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The POSIX native-plugin loader of hefesto-cli and the desktop (capability
// plugin-security-and-platforms, Requirements "Native library dependency
// resolution", "Native plugin hardening on desktop"; Q-PLUGIN-10;
// openspec/changes/m13-plugins design D7, task 6.5).
//
// open() maps one library by absolute path with RTLD_NOW | RTLD_LOCAL. The
// core's plan (plugin::loader::plan_native_load) has already refused every
// dependency outside the plugin's bin/<platform>/ and the system allow
// list, and lists the plugin-local dependencies first, so each is mapped by
// absolute path before the library that needs it: LD_LIBRARY_PATH and
// DYLD_* never decide which file a plugin gets (and on macOS the hardened
// runtime ignores DYLD_* variables). Handles are never closed: a native
// library stays mapped until the process exits.
//
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <string>
#include <string_view>

#include "hefesto/plugin/loader/native_loader.hpp"

namespace hefesto::cli {

class PosixNativeLoader final : public plugin::NativeLoader {
 public:
  [[nodiscard]] hefesto::diag::Outcome<plugin::LibraryHandle> open(const platform::Path& absolute_path) override;
  [[nodiscard]] hefesto::diag::Outcome<void*> symbol(plugin::LibraryHandle handle, std::string_view name) override;
  [[nodiscard]] std::string platform() const override;
};

}  // namespace hefesto::cli
