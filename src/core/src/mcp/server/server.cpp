// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP server: reader loop, output, logging (design D6, D7, Q-AGENT-29).
// The method table is in server_methods.cpp.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "hefesto/mcp/server/server.hpp"

#include <array>
#include <utility>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/rpc/transport.hpp"
#include "hefesto/mcp/server/call_queue.hpp"
#include "mcp/server/server_impl.hpp"

namespace hefesto::mcp {

namespace {

constexpr std::array<std::string_view, 8> kLevelNames = {"debug", "info",     "notice", "warning",
                                                          "error", "critical", "alert",  "emergency"};

std::atomic<std::uint64_t> next_connection{1};

bool blank(std::string_view line) {
  return line.find_first_not_of(" \t\r") == std::string_view::npos;
}

}  // namespace

std::string_view log_level_name(LogLevel level) noexcept {
  return kLevelNames.at(static_cast<std::size_t>(level));
}

std::optional<LogLevel> parse_log_level(std::string_view name) noexcept {
  for (std::size_t i = 0; i < kLevelNames.size(); ++i) {
    if (kLevelNames.at(i) == name) {
      return static_cast<LogLevel>(i);
    }
  }
  return std::nullopt;
}

LogLevel log_level_of(diag::Severity severity) noexcept {
  switch (severity) {
    case diag::Severity::error:
      return LogLevel::error;
    case diag::Severity::warning:
      return LogLevel::warning;
    case diag::Severity::info:
      return LogLevel::info;
    default:
      return LogLevel::debug;
  }
}

std::string instructions_text(const tools::Grant& grant, bool scratch) {
  std::string text =
#include "mcp/instructions_text.inc"
      ;
  const std::string classes = tools::grant_text(grant);
  const auto replace = [&text](std::string_view key, std::string_view value) {
    if (const std::size_t at = text.find(key); at != std::string::npos) {
      text.replace(at, key.size(), value);
    }
  };
  replace("{classes}", classes.empty() ? "none" : classes);
  replace("{scratch}", scratch ? " Scratch mode: files you save are written under .hefesto/mcp/scratch/ in the "
                                 "project, never over the project's own files."
                               : "");
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
    text.pop_back();
  }
  return text;
}

Server::Impl::Impl(ServerConfig config, tools::Registry& registry, ResourceProvider& resources, CallQueue& queue,
                   AuditSink& audit)
    : config_(std::move(config)),
      registry_(registry),
      resources_(resources),
      queue_(queue),
      audit_(audit),
      connection_(next_connection.fetch_add(1)),
      level_(config_.level) {}

Clock& Server::Impl::clock() const {
  return host_.clock != nullptr ? *host_.clock : steady_clock();
}

void Server::Impl::send(const Json& message) {
  const std::string line = write_json_line(message);
  const std::lock_guard lock{write_mutex_};
  if (transport_ != nullptr) {
    transport_->write_line(line);
  }
}

void Server::Impl::send_error(const std::optional<rpc::RequestId>& id, const diag::Diagnostic& error,
                              const Json& extra) {
  send(rpc::make_error(id, rpc::rpc_code_of(error.code), error, extra));
}

void Server::Impl::log(const diag::Diagnostic& diagnostic) {
  if (log_level_of(diagnostic.severity) < level_.load()) {
    return;
  }
  if (state_.load() == State::awaiting_initialize) {
    // Bounded: a client streaming lines before `initialize` cannot grow
    // memory; the overflow is dropped (as at startup, mcp_stdio.cpp).
    const std::lock_guard lock{calls_mutex_};
    if (pending_logs_.size() < kMaxPendingLogs) {
      pending_logs_.push_back(diagnostic);
    }
    return;
  }
  Json data = Json::object();
  data["code"] = diagnostic.code;
  data["message"] = diagnostic.text;
  Json params = Json::object();
  params["level"] = std::string{log_level_name(log_level_of(diagnostic.severity))};
  params["logger"] = "hefesto";
  params["data"] = std::move(data);
  send(rpc::make_notification("notifications/message", std::move(params)));
}

void Server::Impl::flush_logs() {
  std::vector<diag::Diagnostic> logs;
  {
    const std::lock_guard lock{calls_mutex_};
    logs.swap(pending_logs_);
  }
  for (const diag::Diagnostic& d : logs) {
    log(d);
  }
}

void Server::Impl::handle_line(std::string_view line) {
  if (blank(line)) {
    return;
  }
  diag::Outcome<Json> parsed = parse_json(line, config_.limits.json);
  if (!parsed.ok()) {
    send_error(std::nullopt, parsed.error());
    return;
  }
  auto decoded = rpc::decode_message(parsed.value(), config_.limits);
  if (auto* error = std::get_if<rpc::DecodeError>(&decoded)) {
    if (!error->notification) {
      send(rpc::make_error(error->id, error->rpc_code, error->error));
    }
    return;
  }
  dispatch(std::get<rpc::Message>(std::move(decoded)));
}

void Server::Impl::handle_event(rpc::SplitEvent event) {
  switch (event.kind) {
    case rpc::SplitEvent::Kind::too_long:
      send_error(std::nullopt, diag::make(codes::kMessageTooLong, "The message is longer than " +
                                                                      std::to_string(config_.limits.json.max_message) +
                                                                      " bytes; it was discarded."));
      return;
    case rpc::SplitEvent::Kind::invalid_utf8:
      send_error(std::nullopt, diag::make(codes::kParseError, "Parse error: the message is not valid UTF-8."));
      return;
    case rpc::SplitEvent::Kind::line:
      handle_line(event.text);
      return;
  }
}

void Server::Impl::run(rpc::Transport& transport) {
  {
    const std::lock_guard lock{write_mutex_};
    transport_ = &transport;
  }
  rpc::LineSplitter splitter{config_.limits.json.max_message};
  bool input_open = true;
  while (input_open && !stopping_.load()) {
    std::optional<std::string> chunk = transport.read_chunk();
    if (chunk) {
      splitter.feed(*chunk);
    } else {
      splitter.finish();
      input_open = false;
    }
    while (std::optional<rpc::SplitEvent> event = splitter.next_line()) {
      if (stopping_.load()) {
        break;
      }
      handle_event(std::move(*event));
    }
  }
  queue_.close_connection(connection_);
  const std::lock_guard lock{write_mutex_};
  transport_ = nullptr;
}

void Server::Impl::stop() {
  stopping_.store(true);
  queue_.close_connection(connection_);
}

Server::Server(ServerConfig config, tools::Registry& registry, ResourceProvider& resources, CallQueue& queue,
               AuditSink& audit)
    : impl_(std::make_unique<Impl>(std::move(config), registry, resources, queue, audit)) {}

Server::~Server() = default;

void Server::set_host(SessionHost host) {
  impl_->host_ = std::move(host);
}

void Server::run(rpc::Transport& transport) {
  impl_->run(transport);
}

void Server::stop() {
  impl_->stop();
}

void Server::log(const diag::Diagnostic& diagnostic) {
  impl_->log(diagnostic);
}

std::uint64_t Server::connection() const noexcept {
  return impl_->connection_;
}

}  // namespace hefesto::mcp
