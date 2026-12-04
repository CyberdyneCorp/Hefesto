// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP-* codes of openspec/changes/m11-agent-mcp-server/design.md D18,
// written once by SCAFFOLD so that no workstream edits this table. A line
// reads HEFESTO_MCP_CODE("MCP-GROUP-NNN", severity, "One-line summary.").
// Never renumber or reuse a code once released.

// Protocol (JSON-RPC 2.0 and the MCP 2025-06-18 lifecycle).
HEFESTO_MCP_CODE("MCP-PROTO-001", error, "Parse error: the message is not valid JSON or not valid UTF-8 (JSON-RPC -32700).")
HEFESTO_MCP_CODE("MCP-PROTO-002", error, "Invalid request: a batch, a bad id, a duplicate object key, or a missing or wrong `jsonrpc` member (JSON-RPC -32600).")
HEFESTO_MCP_CODE("MCP-PROTO-003", error, "Unknown method (JSON-RPC -32601).")
HEFESTO_MCP_CODE("MCP-PROTO-004", error, "Invalid params or an invalid pagination cursor (JSON-RPC -32602).")
HEFESTO_MCP_CODE("MCP-PROTO-005", error, "A request other than `initialize` or `ping` before the `initialize` response, or a second `initialize` (JSON-RPC -32600).")
HEFESTO_MCP_CODE("MCP-PROTO-006", error, "The id of a request still in progress was used again (JSON-RPC -32600).")
// Tools.
HEFESTO_MCP_CODE("MCP-TOOL-001", error, "Unknown tool (JSON-RPC -32602); no command ran.")
HEFESTO_MCP_CODE("MCP-TOOL-002", error, "The tool arguments do not match its input schema (JSON-RPC -32602); no command ran.")
HEFESTO_MCP_CODE("MCP-TOOL-003", error, "A command of the tool failed; the command's own diagnostics follow.")
HEFESTO_MCP_CODE("MCP-TOOL-004", error, "The tool's class is not granted for this connection, or the tool is denied; nothing ran.")
HEFESTO_MCP_CODE("MCP-TOOL-005", error, "The user denied the call on the desktop; nothing ran.")
HEFESTO_MCP_CODE("MCP-TOOL-006", error, "The approval of the call timed out on the desktop (denied); nothing ran.")
HEFESTO_MCP_CODE("MCP-TOOL-007", error, "A command would have asked the user a question, which an agent cannot answer; the question is named and its cautious default was taken.")
HEFESTO_MCP_CODE("MCP-TOOL-008", error, "The command is refused for agents (technology changes, PDK changes, shell, source, crash, quit, exit).")
HEFESTO_MCP_CODE("MCP-TOOL-009", info, "The call was cancelled by the client and its edits were rolled back (audit log only; no response is sent).")
HEFESTO_MCP_CODE("MCP-TOOL-010", error, "No such cell.")
HEFESTO_MCP_CODE("MCP-TOOL-011", error, "No 3D renderer is available in this session.")
// Arguments.
HEFESTO_MCP_CODE("MCP-ARG-001", error, "The path lies outside the project's sandbox.")
HEFESTO_MCP_CODE("MCP-ARG-002", error, "The value is not on the internal grid, is malformed, or the rectangle is empty; nothing is rounded.")
HEFESTO_MCP_CODE("MCP-ARG-003", error, "The coordinate or value is out of range.")
HEFESTO_MCP_CODE("MCP-ARG-004", error, "Unknown layer.")
// Input limits (Q-AGENT-23).
HEFESTO_MCP_CODE("MCP-LIMIT-001", error, "The message is longer than 4 MiB; it was discarded up to its newline.")
HEFESTO_MCP_CODE("MCP-LIMIT-002", error, "JSON nesting deeper than 64 levels.")
HEFESTO_MCP_CODE("MCP-LIMIT-003", error, "A string longer than 1 MiB, an array of more than 100,000 elements or an object of more than 10,000 members.")
HEFESTO_MCP_CODE("MCP-LIMIT-004", error, "Too many items in one call (rectangles, labels or steps).")
HEFESTO_MCP_CODE("MCP-LIMIT-005", error, "The call reached its time limit and was stopped; its edits were rolled back.")
HEFESTO_MCP_CODE("MCP-LIMIT-006", error, "Too many requests queued or running on the connection (64), or more than 100 tool calls in one second.")
HEFESTO_MCP_CODE("MCP-LIMIT-007", error, "The image is larger than 4,096 pixels per side or 16 MiB of PNG.")
HEFESTO_MCP_CODE("MCP-LIMIT-008", warning, "The result was paged or cut; the rest is reachable with the cursor or the resource link given.")
// Resources.
HEFESTO_MCP_CODE("MCP-RES-001", error, "Unknown resource (JSON-RPC -32002).")
HEFESTO_MCP_CODE("MCP-RES-002", error, "The resource cannot be subscribed to.")
// Safety.
HEFESTO_MCP_CODE("MCP-SAFETY-001", error, "The MCP server is not enabled for this project (enable it with `hefesto-cli mcp enable --project <dir>`).")
HEFESTO_MCP_CODE("MCP-SAFETY-002", error, "The project is confidential and the user has not acknowledged that an MCP client may send its data elsewhere.")
HEFESTO_MCP_CODE("MCP-SAFETY-003", error, "The project's settings disable the MCP server or restrict it.")
HEFESTO_MCP_CODE("MCP-SAFETY-004", error, "The audit log cannot be written; edit and run calls are refused.")
// Desktop endpoint.
HEFESTO_MCP_CODE("MCP-ENDPOINT-001", error, "The socket directory is unsafe (owner or permissions) or cannot be created.")
HEFESTO_MCP_CODE("MCP-ENDPOINT-002", error, "The connection's token does not match.")
HEFESTO_MCP_CODE("MCP-ENDPOINT-003", error, "The connecting process belongs to another user.")
HEFESTO_MCP_CODE("MCP-ENDPOINT-004", error, "Too many connections to the session (4).")
HEFESTO_MCP_CODE("MCP-ENDPOINT-005", error, "No running desktop session to attach to (or several, and none named).")
HEFESTO_MCP_CODE("MCP-ENDPOINT-006", error, "The desktop endpoint is not available on this platform.")
