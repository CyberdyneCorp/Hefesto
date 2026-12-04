// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The JSON-RPC 2.0 message model of the MCP server (capability
// agent-mcp-server "Protocol version and capabilities", "Errors and
// diagnostic codes", "MCP input limits"; design D6, Q-AGENT-8, Q-AGENT-17):
// requests, notifications and responses, the id forms, the batch refusal
// and the error builder that always carries the Hefesto code in
// `data.code`.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/limits.hpp"

namespace hefesto::mcp::rpc {

/// A request id: a string of at most 256 bytes or an integer in
/// [-(2^53-1), 2^53-1] (Q-AGENT-23).
class RequestId {
 public:
  RequestId() = default;
  explicit RequestId(std::int64_t number) : value_(number) {}
  explicit RequestId(std::string text) : value_(std::move(text)) {}

  [[nodiscard]] Json to_json() const;
  /// A stable key for maps: "i:<n>" or "s:<text>".
  [[nodiscard]] std::string key() const;
  [[nodiscard]] bool is_string() const noexcept { return std::holds_alternative<std::string>(value_); }

  friend bool operator==(const RequestId&, const RequestId&) = default;
  friend auto operator<=>(const RequestId&, const RequestId&) = default;

 private:
  std::variant<std::int64_t, std::string> value_;
};

/// One decoded message.
struct Message {
  enum class Kind : std::uint8_t { request, notification, response };
  Kind kind = Kind::request;
  std::optional<RequestId> id;  // requests and responses with a usable id
  std::string method;           // requests and notifications
  Json params;                  // an object, or null when absent
};

/// Why a message could not be decoded; `id` is the message's id when it
/// could be read, else nullopt (the answer then carries `id` null).
struct DecodeError {
  diag::Diagnostic error;
  int rpc_code = -32600;
  std::optional<RequestId> id;
  /// A notification (a method and no id) with invalid members: it gets no
  /// answer (JSON-RPC 2.0 section 4.1).
  bool notification = false;
};

/// Decodes a parsed message (design D6): a top-level array is a batch,
/// refused with -32600 MCP-PROTO-002 and `id` null (Q-AGENT-8); `jsonrpc`
/// must be "2.0"; an id must have one of the two forms; `method` a string;
/// `params`, when present, an object (a request with array params gets
/// -32602 MCP-PROTO-004). A message with `result` or `error` and no
/// `method` is a response (the server sends no requests, so the caller
/// ignores and logs it).
[[nodiscard]] std::variant<Message, DecodeError> decode_message(const Json& value, const Limits& limits = {});

/// {"jsonrpc":"2.0","id":<id>,"result":<result>}.
[[nodiscard]] Json make_result(const RequestId& id, Json result);

/// {"jsonrpc":"2.0","id":<id or null>,"error":{"code":rpc_code,
/// "message":<text>,"data":{"code":<Hefesto code>, ...extra}}}. `extra`
/// (an object or null) adds members to `data`, e.g. `uri` for -32002.
[[nodiscard]] Json make_error(const std::optional<RequestId>& id, int rpc_code, const diag::Diagnostic& error,
                              const Json& extra = nullptr);

/// {"jsonrpc":"2.0","method":<method>,"params":<params>} (params omitted
/// when null).
[[nodiscard]] Json make_notification(std::string_view method, Json params = nullptr);

/// The JSON-RPC code of a diagnostic raised while reading a message:
/// -32700 for MCP-PROTO-001 and the limits met while parsing, -32600 for
/// MCP-PROTO-002/005/006, -32601 for MCP-PROTO-003, -32602 for
/// MCP-PROTO-004, MCP-TOOL-001 and MCP-TOOL-002, -32002 for MCP-RES-001,
/// -32603 otherwise.
[[nodiscard]] int rpc_code_of(std::string_view hefesto_code) noexcept;

}  // namespace hefesto::mcp::rpc
