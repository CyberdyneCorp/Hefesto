// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The method table of the MCP server (design D6, D7; Q-AGENT-8, -17, -21,
// -22, -23, -29): the lifecycle, ping, logging, the tool listing inline on
// the reader thread; tool calls and resource reads queued on the session's
// CallQueue.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include <utility>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/mcp/server/call_queue.hpp"
#include "hefesto/mcp/server/cursor.hpp"
#include "hefesto/mcp/server/resource_provider.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/ui/state.hpp"
#include "hefesto/version.hpp"
#include "mcp/server/progress.hpp"
#include "mcp/server/server_impl.hpp"

namespace hefesto::mcp {

namespace {

diag::Diagnostic invalid_params(std::string text) {
  return diag::make(codes::kInvalidParams, std::move(text));
}

Json initialize_result(const ServerConfig& config) {
  Json tools = Json::object();
  tools["listChanged"] = true;
  Json resources = Json::object();
  resources["subscribe"] = true;
  resources["listChanged"] = true;
  Json capabilities = Json::object();
  capabilities["logging"] = Json::object();
  capabilities["resources"] = std::move(resources);
  capabilities["tools"] = std::move(tools);
  Json info = Json::object();
  info["name"] = "hefesto";
  info["title"] = "Hefesto";
  info["version"] = config.server_version.empty() ? std::string{hefesto::kVersion} : config.server_version;
  Json result = Json::object();
  result["protocolVersion"] = std::string{kProtocolVersion};
  result["capabilities"] = std::move(capabilities);
  result["serverInfo"] = std::move(info);
  result["instructions"] = instructions_text(config.grant, config.scratch);
  return result;
}

// The optional `cursor` member of `params` as a cursor of `kind`.
diag::Outcome<std::optional<Cursor>> read_cursor(const Json& params, CursorKind kind) {
  if (!params.is_object() || !params.contains("cursor") || params["cursor"].is_null()) {
    return std::optional<Cursor>{};
  }
  if (!params["cursor"].is_string()) {
    return invalid_params("Invalid cursor: the cursor must be a string.");
  }
  diag::Outcome<Cursor> cursor = Cursor::decode(params["cursor"].get<std::string>(), kind);
  if (!cursor.ok()) {
    return cursor.error();
  }
  return std::optional<Cursor>{std::move(cursor).value()};
}

// clientInfo.<key> of initialize params when it is a string; "" otherwise.
std::string client_info(const Json& params, const char* key) {
  if (!params.is_object() || !params.contains("clientInfo")) {
    return {};
  }
  const Json& info = params["clientInfo"];
  return info.is_object() && info.contains(key) && info[key].is_string() ? info[key].get<std::string>() : std::string{};
}

Json resource_json(const Resource& r) {
  Json out = Json::object();
  out["uri"] = r.uri;
  out["name"] = r.name;
  if (!r.title.empty()) {
    out["title"] = r.title;
  }
  if (!r.description.empty()) {
    out["description"] = r.description;
  }
  out["mimeType"] = r.mime_type;
  return out;
}

Json template_json(const ResourceTemplate& t) {
  Json out = Json::object();
  out["uriTemplate"] = t.uri_template;
  out["name"] = t.name;
  if (!t.title.empty()) {
    out["title"] = t.title;
  }
  if (!t.description.empty()) {
    out["description"] = t.description;
  }
  out["mimeType"] = t.mime_type;
  return out;
}

bool is_resource_method(std::string_view method) {
  return method == "resources/list" || method == "resources/read" || method == "resources/templates/list" ||
         method == "resources/subscribe" || method == "resources/unsubscribe";
}

// The `uri` string of resources/read, subscribe and unsubscribe params.
std::optional<std::string> uri_param(const Json& params) {
  if (!params.is_object() || !params.contains("uri") || !params["uri"].is_string()) {
    return std::nullopt;
  }
  return params["uri"].get<std::string>();
}

// An error naming `uri`: -32002 for MCP-RES-001, -32602 for MCP-RES-002
// (a resource that cannot be subscribed to), else by code.
Json uri_error(const rpc::Message& message, const diag::Diagnostic& error, const std::string& uri) {
  Json extra = Json::object();
  extra["uri"] = uri;
  const int code = error.code == codes::kNotSubscribable ? rpc_error::kInvalidParams : rpc::rpc_code_of(error.code);
  return rpc::make_error(message.id, code, error, extra);
}

// The progress token of a request, when it has a usable one.
std::optional<Json> progress_token(const Json& params) {
  const auto meta = params.find("_meta");
  if (meta == params.end() || !meta->is_object()) {
    return std::nullopt;
  }
  const auto token = meta->find("progressToken");
  if (token == meta->end() || !(token->is_string() || token->is_number_integer())) {
    return std::nullopt;
  }
  return *token;
}

}  // namespace

void Server::Impl::dispatch(rpc::Message message) {
  switch (message.kind) {
    case rpc::Message::Kind::request:
      handle_request(message);
      return;
    case rpc::Message::Kind::notification:
      handle_notification(message);
      return;
    case rpc::Message::Kind::response:
      log(diag::Diagnostic{diag::Severity::info, std::string{codes::kInvalidRequest},
                           "A response was received; the server sends no requests (ignored).", {}, {}});
      return;
  }
}

// The method switch (design D6; cognitive complexity up to 25 allowed).
void Server::Impl::handle_request(const rpc::Message& message) {
  const std::string& method = message.method;
  if (in_flight(message.id->key())) {
    // Any request, also one answered inline, while a call with its id is
    // queued or running: two responses would carry the same id.
    send_error(message.id, diag::make(codes::kDuplicateId, "The request id " + write_json(message.id->to_json()) +
                                                               " is still in progress."));
    return;
  }
  if (method == "ping") {
    send(rpc::make_result(*message.id, Json::object()));
    return;
  }
  if (method == "initialize") {
    on_initialize(message);
    return;
  }
  if (state_.load() == State::awaiting_initialize) {
    send_error(message.id, diag::make(codes::kNotInitialized, "The first request must be 'initialize'."));
    return;
  }
  if (method == "tools/list") {
    on_tools_list(message);
  } else if (method == "tools/call") {
    on_tools_call(message);
  } else if (is_resource_method(method)) {
    on_resources(message);
  } else if (method == "logging/setLevel") {
    on_set_level(message);
  } else {
    send_error(message.id, diag::make(codes::kUnknownMethod, "Method not found: " + method));
  }
}

void Server::Impl::handle_notification(const rpc::Message& message) {
  if (message.method == "notifications/initialized") {
    State expected = State::initialized_pending;
    state_.compare_exchange_strong(expected, State::operating);
  } else if (message.method == "notifications/cancelled") {
    on_cancelled(message);
  }
  // Every other notification is ignored (design D6).
}

void Server::Impl::on_initialize(const rpc::Message& message) {
  if (state_.load() != State::awaiting_initialize) {
    send_error(message.id, diag::make(codes::kNotInitialized, "The session is already initialized."));
    return;
  }
  const Json& params = message.params;
  std::string requested;
  if (params.is_object() && params.contains("protocolVersion") && params["protocolVersion"].is_string()) {
    requested = params["protocolVersion"].get<std::string>();
  }
  if (config_.client_name.empty()) {
    config_.client_name = client_info(params, "name");
  }
  config_.client_version = client_info(params, "version");
  AuditRecord record;
  record.kind = "initialize";
  record.session_id = config_.session_id;
  record.client = config_.client_name;
  record.request_id = write_json(message.id->to_json());
  record.outcome = "ok";
  record.extra = Json::object();
  record.extra["requestedProtocolVersion"] = requested;
  record.extra["protocolVersion"] = std::string{kProtocolVersion};
  if (!config_.client_version.empty()) {
    record.extra["clientVersion"] = config_.client_version;
  }
  (void)audit_.append(record);  // a failed write stops edit and run calls (AuditSink::writable)
  send(rpc::make_result(*message.id, initialize_result(config_)));
  state_.store(State::initialized_pending);
  flush_logs();
}

void Server::Impl::on_set_level(const rpc::Message& message) {
  const Json& params = message.params;
  const std::optional<LogLevel> level =
      params.is_object() && params.contains("level") && params["level"].is_string()
          ? parse_log_level(params["level"].get<std::string>())
          : std::nullopt;
  if (!level) {
    send_error(message.id, invalid_params("logging/setLevel needs a level: debug, info, notice, warning, error, "
                                          "critical, alert or emergency."));
    return;
  }
  level_.store(*level);
  send(rpc::make_result(*message.id, Json::object()));
}

void Server::Impl::on_tools_list(const rpc::Message& message) {
  diag::Outcome<std::optional<Cursor>> cursor = read_cursor(message.params, CursorKind::tools);
  if (!cursor.ok()) {
    send_error(message.id, cursor.error());
    return;
  }
  const std::vector<const tools::ToolDescriptor*> listed =
      host_.dispatcher != nullptr ? registry_.listed(host_.dispatcher->registry(), config_.grant)
                                  : registry_.listed(config_.grant);
  Json page = Json::array();
  std::string last;
  bool more = false;
  for (const tools::ToolDescriptor* d : listed) {
    if (cursor.value() && d->name <= cursor.value()->last_key) {
      continue;
    }
    if (page.size() == config_.limits.default_page) {
      more = true;
      break;
    }
    page.push_back(tools::Registry::describe(*d));
    last = d->name;
  }
  Json result = Json::object();
  result["tools"] = std::move(page);
  if (more) {
    result["nextCursor"] = Cursor{CursorKind::tools, last}.encode();
  }
  send(rpc::make_result(*message.id, std::move(result)));
}

bool Server::Impl::rate_limited() {
  const Clock::time_point now = clock().now();
  const std::lock_guard lock{calls_mutex_};
  while (!call_times_.empty() && now - call_times_.front() >= config_.limits.rate_window) {
    call_times_.pop_front();
  }
  if (call_times_.size() >= config_.limits.max_calls_per_window) {
    return true;
  }
  call_times_.push_back(now);
  return false;
}

bool Server::Impl::in_flight(const std::string& id_key) {
  const std::lock_guard lock{calls_mutex_};
  return in_flight_.contains(id_key);
}

void Server::Impl::finish_call(const std::string& id_key) {
  const std::lock_guard lock{calls_mutex_};
  in_flight_.erase(id_key);
}

void Server::Impl::send_tool_result(const rpc::RequestId& id, const Json& result) {
  send(rpc::make_result(id, result));
}

void Server::Impl::queue_call(const rpc::Message& message,
                              std::function<void(const std::shared_ptr<CancelSignal>&)> body, bool tool_call) {
  const std::string key = message.id->key();
  {
    const std::lock_guard lock{calls_mutex_};
    if (!in_flight_.insert(key).second) {
      send_error(message.id, diag::make(codes::kDuplicateId, "The request id " + write_json(message.id->to_json()) +
                                                                 " is still in progress."));
      return;
    }
  }
  if (tool_call && rate_limited()) {
    finish_call(key);
    const diag::Diagnostic limited = diag::make(
        codes::kQueueLimit, "More than " + std::to_string(config_.limits.max_calls_per_window) +
                                " tool calls in one second.");
    send_tool_result(*message.id, tools::to_json(tools::ToolResult::error(limited)));
    return;
  }
  std::atomic<bool>* interrupt = host_.editor != nullptr ? &ui::state(*host_.editor).interrupt_pending : nullptr;
  auto cancel = std::make_shared<CancelSignal>(interrupt);
  CallQueue::Job job;
  job.connection = connection_;
  job.id_key = key;
  job.cancel = cancel;
  job.run = [cancel, body = std::move(body)] { body(cancel); };
  job.on_dropped = [this, key] { finish_call(key); };
  diag::Status pushed = queue_.push(std::move(job));
  if (pushed.ok()) {
    return;
  }
  finish_call(key);
  if (tool_call) {
    send_tool_result(*message.id, tools::to_json(tools::ToolResult::error(pushed.error())));
  } else {
    send_error(message.id, pushed.error());
  }
}

void Server::Impl::on_tools_call(const rpc::Message& message) {
  const Json& params = message.params;
  if (!params.is_object() || !params.contains("name") || !params["name"].is_string()) {
    send_error(message.id, invalid_params("tools/call needs the tool's name."));
    return;
  }
  if (params.contains("arguments") && !params["arguments"].is_object()) {
    send_error(message.id, diag::make(codes::kSchemaMismatch, "The arguments of a tool call must be an object."));
    return;
  }
  const rpc::RequestId id = *message.id;
  queue_call(
      message, [this, id, params](const std::shared_ptr<CancelSignal>& cancel) { run_tool_call(id, params, cancel); },
      true);
}

void Server::Impl::run_tool_call(const rpc::RequestId& id, const Json& params,
                                 const std::shared_ptr<CancelSignal>& cancel) {
  const std::string key = id.key();
  const std::string name = params["name"].get<std::string>();
  const Json arguments = params.contains("arguments") ? params["arguments"] : Json::object();
  std::unique_ptr<detail::ThrottledProgress> progress;
  if (const std::optional<Json> token = progress_token(params)) {
    progress = std::make_unique<detail::ThrottledProgress>(
        *token, clock(), config_.limits.progress_interval, [this](const Json& m) { send(m); },
        [this] { return operating(); });
  }
  tools::CallContext context;
  context.dispatcher = host_.dispatcher;
  context.editor = host_.editor;
  context.grant = config_.grant;
  context.files = host_.files;
  context.cancel = cancel.get();
  context.progress = progress.get();
  context.clock = &clock();
  context.limits = &config_.limits;
  context.client = config_.client_name;
  context.client_version = config_.client_version;
  context.session_id = config_.session_id;
  context.request_id = write_json(id.to_json());
  context.approver = host_.approver;
  context.audit = &audit_;
  context.provenance = host_.provenance;
  context.check_path = host_.check_path;
  context.file_uri = host_.file_uri;
  if (const tools::ToolDescriptor* descriptor = registry_.find(name)) {
    context.deadline = tools::call_deadline(*descriptor, arguments, config_.limits, context.clock->now());
    queue_.arm_deadline(connection_, key, context.deadline);
  }
  diag::Outcome<tools::ToolResult> outcome = registry_.call(name, arguments, context);
  if (progress) {
    progress->close();
  }
  finish_call(key);
  const StopReason reason = cancel->reason();
  if (reason == StopReason::cancelled || reason == StopReason::shutdown) {
    return;  // no response for a cancelled call (Q-AGENT-21)
  }
  if (!outcome.ok()) {
    send_error(id, outcome.error());
    return;
  }
  send_tool_result(id, tools::to_json(outcome.value()));
}

void Server::Impl::on_resources(const rpc::Message& message) {
  queue_call(
      message, [this, message](const std::shared_ptr<CancelSignal>&) { run_resource_call(message); }, false);
}

void Server::Impl::run_resource_call(const rpc::Message& message) {
  const std::string key = message.id->key();
  Json response;
  if (message.method == "resources/read") {
    response = resource_read(message);
  } else if (message.method == "resources/list") {
    response = resource_list(message);
  } else if (message.method == "resources/subscribe") {
    response = resource_subscribe(message);
  } else if (message.method == "resources/unsubscribe") {
    response = resource_unsubscribe(message);
  } else {
    response = templates_list(message);
  }
  finish_call(key);
  send(response);
}

Json Server::Impl::resource_read(const rpc::Message& message) {
  const Json& params = message.params;
  if (!params.is_object() || !params.contains("uri") || !params["uri"].is_string()) {
    return rpc::make_error(message.id, rpc_error::kInvalidParams,
                           invalid_params("resources/read needs the resource's uri."));
  }
  const std::string uri = params["uri"].get<std::string>();
  diag::Outcome<std::vector<ResourceContents>> read = resources_.read(uri);
  if (!read.ok()) {
    Json extra = Json::object();
    extra["uri"] = uri;
    return rpc::make_error(message.id, rpc::rpc_code_of(read.error().code), read.error(), extra);
  }
  Json contents = Json::array();
  for (const ResourceContents& c : read.value()) {
    Json item = Json::object();
    item["uri"] = c.uri;
    item["mimeType"] = c.mime_type;
    item["text"] = c.text;
    contents.push_back(std::move(item));
  }
  Json result = Json::object();
  result["contents"] = std::move(contents);
  return rpc::make_result(*message.id, std::move(result));
}

// resources/subscribe (task 8.4): the provider checks the URI and keeps its
// fingerprint; the connection's Subscriptions keeps it under its canonical
// form (Q-AGENT-25).
Json Server::Impl::resource_subscribe(const rpc::Message& message) {
  const std::optional<std::string> uri = uri_param(message.params);
  if (!uri) {
    return rpc::make_error(message.id, rpc_error::kInvalidParams,
                           invalid_params("resources/subscribe needs the resource's uri."));
  }
  RefreshState& state = subscriptions_->refresh_state();
  diag::Outcome<std::string> canonical = resources_.subscribe(*uri, state);
  if (!canonical.ok()) {
    return uri_error(message, canonical.error(), *uri);
  }
  if (diag::Status added = subscriptions_->add(canonical.value(), *uri); !added.ok()) {
    state.fingerprints.erase(canonical.value());  // add() fails only for a new URI over the limit
    return uri_error(message, added.error(), *uri);
  }
  return rpc::make_result(*message.id, Json::object());
}

// resources/unsubscribe: ends the subscription; an unknown URI is no error
// (MCP 2025-06-18 leaves it open; the subscription is gone either way).
Json Server::Impl::resource_unsubscribe(const rpc::Message& message) {
  const std::optional<std::string> uri = uri_param(message.params);
  if (!uri) {
    return rpc::make_error(message.id, rpc_error::kInvalidParams,
                           invalid_params("resources/unsubscribe needs the resource's uri."));
  }
  subscriptions_->remove(resources_.canonical_uri(*uri));
  return rpc::make_result(*message.id, Json::object());
}

Json Server::Impl::resource_list(const rpc::Message& message) {
  diag::Outcome<std::optional<Cursor>> cursor = read_cursor(message.params, CursorKind::resources);
  if (!cursor.ok()) {
    return rpc::make_error(message.id, rpc_error::kInvalidParams, cursor.error());
  }
  std::optional<std::string> after;
  if (cursor.value()) {
    after = cursor.value()->last_key;
  }
  diag::Outcome<ResourcePage> page = resources_.list(after, config_.limits.default_page);
  if (!page.ok()) {
    return rpc::make_error(message.id, rpc::rpc_code_of(page.error().code), page.error());
  }
  Json list = Json::array();
  for (const Resource& r : page.value().resources) {
    list.push_back(resource_json(r));
  }
  Json result = Json::object();
  result["resources"] = std::move(list);
  if (page.value().next_after) {
    result["nextCursor"] = Cursor{CursorKind::resources, *page.value().next_after}.encode();
  }
  return rpc::make_result(*message.id, std::move(result));
}

Json Server::Impl::templates_list(const rpc::Message& message) {
  diag::Outcome<std::optional<Cursor>> cursor = read_cursor(message.params, CursorKind::templates);
  if (!cursor.ok()) {
    return rpc::make_error(message.id, rpc_error::kInvalidParams, cursor.error());
  }
  Json list = Json::array();
  for (const ResourceTemplate& t : resources_.templates()) {
    if (!cursor.value() || t.uri_template > cursor.value()->last_key) {
      list.push_back(template_json(t));
    }
  }
  Json result = Json::object();
  result["resourceTemplates"] = std::move(list);
  return rpc::make_result(*message.id, std::move(result));
}

void Server::Impl::on_cancelled(const rpc::Message& message) {
  const Json& params = message.params;
  if (!params.is_object() || !params.contains("requestId")) {
    return;
  }
  const Json& raw = params["requestId"];
  std::optional<rpc::RequestId> id;
  if (raw.is_string()) {
    id = rpc::RequestId{raw.get<std::string>()};
  } else if (const std::optional<std::int64_t> n = raw.is_number_integer() ? number_as_int64(raw) : std::nullopt) {
    id = rpc::RequestId{*n};
  }
  if (!id) {
    return;
  }
  const std::string key = id->key();
  // Unknown, finished and `initialize` ids are not queued or running here:
  // the queue reports them unknown and nothing happens (Q-AGENT-21).
  if (queue_.cancel(connection_, key) == CallQueue::CancelResult::removed) {
    finish_call(key);
  }
}

}  // namespace hefesto::mcp
