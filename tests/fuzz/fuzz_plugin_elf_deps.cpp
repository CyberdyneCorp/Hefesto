// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the ELF dependency reader (capability
// plugin-security-and-platforms "Native library dependency resolution";
// m13-plugins design D14, task 6.9): any bytes are refused with a
// PLUGIN-LOAD-1xx code or give a list within the caps, under the default
// caps and under small ones. Seeds: ELF headers of the sample libraries and
// of runner system libraries.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>

#include "hefesto/plugin/loader/dependencies.hpp"

namespace hefesto::fuzz {

// Any result is a PLUGIN-LOAD-1xx refusal or a list within the caps.
inline void check_dependency_reader(std::span<const std::byte> bytes, const plugin::loader::DependencyLimits& limits) {
  const auto deps = plugin::loader::dependencies(bytes, limits);
  if (!deps.ok()) {
    if (!deps.error().code.starts_with("PLUGIN-LOAD-1")) {
      std::abort();
    }
    return;
  }
  if (deps.value().needed.size() > limits.max_dependencies || deps.value().run_paths.size() > limits.max_run_paths) {
    std::abort();
  }
}

}  // namespace hefesto::fuzz

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto bytes = std::as_bytes(std::span{data, size});
  hefesto::fuzz::check_dependency_reader(bytes, {});
  hefesto::fuzz::check_dependency_reader(bytes, {256, 4, 2});
  return 0;
}
