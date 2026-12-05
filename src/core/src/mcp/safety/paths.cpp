// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Paths in tool arguments (agent-mcp-server "Path sandboxing").

#include "hefesto/mcp/safety/paths.hpp"

#include <cctype>
#include <optional>
#include <string>

#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp::safety {

namespace {

constexpr std::size_t kMaxPathBytes = 4096;  // PATH_MAX; longer arguments are refused

int hex_value(char c) noexcept {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

std::optional<std::string> percent_decode(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '%') {
      out += text[i];
      continue;
    }
    const int high = i + 2 < text.size() ? hex_value(text[i + 1]) : -1;
    const int low = i + 2 < text.size() ? hex_value(text[i + 2]) : -1;
    if (high < 0 || low < 0) {
      return std::nullopt;
    }
    out += static_cast<char>((high << 4) | low);
    i += 2;
  }
  return out;
}

diag::Diagnostic refused(std::string_view argument, std::string reason) {
  return diag::make(codes::kPathOutsideSandbox,
                    "path '" + std::string{argument} + "' is outside the project's sandbox: " + std::move(reason));
}

}  // namespace

std::optional<platform::Path> file_uri_path(std::string_view uri) {
  constexpr std::string_view kScheme = "file://";
  if (!uri.starts_with(kScheme)) {
    return std::nullopt;
  }
  std::string_view rest = uri.substr(kScheme.size());
  if (rest.starts_with("localhost/")) {
    rest.remove_prefix(std::string_view{"localhost"}.size());
  }
  if (!rest.starts_with('/') || rest.find_first_of("?#") != std::string_view::npos) {
    return std::nullopt;
  }
  const auto decoded = percent_decode(rest);
  if (!decoded || decoded->find('\0') != std::string::npos) {
    return std::nullopt;
  }
  return platform::Path{*decoded};
}

std::string file_uri(const platform::Path& path) {
  constexpr std::string_view kHex = "0123456789ABCDEF";
  std::string out = "file://";
  for (const char ch : path.generic_string()) {
    const auto byte = static_cast<unsigned char>(ch);
    const bool plain = std::isalnum(byte) != 0 || ch == '/' || ch == '-' || ch == '.' || ch == '_' || ch == '~';
    if (plain && byte < 0x80U) {
      out += ch;
    } else {
      out += '%';
      out += kHex[byte >> 4U];
      out += kHex[byte & 0x0FU];
    }
  }
  return out;
}

diag::Outcome<platform::Path> resolve_tool_path(std::string_view argument, const platform::Path& project,
                                                const script::SandboxPolicy& policy, PathAccess access) {
  if (argument.empty() || argument.size() > kMaxPathBytes || argument.find('\0') != std::string_view::npos) {
    return refused(argument, "not a usable path");
  }
  platform::Path path{std::string{argument}};
  if (argument.starts_with("file:")) {
    const auto from_uri = file_uri_path(argument);
    if (!from_uri) {
      return refused(argument, "only file:///<absolute path> URIs are accepted");
    }
    path = *from_uri;
  }
  if (path.is_relative()) {
    path = project / path;
  }
  const script::SandboxFilesystem sandbox{policy};
  const bool write = access == PathAccess::write;
  const script::PathDecision decision = sandbox.check(write ? "write" : "read", path.string(), project);
  if (!decision.allowed) {
    return refused(argument, decision.normalized.string() + " is not under a granted root");
  }
  if (write && !decision.writable) {
    return refused(argument, decision.normalized.string() + " is read-only");
  }
  return decision.normalized;
}

}  // namespace hefesto::mcp::safety
