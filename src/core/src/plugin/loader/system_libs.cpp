// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The system-library allow lists of Q-PLUGIN-10 (plugin-security-and-
// platforms "Native library dependency resolution"), as data.
// Owner: LOADER (m13-plugins design D3, D7).

#include <algorithm>
#include <string_view>

#include "hefesto/plugin/loader/native_loader.hpp"

namespace hefesto::plugin {

namespace {

// glibc (libc, libm, libmvec, libpthread, libdl, librt, libutil, libresolv,
// the dynamic linkers), libstdc++ and libgcc_s sonames.
constexpr std::string_view kLinuxSonames[] = {
    "libc.so.6",        "libm.so.6",        "libmvec.so.1",       "libpthread.so.0",
    "libdl.so.2",       "librt.so.1",       "libutil.so.1",       "libresolv.so.2",
    "libstdc++.so.6",   "libgcc_s.so.1",    "ld-linux-x86-64.so.2", "ld-linux-aarch64.so.1",
};

constexpr std::string_view kMacPrefixes[] = {"/usr/lib/", "/System/Library/"};

bool clean_absolute(std::string_view path) {
  return path.find("/../") == std::string_view::npos && path.find("/./") == std::string_view::npos &&
         !path.ends_with("/..");
}

}  // namespace

std::string_view build_platform() noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
  return "macos-arm64";
#elif defined(__linux__) && defined(__x86_64__)
  return "linux-x86_64";
#elif defined(__linux__) && defined(__aarch64__)
  return "linux-aarch64";
#else
  return "";
#endif
}

namespace loader {

bool is_system_library(std::string_view dependency, std::string_view platform) {
  if (platform.starts_with("linux-")) {
    return std::find(std::begin(kLinuxSonames), std::end(kLinuxSonames), dependency) != std::end(kLinuxSonames);
  }
  if (platform.starts_with("macos-")) {
    return clean_absolute(dependency) && std::any_of(std::begin(kMacPrefixes), std::end(kMacPrefixes),
                                                     [dependency](std::string_view p) { return dependency.starts_with(p); });
  }
  return false;
}

}  // namespace loader

}  // namespace hefesto::plugin
