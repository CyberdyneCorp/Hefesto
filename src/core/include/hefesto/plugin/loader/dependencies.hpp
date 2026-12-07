// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Bounded readers of a native library's dependency list (capability
// plugin-security-and-platforms, Requirement "Native library dependency
// resolution"; Q-PLUGIN-10; openspec/changes/m13-plugins design D7, task
// 6.4): ELF `DT_NEEDED`, `DT_RPATH`, `DT_RUNPATH` (64-bit little-endian, the
// two Linux platforms of the matrix) and Mach-O `LC_LOAD_DYLIB` (and its weak,
// re-export, lazy and upward forms) and `LC_RPATH` (64-bit, thin or the
// arm64 slice of a universal file).
//
// The readers never map or execute anything: they parse bytes. Caps (crafted
// input, Q-PLUGIN-16 style, identical in both magic-compat modes): at most
// 64 MiB of the file is read, 256 dependencies and 64 run paths; past a cap
// the read fails with PLUGIN-LOAD-105. Bytes that are not a supported
// library, or structures outside the file, fail with PLUGIN-LOAD-101.
//
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::plugin::loader {

enum class BinaryFormat : std::uint8_t { elf, macho };

struct DependencyLimits {
  std::size_t max_header_bytes = std::size_t{64} << 20;  // 64 MiB
  std::size_t max_dependencies = 256;
  std::size_t max_run_paths = 64;
};

struct DependencyList {
  BinaryFormat format = BinaryFormat::elf;
  /// ELF: DT_NEEDED sonames in order. Mach-O: the dylib paths of the load
  /// commands in order.
  std::vector<std::string> needed;
  /// ELF: DT_RPATH then DT_RUNPATH, each split at ':'. Mach-O: LC_RPATH.
  std::vector<std::string> run_paths;
};

[[nodiscard]] hefesto::diag::Outcome<DependencyList> dependencies(std::span<const std::byte> bytes,
                                                         const DependencyLimits& limits = {});

}  // namespace hefesto::plugin::loader
