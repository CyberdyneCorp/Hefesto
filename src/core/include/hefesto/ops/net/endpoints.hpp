// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Operations endpoints (capability hefesto-product-operations "Operations
// endpoints and offline operation", "Operations input limits";
// openspec/changes/m13-operations design D11, Q-TAPEOUT-135, -153). The
// compiled defaults come from the CMake cache variables
// HEFESTO_OPS_CRASH_URL, HEFESTO_OPS_TELEMETRY_URL and
// HEFESTO_UPDATE_FEED_URL, empty in source and CI builds; only the release
// job sets them. An empty endpoint means nothing is sent.
//
// Owner: NET (endpoints and the URL policy added by the round-1 core
// workstream; the transport and scheduler are NET's, round 2).

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/diag/outcome.hpp"

namespace hefesto::ops::net {

/// The compiled defaults of the three endpoints.
struct CompiledEndpoints {
  std::string_view crash;
  std::string_view telemetry;
  std::string_view update_feed;
};

[[nodiscard]] CompiledEndpoints compiled_endpoints() noexcept;

/// True in builds configured with HEFESTO_OPS_TEST=ON: every endpoint must
/// be a loopback host (127.0.0.1, ::1, localhost), where plain http is
/// also accepted.
[[nodiscard]] bool test_build() noexcept;

/// Cap of an endpoint URL (Q-TAPEOUT-153).
inline constexpr std::size_t kEndpointUrlLimit = 2048;

/// OPS-NET-001 unless `url` is an https URL (or, in a test build, an http
/// or https URL of a loopback host) of at most 2048 bytes without user
/// information. The empty URL is valid: it means "do not send".
[[nodiscard]] diag::Status validate_endpoint(std::string_view url, bool test = test_build());

/// The endpoint of `key` (ops.crash-endpoint, ops.telemetry-endpoint or
/// updates.feed-url): the user layer's value, else the compiled default.
[[nodiscard]] std::string effective_endpoint(const app::SettingsStack& settings, std::string_view key);

}  // namespace hefesto::ops::net
