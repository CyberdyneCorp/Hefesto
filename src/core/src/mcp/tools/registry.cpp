// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The tool registry and the call path of design D8 (Q-AGENT-12, -13, -16,
// -18, -21).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/registry.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <utility>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/host_access.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/schema/validate.hpp"
#include "hefesto/mcp/server/approver.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/mcp/tools/undo_step.hpp"
#include "hefesto/ui/state.hpp"

namespace hefesto::mcp::tools {

struct Registry::Entry {
  ToolDescriptor descriptor;
  ToolFn fn;
};

namespace {

// Tcl evaluators: a tool running one of them would be a script path. Tcl's
// library `load` is not listed: the sandbox removes it, and `load` here is
// Magic's cell-loading command.
constexpr std::array<std::string_view, 9> kEvaluators = {"eval",  "uplevel", "interp", "namespace", "subst",
                                                         "apply", "after",   "source", "package"};

constexpr std::array<std::string_view, 14> kScriptToolNames = {
    "eval",    "evaluate", "exec",        "execute", "script",  "run_script", "tcl",
    "command", "commands", "run_command", "shell",   "source",  "interp",     "magic"};

bool valid_tool_name(std::string_view name) noexcept {
  constexpr std::size_t kMaxName = 64;
  if (name.empty() || name.size() > kMaxName || name.front() < 'a' || name.front() > 'z') {
    return false;
  }
  return std::all_of(name.begin(), name.end(),
                     [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

bool script_command(std::string_view word) {
  const std::string_view bare = cmd::strip_namespace(word);
  return std::find(kEvaluators.begin(), kEvaluators.end(), bare) != kEvaluators.end() ||
         cmd::refused_for_agent(bare, {});
}

bool commands_registered(const ToolDescriptor& d, const cmd::CommandRegistry& commands) {
  return std::all_of(d.commands.begin(), d.commands.end(),
                     [&](const std::string& word) { return commands.find(word) != nullptr; });
}

Json timeout_schema() {
  Json s = Json::object();
  s["type"] = "number";
  s["minimum"] = 0;
  s["maximum"] = 600;
  s["description"] =
      "Lowers the call's time limit, in seconds (30 for read and edit tools, 600 for run tools); it cannot raise it.";
  return s;
}

Json bounded_string(std::size_t max_length) {
  Json s = Json::object();
  s["type"] = "string";
  s["maxLength"] = max_length;
  return s;
}

Json location_schema() {
  Json properties = Json::object();
  properties["file"] = bounded_string(4096);
  properties["line"] = Json{{"type", "integer"}, {"minimum", 0}};
  properties["cell"] = bounded_string(1024);
  properties["x"] = Json{{"type", "integer"}};
  properties["y"] = Json{{"type", "integer"}};
  Json s = Json::object();
  s["type"] = "object";
  s["properties"] = std::move(properties);
  s["additionalProperties"] = false;
  return s;
}

Json diagnostics_schema() {
  Json properties = Json::object();
  properties["code"] = bounded_string(64);
  properties["severity"] = Json{{"type", "string"}, {"enum", Json::array({"error", "warning", "info", "debug"})}};
  properties["message"] = bounded_string(JsonLimits{}.max_string);
  properties["location"] = location_schema();
  Json item = Json::object();
  item["type"] = "object";
  item["properties"] = std::move(properties);
  item["required"] = Json::array({"code", "severity", "message"});
  item["additionalProperties"] = false;
  Json s = Json::object();
  s["type"] = "array";
  s["maxItems"] = JsonLimits{}.max_array;
  s["items"] = std::move(item);
  s["description"] = "Every diagnostic the tool's commands emitted.";
  return s;
}

// `schema` with `name` added to its properties.
Json with_property(const Json& schema, std::string_view name, Json property) {
  Json out = schema.is_object() ? schema : Json::object();
  if (!out.contains("properties")) {
    out["properties"] = Json::object();
  }
  out["properties"][std::string{name}] = std::move(property);
  return out;
}

Json input_schema_of(const ToolDescriptor& d) {
  return with_property(d.input_schema, "timeout_s", timeout_schema());
}

Json output_schema_of(const ToolDescriptor& d) {
  return with_property(d.output_schema, "diagnostics", diagnostics_schema());
}

diag::Diagnostic descriptor_error(std::string_view code, const std::string& name, const std::string& text) {
  return diag::make(code, "Tool '" + name + "' cannot be registered: " + text);
}

const char* outcome_name(const ToolResult& result, StopReason reason) {
  if (reason == StopReason::deadline) {
    return "deadline";
  }
  if (reason != StopReason::none) {
    return "cancelled";
  }
  return result.is_error ? "error" : "ok";
}

void write_audit(CallContext& context, const ToolDescriptor& d, const Json& arguments, ToolResult& result,
                 std::chrono::steady_clock::time_point start) {
  if (context.audit == nullptr) {
    return;
  }
  AuditRecord record;
  record.kind = "tool";
  record.session_id = context.session_id;
  record.client = context.client;
  record.request_id = context.request_id;
  record.tool = d.name;
  record.tool_class = std::string{class_name(d.cls)};
  record.arguments = arguments;
  record.outcome = outcome_name(result, context.stop_reason());
  for (const diag::Diagnostic& diagnostic : result.diagnostics) {
    record.codes.push_back(diagnostic.code);
  }
  record.cells_changed = result.cells_changed;
  if (!context.client_version.empty()) {
    record.extra = Json{{"clientVersion", context.client_version}};
  }
  record.duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
  if (diag::Status written = context.audit->append(record); !written.ok() && d.cls != ToolClass::read) {
    result.diagnostics.push_back(written.error());
  }
}

// The checks between validation and running (class, audit, approval);
// nullopt when the call may run.
std::optional<ToolResult> refusal(CallContext& context, const ToolDescriptor& d, const Json& arguments) {
  if (!context.grant.allows(d.cls, d.name)) {
    return ToolResult::error(diag::make(codes::kClassNotGranted, "The tool '" + d.name + "' (class " +
                                                                     std::string{class_name(d.cls)} +
                                                                     ") is not granted to this connection."));
  }
  if (d.cls == ToolClass::read) {
    return std::nullopt;
  }
  if (context.audit != nullptr && !context.audit->writable()) {
    return ToolResult::error(
        diag::make(codes::kAuditNotWritable, "The audit log cannot be written; edit and run calls are refused."));
  }
  if (context.approver == nullptr) {
    return std::nullopt;
  }
  switch (context.approver->ask(ApprovalRequest{context.client, d.name, d.cls, arguments}, kApprovalTimeout)) {
    case Decision::allow:
      return std::nullopt;
    case Decision::deny:
      return ToolResult::error(diag::make(codes::kDenied, "The user denied the call of '" + d.name + "'."));
    case Decision::timeout:
      return ToolResult::error(
          diag::make(codes::kApprovalTimeout, "The approval of '" + d.name + "' timed out (denied)."));
  }
  return std::nullopt;
}

ToolResult run_tool(CallContext& context, const ToolDescriptor& d, const ToolFn& fn, const Json& arguments) {
  const auto body = [&] { return fn(context, arguments); };
  if (d.cls == ToolClass::read) {
    ToolResult result = body();
    if (context.stopped() && context.stop_reason() == StopReason::deadline) {
      return ToolResult::error(diag::make(codes::kTimeLimit, "The call reached its time limit and was stopped."),
                               std::move(result.diagnostics));
    }
    return result;
  }
  return run_with_undo_step(context, d.name, body);
}

void lower_interrupt(CallContext& context) {
  if (context.cancel != nullptr && context.cancel->raised_interrupt() && context.editor != nullptr) {
    ui::state(*context.editor).interrupt_pending.store(false);
  }
}

}  // namespace

bool is_script_tool_name(std::string_view name) noexcept {
  return std::find(kScriptToolNames.begin(), kScriptToolNames.end(), name) != kScriptToolNames.end() ||
         name.starts_with("tcl_") || name.starts_with("eval_");
}

Deadline call_deadline(const ToolDescriptor& descriptor, const Json& arguments, const Limits& limits,
                       Clock::time_point now) {
  const std::chrono::seconds limit = descriptor.cls == ToolClass::run ? limits.run_timeout : limits.read_edit_timeout;
  std::optional<double> timeout_s;
  if (arguments.is_object() && arguments.contains("timeout_s")) {
    timeout_s = number_as_double(arguments["timeout_s"]);
  }
  return Deadline::after(now, limit, timeout_s);
}

Registry::Registry() = default;
Registry::~Registry() = default;

diag::Status Registry::add(ToolDescriptor descriptor, ToolFn fn) {
  const std::string name = descriptor.name;
  if (!valid_tool_name(name) || !fn) {
    return descriptor_error(codes::kSchemaMismatch, name, "the name must match [a-z][a-z0-9_]* (64 bytes at most)");
  }
  if (is_script_tool_name(name) ||
      std::any_of(descriptor.commands.begin(), descriptor.commands.end(), script_command)) {
    return descriptor_error(codes::kCommandRefused, name, "a tool may not evaluate scripts or run refused commands");
  }
  if (find(name) != nullptr) {
    return descriptor_error(codes::kSchemaMismatch, name, "a tool of that name is registered");
  }
  for (const Json& schema : {input_schema_of(descriptor), output_schema_of(descriptor)}) {
    if (diag::Status checked = schema::check_schema(schema); !checked.ok()) {
      return descriptor_error(codes::kSchemaMismatch, name, checked.error().text);
    }
  }
  if (!descriptor.input_schema.is_object() || descriptor.input_schema.value("type", "") != "object") {
    return descriptor_error(codes::kSchemaMismatch, name, "the input schema must be an object schema");
  }
  auto entry = std::make_unique<Entry>(Entry{std::move(descriptor), std::move(fn)});
  const auto at = std::lower_bound(entries_.begin(), entries_.end(), name,
                                   [](const std::unique_ptr<Entry>& e, const std::string& n) {
                                     return e->descriptor.name < n;
                                   });
  entries_.insert(at, std::move(entry));
  return diag::Done{};
}

const ToolDescriptor* Registry::find(std::string_view name) const {
  const auto at = std::lower_bound(entries_.begin(), entries_.end(), name,
                                   [](const std::unique_ptr<Entry>& e, std::string_view n) {
                                     return e->descriptor.name < n;
                                   });
  return at != entries_.end() && (*at)->descriptor.name == name ? &(*at)->descriptor : nullptr;
}

std::vector<const ToolDescriptor*> Registry::all() const {
  std::vector<const ToolDescriptor*> out;
  out.reserve(entries_.size());
  for (const auto& e : entries_) {
    out.push_back(&e->descriptor);
  }
  return out;
}

std::vector<const ToolDescriptor*> Registry::listed(const Grant& grant) const {
  std::vector<const ToolDescriptor*> out;
  for (const auto& e : entries_) {
    if (grant.allows(e->descriptor.cls, e->descriptor.name)) {
      out.push_back(&e->descriptor);
    }
  }
  return out;
}

std::vector<const ToolDescriptor*> Registry::listed(const cmd::CommandRegistry& commands, const Grant& grant) const {
  std::vector<const ToolDescriptor*> out = listed(grant);
  std::erase_if(out, [&](const ToolDescriptor* d) { return !commands_registered(*d, commands); });
  return out;
}

Json Registry::describe(const ToolDescriptor& d) {
  Json annotations = Json::object();
  annotations["title"] = d.title;
  annotations["readOnlyHint"] = d.cls == ToolClass::read;
  annotations["destructiveHint"] = d.annotations.destructive;
  annotations["idempotentHint"] = d.annotations.idempotent;
  annotations["openWorldHint"] = false;
  Json out = Json::object();
  out["name"] = d.name;
  out["title"] = d.title;
  out["description"] = d.description;
  out["inputSchema"] = input_schema_of(d);
  out["outputSchema"] = output_schema_of(d);
  out["annotations"] = std::move(annotations);
  return out;
}

diag::Status Registry::self_check() const {
  for (const auto& e : entries_) {
    for (const Json& schema : {input_schema_of(e->descriptor), output_schema_of(e->descriptor)}) {
      if (diag::Status checked = schema::check_schema(schema); !checked.ok()) {
        return descriptor_error(codes::kSchemaMismatch, e->descriptor.name, checked.error().text);
      }
    }
  }
  return diag::Done{};
}

diag::Outcome<ToolResult> Registry::call(std::string_view name, const Json& arguments, CallContext& context) const {
  const auto at = std::find_if(entries_.begin(), entries_.end(),
                               [&](const std::unique_ptr<Entry>& e) { return e->descriptor.name == name; });
  if (at == entries_.end() ||
      (context.dispatcher != nullptr && !commands_registered((*at)->descriptor, context.dispatcher->registry()))) {
    return diag::make(codes::kUnknownTool, "Unknown tool: " + std::string{name});
  }
  const ToolDescriptor& d = (*at)->descriptor;
  const Json args = arguments.is_null() ? Json::object() : arguments;
  if (diag::Status valid = schema::validate(input_schema_of(d), args); !valid.ok()) {
    return valid.error();
  }
  Json tool_args = args;
  tool_args.erase("timeout_s");
  const auto start = std::chrono::steady_clock::now();
  if (std::optional<ToolResult> refused = refusal(context, d, args)) {
    write_audit(context, d, args, *refused, start);
    return std::move(*refused);
  }
  if (context.deadline.at == Clock::time_point{}) {
    context.deadline = call_deadline(d, args, context.effective_limits(), context.effective_clock().now());
  }
  ToolResult result;
  try {
    result = run_tool(context, d, (*at)->fn, tool_args);
  } catch (const std::exception& e) {
    lower_interrupt(context);
    return diag::make(diag::codes::kCmdInternal, "Tool '" + d.name + "' failed internally: " + e.what());
  }
  lower_interrupt(context);
  (void)cap_result(result, context.effective_limits().max_result_text);  // Q-AGENT-23, Q-AGENT-60
  write_audit(context, d, args, result, start);
  return result;
}

}  // namespace hefesto::mcp::tools
