// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// OPS-NET-* codes (capability hefesto-product-operations "Operations
// endpoints and offline operation", "Operations input limits";
// openspec/changes/m13-operations design D11, D18), included by
// ops/codes.cpp. Document every code in docs/diagnostics/codes/ops.md
// (section NET).
//
// Owner: NET (001-002 added by the round-1 core workstream).

HEFESTO_OPS_CODE("OPS-NET-001", error, "An operations endpoint URL is refused: not https, longer than 2048 bytes (limit: endpoint URL), with user information, or, in a test build, a host that is not a loopback address.")
HEFESTO_OPS_CODE("OPS-NET-002", info, "The operations endpoint is empty in this build and settings; nothing is sent.")
