// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Device-current maps (capability reliability-ir-drop, "Load current
// sources", Q-RELIABILITY-15; design D8): the area contract of the DEVCUR
// workstream (round 2). Declared by the scaffold; answers CORE-NOTIMPL-016
// until the workstream lands it.
//
// Owner: DEVCUR.

#pragma once

#include <map>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/reliability/common.hpp"

namespace hefesto::reliability {

/// For each device model: the terminal-current vector of each terminal.
struct DeviceCurrentMap {
  std::map<std::string, std::map<std::string, std::string>, std::less<>> vectors;
};

/// Reads `device-currents.json` (REL-LIMIT-002).
[[nodiscard]] diag::Outcome<DeviceCurrentMap> parse_device_current_map(std::string_view text,
                                                                       const Limits& limits = {});

}  // namespace hefesto::reliability
