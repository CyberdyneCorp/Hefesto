// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diagnostic codes of the mcp area (openspec/changes/m11-agent-mcp-server
// design.md D18), declared once in src/core/src/mcp/codes.inc and documented
// in docs/diagnostics/codes/mcp.md, and the JSON-RPC error numbers of
// Q-AGENT-17. Every workstream of the change uses these constants; none
// edits the table.
//
// Owner: SCAFFOLD (m11-agent-mcp-server design D3).

#pragma once

#include <string_view>

namespace hefesto::mcp::codes {

// Protocol.
inline constexpr std::string_view kParseError = "MCP-PROTO-001";
inline constexpr std::string_view kInvalidRequest = "MCP-PROTO-002";
inline constexpr std::string_view kUnknownMethod = "MCP-PROTO-003";
inline constexpr std::string_view kInvalidParams = "MCP-PROTO-004";
inline constexpr std::string_view kNotInitialized = "MCP-PROTO-005";
inline constexpr std::string_view kDuplicateId = "MCP-PROTO-006";
// Tools.
inline constexpr std::string_view kUnknownTool = "MCP-TOOL-001";
inline constexpr std::string_view kSchemaMismatch = "MCP-TOOL-002";
inline constexpr std::string_view kCommandFailed = "MCP-TOOL-003";
inline constexpr std::string_view kClassNotGranted = "MCP-TOOL-004";
inline constexpr std::string_view kDenied = "MCP-TOOL-005";
inline constexpr std::string_view kApprovalTimeout = "MCP-TOOL-006";
inline constexpr std::string_view kPromptRefused = "MCP-TOOL-007";
inline constexpr std::string_view kCommandRefused = "MCP-TOOL-008";
inline constexpr std::string_view kCancelled = "MCP-TOOL-009";
inline constexpr std::string_view kNoSuchCell = "MCP-TOOL-010";
inline constexpr std::string_view kNo3dRenderer = "MCP-TOOL-011";
// Arguments.
inline constexpr std::string_view kPathOutsideSandbox = "MCP-ARG-001";
inline constexpr std::string_view kOffGrid = "MCP-ARG-002";
inline constexpr std::string_view kOutOfRange = "MCP-ARG-003";
inline constexpr std::string_view kUnknownLayer = "MCP-ARG-004";
// Limits.
inline constexpr std::string_view kMessageTooLong = "MCP-LIMIT-001";
inline constexpr std::string_view kTooDeep = "MCP-LIMIT-002";
inline constexpr std::string_view kTooLarge = "MCP-LIMIT-003";
inline constexpr std::string_view kTooManyItems = "MCP-LIMIT-004";
inline constexpr std::string_view kTimeLimit = "MCP-LIMIT-005";
inline constexpr std::string_view kQueueLimit = "MCP-LIMIT-006";
inline constexpr std::string_view kImageTooLarge = "MCP-LIMIT-007";
inline constexpr std::string_view kResultCut = "MCP-LIMIT-008";
// Resources.
inline constexpr std::string_view kUnknownResource = "MCP-RES-001";
inline constexpr std::string_view kNotSubscribable = "MCP-RES-002";
// Safety.
inline constexpr std::string_view kNotEnabled = "MCP-SAFETY-001";
inline constexpr std::string_view kConfidential = "MCP-SAFETY-002";
inline constexpr std::string_view kProjectRestricted = "MCP-SAFETY-003";
inline constexpr std::string_view kAuditNotWritable = "MCP-SAFETY-004";
// Desktop endpoint.
inline constexpr std::string_view kEndpointDirectory = "MCP-ENDPOINT-001";
inline constexpr std::string_view kEndpointToken = "MCP-ENDPOINT-002";
inline constexpr std::string_view kEndpointPeer = "MCP-ENDPOINT-003";
inline constexpr std::string_view kEndpointConnections = "MCP-ENDPOINT-004";
inline constexpr std::string_view kEndpointNoSession = "MCP-ENDPOINT-005";
inline constexpr std::string_view kEndpointUnavailable = "MCP-ENDPOINT-006";

/// Unimplemented paths of the change until their workstream lands (design
/// D18); the row is retired at the change's exit (tasks.md 20.1).
inline constexpr std::string_view kNotImplemented = "CORE-NOTIMPL-013";

}  // namespace hefesto::mcp::codes

namespace hefesto::mcp::rpc_error {

// JSON-RPC 2.0 error numbers and the MCP resource error (Q-AGENT-17).
inline constexpr int kParseError = -32700;
inline constexpr int kInvalidRequest = -32600;
inline constexpr int kMethodNotFound = -32601;
inline constexpr int kInvalidParams = -32602;
inline constexpr int kInternalError = -32603;
inline constexpr int kResourceNotFound = -32002;

}  // namespace hefesto::mcp::rpc_error
