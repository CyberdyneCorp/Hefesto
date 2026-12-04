// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The JSON-RPC 2.0 message model (design D6, Q-AGENT-8, Q-AGENT-17).
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "hefesto/mcp/rpc/message.hpp"

#include <utility>

#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp::rpc {

namespace {

DecodeError invalid(std::string text, std::optional<RequestId> id = std::nullopt,
                    std::string_view code = codes::kInvalidRequest, int rpc = rpc_error::kInvalidRequest) {
  return DecodeError{diag::make(code, std::move(text)), rpc, std::move(id)};
}

// The id member: nullopt when absent; an error when present but not a
// string of at most `max_bytes` bytes or an integer within the range.
std::variant<std::optional<RequestId>, DecodeError> decode_id(const Json& message, const Limits& limits) {
  const auto it = message.find("id");
  if (it == message.end()) {
    return std::optional<RequestId>{};
  }
  const Json& id = *it;
  if (id.is_string()) {
    const auto& text = id.get_ref<const std::string&>();
    if (text.size() > limits.max_id_bytes) {
      return invalid("A request id string is longer than " + std::to_string(limits.max_id_bytes) + " bytes.");
    }
    return std::optional<RequestId>{RequestId{text}};
  }
  if (id.is_number_integer()) {
    const std::optional<std::int64_t> number = number_as_int64(id);
    if (number && *number <= limits.max_id_integer && *number >= -limits.max_id_integer) {
      return std::optional<RequestId>{RequestId{*number}};
    }
    return invalid("A request id integer is outside [-(2^53-1), 2^53-1].");
  }
  return invalid("A request id must be a string or an integer.");
}

bool has_version(const Json& message) {
  const auto it = message.find("jsonrpc");
  return it != message.end() && it->is_string() && it->get_ref<const std::string&>() == "2.0";
}

std::variant<Message, DecodeError> decode_call(const Json& message, std::optional<RequestId> id) {
  const Json& method = message.at("method");
  if (!method.is_string()) {
    return invalid("The method must be a string.", std::move(id));
  }
  Message decoded;
  decoded.kind = id ? Message::Kind::request : Message::Kind::notification;
  decoded.id = std::move(id);
  decoded.method = method.get<std::string>();
  const auto params = message.find("params");
  if (params != message.end()) {
    if (!params->is_object()) {
      DecodeError error = invalid("The params of '" + decoded.method + "' must be an object.", decoded.id,
                                  codes::kInvalidParams, rpc_error::kInvalidParams);
      error.notification = decoded.kind == Message::Kind::notification;
      return error;
    }
    decoded.params = *params;
  }
  return decoded;
}

}  // namespace

Json RequestId::to_json() const {
  return std::visit([](const auto& v) { return Json(v); }, value_);
}

std::string RequestId::key() const {
  if (const auto* text = std::get_if<std::string>(&value_)) {
    return "s:" + *text;
  }
  return "i:" + std::to_string(std::get<std::int64_t>(value_));
}

std::variant<Message, DecodeError> decode_message(const Json& value, const Limits& limits) {
  if (value.is_array()) {
    return invalid("Batch requests are not supported (MCP 2025-06-18).");
  }
  if (!value.is_object()) {
    return invalid("A message must be a JSON object.");
  }
  const bool is_call = value.contains("method");
  if (!is_call && (value.contains("result") || value.contains("error"))) {
    // A response: the server sends no requests, so the caller ignores it.
    Message response;
    response.kind = Message::Kind::response;
    return response;
  }
  auto id_or_error = decode_id(value, limits);
  if (auto* error = std::get_if<DecodeError>(&id_or_error)) {
    return std::move(*error);
  }
  std::optional<RequestId> id = std::get<std::optional<RequestId>>(std::move(id_or_error));
  if (!has_version(value)) {
    return invalid("The member \"jsonrpc\" must be \"2.0\".", std::move(id));
  }
  if (!is_call) {
    return invalid("The message has no method.", std::move(id));
  }
  return decode_call(value, std::move(id));
}

Json make_result(const RequestId& id, Json result) {
  Json message = Json::object();
  message["jsonrpc"] = "2.0";
  message["id"] = id.to_json();
  message["result"] = std::move(result);
  return message;
}

Json make_error(const std::optional<RequestId>& id, int rpc_code, const diag::Diagnostic& error, const Json& extra) {
  Json data = Json::object();
  data["code"] = error.code;
  if (extra.is_object()) {
    for (const auto& [key, member] : extra.items()) {
      data[key] = member;
    }
  }
  Json body = Json::object();
  body["code"] = rpc_code;
  body["message"] = error.text;
  body["data"] = std::move(data);
  Json message = Json::object();
  message["jsonrpc"] = "2.0";
  message["id"] = id ? id->to_json() : Json(nullptr);
  message["error"] = std::move(body);
  return message;
}

Json make_notification(std::string_view method, Json params) {
  Json message = Json::object();
  message["jsonrpc"] = "2.0";
  message["method"] = std::string{method};
  if (!params.is_null()) {
    message["params"] = std::move(params);
  }
  return message;
}

int rpc_code_of(std::string_view code) noexcept {
  if (code == codes::kParseError || code == codes::kMessageTooLong || code == codes::kTooDeep ||
      code == codes::kTooLarge) {
    return rpc_error::kParseError;
  }
  if (code == codes::kInvalidRequest || code == codes::kNotInitialized || code == codes::kDuplicateId) {
    return rpc_error::kInvalidRequest;
  }
  if (code == codes::kUnknownMethod) {
    return rpc_error::kMethodNotFound;
  }
  if (code == codes::kInvalidParams || code == codes::kUnknownTool || code == codes::kSchemaMismatch) {
    return rpc_error::kInvalidParams;
  }
  if (code == codes::kUnknownResource) {
    return rpc_error::kResourceNotFound;
  }
  return rpc_error::kInternalError;
}

}  // namespace hefesto::mcp::rpc
