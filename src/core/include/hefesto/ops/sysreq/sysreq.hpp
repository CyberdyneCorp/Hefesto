// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Minimum system requirements (capability hefesto-product-operations
// "Minimum system requirements"; openspec/changes/m13-operations design
// D10, Q-TAPEOUT-146). Area contract only in round 1: the SYSREQ
// workstream implements it in round 2.
//
// Owner: SYSREQ (skeleton by SCAFFOLD).

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/ops/ports.hpp"

namespace hefesto::ops::sysreq {

/// Cap of the requirements table (Q-TAPEOUT-153).
inline constexpr std::size_t kTableLimit = 64 * 1024;

/// One requirement row of one platform.
struct Requirement {
  std::string platform;  // "linux", "macos"
  std::string item;      // "os", "arch", "glibc", "memory", "gpu"
  std::string minimum;
  std::string recommended;
};

struct Table {
  std::vector<Requirement> rows;
};

enum class Status : std::uint8_t { ok, below_recommended, below_minimum, unknown };

struct ItemResult {
  std::string item;
  std::string required;
  std::string recommended;
  std::string found;
  Status status = Status::unknown;
};

struct SystemReport {
  std::vector<ItemResult> items;
};

[[nodiscard]] diag::Outcome<Table> read_table(std::string_view json);
[[nodiscard]] SystemReport check_system(const SystemProbe& probe, const Table& table);
[[nodiscard]] std::string format(const SystemReport& report);

}  // namespace hefesto::ops::sysreq
