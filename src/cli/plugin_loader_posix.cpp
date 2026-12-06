// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The POSIX native-plugin loader (plugin_loader_posix.hpp).
// Owner: LOADER (m13-plugins design D3, D7).

#include "plugin_loader_posix.hpp"

#include <dlfcn.h>

#include <mutex>
#include <string>

#include "hefesto/plugin/loader/codes.hpp"

namespace hefesto::cli {

namespace {

// dlerror() is per thread on both platforms, but its text is read right
// after the failing call under one lock so two loads never mix messages.
std::mutex& loader_mutex() {
  static std::mutex m;
  return m;
}

std::string last_error() {
  const char* text = dlerror();
  return text != nullptr ? std::string{text} : std::string{"unknown error"};
}

}  // namespace

hefesto::diag::Outcome<plugin::LibraryHandle> PosixNativeLoader::open(const platform::Path& absolute_path) {
  if (!absolute_path.is_absolute()) {
    return hefesto::diag::make(plugin::loader::codes::kLoadMapFailed,
                      "native plugin library path is not absolute: " + absolute_path.string());
  }
  const std::scoped_lock lock{loader_mutex()};
  void* handle = dlopen(absolute_path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (handle == nullptr) {
    return hefesto::diag::make(plugin::loader::codes::kLoadMapFailed,
                      "cannot map " + absolute_path.string() + ": " + last_error());
  }
  return plugin::LibraryHandle{reinterpret_cast<std::uintptr_t>(handle)};  // NOLINT(performance-no-int-to-ptr)
}

hefesto::diag::Outcome<void*> PosixNativeLoader::symbol(plugin::LibraryHandle handle, std::string_view name) {
  const std::scoped_lock lock{loader_mutex()};
  (void)dlerror();
  void* address = dlsym(reinterpret_cast<void*>(handle.value), std::string{name}.c_str());  // NOLINT
  if (address == nullptr) {
    return hefesto::diag::make(plugin::loader::codes::kLoadNoEntry,
                      "the library exports no " + std::string{name} + " (" + last_error() + ")");
  }
  return address;
}

std::string PosixNativeLoader::platform() const {
  return std::string{plugin::build_platform()};
}

}  // namespace hefesto::cli
