// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the Mach-O dependency reader, thin and universal
// (capability plugin-security-and-platforms "Native library dependency
// resolution"; m13-plugins design D14, task 6.9): the first input byte
// picks a wrapping (as given, or as the arm64 slice of a universal file), so
// both readers' paths are reached from the same seeds; any result is a
// PLUGIN-LOAD-1xx refusal or a list within the caps.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/plugin/loader/dependencies.hpp"

namespace {

// `slice` as the only (arm64) architecture of a universal file.
std::string universal(std::string_view slice) {
  std::string out(64, '\0');
  const unsigned char head[] = {0xCA, 0xFE, 0xBA, 0xBE, 0, 0, 0, 1, 0x01, 0, 0, 0x0C, 0, 0, 0, 0, 0, 0, 0, 64};
  out.replace(0, sizeof head, reinterpret_cast<const char*>(head), sizeof head);  // NOLINT
  return out + std::string{slice};
}

}  // namespace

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
  const auto [mode, rest] = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  const std::string input = (mode & 1U) != 0 ? universal(rest) : std::string{rest};
  const auto bytes = std::as_bytes(std::span{input.data(), input.size()});
  hefesto::fuzz::check_dependency_reader(bytes, {});
  hefesto::fuzz::check_dependency_reader(bytes, {512, 4, 2});
  return 0;
}
