// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Usage telemetry (capability hefesto-product-operations "Opt-in usage
// telemetry", "Telemetry record format and queue"; openspec/changes/
// m13-operations design D8, Q-TAPEOUT-133, -134). Area contract only in
// round 1: the TELEMETRY workstream implements it in round 2. Counts are
// keyed by integer ids, so no user string can enter a record (design D2).
//
// Owner: TELEMETRY (skeleton by SCAFFOLD).

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::ops::telemetry {

/// A built-in command's id in the registry; user procedures, macros and
/// aliases all map to kUserDefined.
using CommandId = std::uint32_t;
inline constexpr CommandId kUserDefined = 0xFFFFFFFFU;
/// A dialog id from a fixed enumeration.
using DialogId = std::uint32_t;
/// A hefesto-performance metric id.
using MetricId = std::uint32_t;
/// A UTC day as days since 1970-01-01.
using Day = std::int32_t;

/// Queue caps (Q-TAPEOUT-133, -153).
inline constexpr std::size_t kQueueRecordCap = 64;
inline constexpr std::size_t kQueueByteCap = 1024 * 1024;

/// One day's aggregate record.
struct Record {
  std::string id;  // random, for de-duplication only
  Day day = 0;
  std::vector<std::pair<CommandId, std::uint64_t>> commands;
  std::vector<std::pair<DialogId, std::uint64_t>> dialogs;
};

/// One record as the JSON line that is queued and sent.
[[nodiscard]] diag::Outcome<std::string> to_json(const Record& record);

}  // namespace hefesto::ops::telemetry
