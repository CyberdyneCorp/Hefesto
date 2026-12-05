// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Paths in tool arguments (capability agent-mcp-server "Path sandboxing";
// Q-AGENT-24): resolved relative to the project folder, `file://` URIs
// accepted for the same paths, symbolic links resolved and the result
// checked by the project's script sandbox policy (the decision of
// script::SandboxFilesystem). The roots a client announces are never
// consulted. A refused path fails with MCP-ARG-001.
//
// Owner: SAFETY (design D3).

#pragma once

#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/script/tcl/sandbox.hpp"

namespace hefesto::mcp::safety {

enum class PathAccess { read, write };

/// The absolute path (links resolved) that `argument` names, when the
/// sandbox `policy` allows `access` to it. `argument` is a path relative to
/// `project`, an absolute path, or a `file://` URI (`file:///abs` or
/// `file://localhost/abs`, percent-encoded). MCP-ARG-001 otherwise, with the
/// sandbox's reason.
[[nodiscard]] diag::Outcome<platform::Path> resolve_tool_path(std::string_view argument, const platform::Path& project,
                                                              const script::SandboxPolicy& policy, PathAccess access);

/// The path of a `file://` URI; nullopt when it is not one this server
/// accepts (another host, a relative path, a bad escape, a NUL byte).
[[nodiscard]] std::optional<platform::Path> file_uri_path(std::string_view uri);

/// The `file:///` URI of the absolute path `path` (bytes other than
/// unreserved characters and `/` percent-encoded); file_uri_path() reads it
/// back.
[[nodiscard]] std::string file_uri(const platform::Path& path);

}  // namespace hefesto::mcp::safety
