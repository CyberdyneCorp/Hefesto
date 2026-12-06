// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP Server sheet (mcp_sheet_model.hpp). Owner: SHELL.

#include "hefesto/shell/mcp_sheet_model.hpp"

#include <algorithm>
#include <utility>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/shell/mcp_agent_menu.hpp"

namespace hefesto::shell::mcp {

namespace {

using hefesto::mcp::tools::ToolClass;

bool shell_safe(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
         c == '/' || c == '-';
}

std::string shell_quote(const std::string& word) {
  if (!word.empty() && std::all_of(word.begin(), word.end(), shell_safe)) {
    return word;
  }
  std::string out = "'";
  for (const char c : word) {
    out += c == '\'' ? std::string{"'\\''"} : std::string(1, c);
  }
  return out + "'";
}

std::string error_line(const diag::Diagnostic& d) {
  return diagnostic_line(StatusKind::error, d.code + " " + d.text);
}

void set_class(hefesto::mcp::safety::OptIn& optin, ToolClass cls, bool on) {
  if (on) {
    optin.classes.insert(cls);
  } else {
    optin.classes.erase(cls);
  }
}

}  // namespace

const std::vector<std::string>& mcp_data_categories() {
  static const std::vector<std::string> categories{
      "the technology and the PDK's rules",
      "every cell of the project",
      "DRC, extraction, LVS and simulation results",
  };
  return categories;
}

std::string attach_command_line(const platform::Path& project) {
  return "hefesto-cli mcp --attach --project " + shell_quote(project.generic_string());
}

McpSheetModel::McpSheetModel(McpEndpointPort& endpoint, McpOptInStore& store) : endpoint_(endpoint), store_(store) {}

void McpSheetModel::open(const McpSheetInputs& inputs) {
  inputs_ = inputs;
  const hefesto::mcp::safety::LoadedOptIn loaded = store_.load(inputs.project);
  draft_ = loaded.optin;
  applied_ = loaded.optin;
  scratch_ = applied_scratch_;
  error_ = loaded.warning;
}

void McpSheetModel::set(SheetToggle toggle, bool on) {
  error_.reset();  // the last Apply's error is stale once the draft changes
  switch (toggle) {
    case SheetToggle::enabled:
      draft_.enabled = on;
      draft_.classes.insert(ToolClass::read);  // enabling grants read (Q-AGENT-12)
      break;
    case SheetToggle::edit:
      set_class(draft_, ToolClass::edit, on);
      break;
    case SheetToggle::run:
      set_class(draft_, ToolClass::run, on);
      break;
    case SheetToggle::approve_without_asking:
      draft_.approve_without_asking = on;
      break;
    case SheetToggle::scratch:
      scratch_ = on;
      break;
    case SheetToggle::confidential_ack:
      draft_.confidential_ack = on;
      break;
  }
  if (!draft_.classes.contains(ToolClass::edit) && !draft_.classes.contains(ToolClass::run)) {
    draft_.approve_without_asking = false;  // nothing would ask
  }
}

bool McpSheetModel::blocked_by_confidential() const {
  return draft_.enabled && inputs_.confidential && !draft_.confidential_ack;
}

SheetRow McpSheetModel::class_row(std::string_view label, ToolClass cls) const {
  SheetRow row;
  row.label = std::string{label};
  row.on = draft_.enabled && draft_.classes.contains(cls);
  row.enabled = draft_.enabled && !inputs_.ipad;
  return row;
}

SheetRow McpSheetModel::approve_row() const {
  SheetRow row;
  row.label = "Approve without asking";
  row.on = draft_.enabled && draft_.approve_without_asking;
  const bool changes = draft_.classes.contains(ToolClass::edit) || draft_.classes.contains(ToolClass::run);
  row.enabled = draft_.enabled && changes && !inputs_.ipad;
  row.note = "Edit and run calls run without the approval card; each still appears in MCP Activity.";
  return row;
}

void McpSheetModel::fill_clients(McpSheetView& v, const McpEndpointSnapshot& s) const {
  for (const McpClient& c : s.clients) {
    SheetClientRow row;
    row.connection_id = c.connection_id;
    row.label = c.name.empty() ? std::string{"(initializing)"} : c.name;
    if (!c.version.empty()) {
      row.label += " " + c.version;
    }
    row.note = c.scratch ? "scratch session" : "";
    v.clients.push_back(std::move(row));
  }
}

void McpSheetModel::fill_rows(McpSheetView& v) const {
  v.enable = SheetRow{"Enable for this project", draft_.enabled, !inputs_.ipad,
                      "Off by default; the setting is yours, never read from the project."};
  v.read = class_row("Read", ToolClass::read);
  v.read.enabled = false;  // always granted once enabled
  v.read.note = "Always granted: cells, technology, DRC results.";
  v.edit = class_row("Edit", ToolClass::edit);
  v.edit.note = "Paint, erase, labels, instances, saves; each call is one undo step.";
  v.run = class_row("Run", ToolClass::run);
  v.run.note = "DRC, extraction, LVS, simulation, routing, images.";
  v.approve = approve_row();
  v.scratch = SheetRow{"Scratch mode", draft_.enabled && scratch_, draft_.enabled && !inputs_.ipad,
                       "Agents edit copies; you review and Apply or Discard."};
  if (inputs_.confidential) {
    v.confidential = SheetRow{"I understand this project is confidential", draft_.confidential_ack,
                              draft_.enabled && !inputs_.ipad,
                              "The connected client and the model behind it will read its cells and rules."};
  }
}

McpSheetView McpSheetModel::view() const {
  const McpEndpointSnapshot s = endpoint_.snapshot();
  McpSheetView v;
  v.chip = mcp_status_chip(s, 0);
  v.state_line = endpoint_state_text(s) + (s.enabled ? " · " + s.socket_path : std::string{});
  fill_rows(v);
  if (draft_.enabled && !applied_.enabled) {
    v.data_categories = mcp_data_categories();
  }
  v.attach_line = attach_command_line(inputs_.project);
  fill_clients(v, s);
  if (blocked_by_confidential()) {
    v.error = diagnostic_line(StatusKind::error, std::string{hefesto::mcp::codes::kConfidential} +
                                                     " Confirm the confidential acknowledgment to enable the server.");
  } else if (error_) {
    v.error = error_line(*error_);
  }
  v.unavailable = inputs_.ipad ? std::string{mcp_unavailable_text()} : std::string{};
  v.dirty = !(draft_ == applied_) || scratch_ != applied_scratch_;
  v.can_apply = !inputs_.ipad && !blocked_by_confidential() && (v.dirty || (draft_.enabled && !s.enabled));
  return v;
}

diag::Status McpSheetModel::apply() {
  error_.reset();
  if (blocked_by_confidential()) {
    error_ = diag::make(hefesto::mcp::codes::kConfidential,
                        "The project is confidential; confirm the acknowledgment before enabling the MCP server.");
    return *error_;
  }
  const std::optional<hefesto::mcp::safety::OptIn> record =
      draft_.enabled ? std::optional{draft_} : std::optional<hefesto::mcp::safety::OptIn>{};
  if (diag::Status saved = store_.save(inputs_.project, record); !saved.ok()) {
    error_ = saved.error();
    return saved;
  }
  applied_ = draft_;
  applied_scratch_ = scratch_;
  if (!draft_.enabled) {
    endpoint_.disable();
    return diag::Done{};
  }
  diag::Status started = endpoint_.enable(McpEnableOptions{inputs_.project, draft_, scratch_});
  if (!started.ok()) {
    error_ = started.error();
  }
  return started;
}

void McpSheetModel::disconnect(std::size_t index) {
  const McpEndpointSnapshot s = endpoint_.snapshot();
  if (index < s.clients.size()) {
    endpoint_.disconnect(s.clients[index].connection_id);
  }
}

}  // namespace hefesto::shell::mcp
