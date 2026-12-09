// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Constants of the OPS-NET codes (src/core/src/ops/net/codes.inc,
// docs/diagnostics/codes/ops.md section NET).
//
// Owner: NET.

#pragma once

#include <string_view>

namespace hefesto::ops::net::codes {

inline constexpr std::string_view kEndpointRefused = "OPS-NET-001";
inline constexpr std::string_view kEndpointEmpty = "OPS-NET-002";

}  // namespace hefesto::ops::net::codes
