// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP Server sheet of the Agent menu (board
// docs/design/mockups/AgentMCP.dc.html pins 2-4; capability
// agent-mcp-server "Disabled by default, per-project opt-in", "Tool classes
// and allowlist", "Confidential projects", "Desktop approval and
// activity"; Q-AGENT-11, -12, -28, -31; design D12, D14, D19):
//   - Enable for this project; the classes read (always granted once
//     enabled), edit, run; Approve without asking (only with edit or run);
//     Scratch mode; the confidential acknowledgment (shown only for a
//     confidential project; enabling is refused without it, MCP-SAFETY-002);
//   - the data a client can read, shown while the server is being enabled;
//   - the attach command line to copy, `hefesto-cli mcp --attach --project
//     <dir>`;
//   - the connected clients with Disconnect, and the endpoint state.
// Apply saves the opt-in (McpOptInStore) and enables or disables the
// endpoint (McpEndpointPort). Turning the server off removes the project's
// opt-in record, as `hefesto-cli mcp disable` does.
//
// Toolkit-free and unit-tested (tests/unit/mcp/shell/). Owner: SHELL.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/safety/optin.hpp"
#include "hefesto/shell/mcp_ports.hpp"
#include "hefesto/shell/view_models.hpp"

namespace hefesto::shell::mcp {

/// What the sheet opens on.
struct McpSheetInputs {
  platform::Path project;     // the project folder (canonical)
  bool confidential = false;  // mcp::safety::is_confidential (project setting or PDK mark)
  bool ipad = false;          // iPad width: nothing is available
};

enum class SheetToggle : std::uint8_t { enabled, edit, run, approve_without_asking, scratch, confidential_ack };

/// One switch row of the sheet.
struct SheetRow {
  std::string label;
  bool on = false;
  bool enabled = true;  // false: drawn disabled
  std::string note;     // the muted line under the label

  friend bool operator==(const SheetRow&, const SheetRow&) = default;
};

/// One connected client row: "claude-code 1.0.42" with Disconnect.
struct SheetClientRow {
  std::string connection_id;
  std::string label;  // name and version, "(initializing)" before initialize
  std::string note;   // "scratch session" or ""

  friend bool operator==(const SheetClientRow&, const SheetClientRow&) = default;
};

struct McpSheetView {
  std::string title = "MCP Server";
  StatusChip chip;            // the status chip's state
  std::string state_line;     // endpoint_state_text, plus the socket path
  SheetRow enable;
  SheetRow read;
  SheetRow edit;
  SheetRow run;
  SheetRow approve;
  SheetRow scratch;
  std::optional<SheetRow> confidential;      // confidential projects only
  std::vector<std::string> data_categories;  // while enabling (not yet applied)
  std::string attach_line;
  std::vector<SheetClientRow> clients;
  std::string error;          // "■ MCP-SAFETY-002 …" (empty: none)
  std::string unavailable;    // the iPad-width note (empty on the desktop)
  bool can_apply = false;
  bool dirty = false;         // the draft differs from what is applied
};

/// The data a connected client can read (spec "Disabled by default,
/// per-project opt-in": enabling shows it).
[[nodiscard]] const std::vector<std::string>& mcp_data_categories();

/// `hefesto-cli mcp --attach --project <dir>`, the folder single-quoted for a
/// POSIX shell when it holds anything but [A-Za-z0-9_./-].
[[nodiscard]] std::string attach_command_line(const platform::Path& project);

class McpSheetModel {
 public:
  McpSheetModel(McpEndpointPort& endpoint, McpOptInStore& store);

  /// Opens on the saved opt-in of `inputs.project` (a malformed record shows
  /// its warning) and the endpoint's scratch setting.
  void open(const McpSheetInputs& inputs);
  void set(SheetToggle toggle, bool on);

  [[nodiscard]] McpSheetView view() const;
  [[nodiscard]] const hefesto::mcp::safety::OptIn& draft() const noexcept { return draft_; }

  /// Saves and applies the draft; the error is also shown in the view.
  diag::Status apply();
  /// Disconnects the client of row `index` (view().clients).
  void disconnect(std::size_t index);

 private:
  [[nodiscard]] bool blocked_by_confidential() const;
  [[nodiscard]] SheetRow class_row(std::string_view label, hefesto::mcp::tools::ToolClass cls) const;
  [[nodiscard]] SheetRow approve_row() const;
  void fill_rows(McpSheetView& v) const;
  void fill_clients(McpSheetView& v, const McpEndpointSnapshot& s) const;

  McpEndpointPort& endpoint_;
  McpOptInStore& store_;
  McpSheetInputs inputs_;
  hefesto::mcp::safety::OptIn draft_;
  hefesto::mcp::safety::OptIn applied_;
  bool scratch_ = false;
  bool applied_scratch_ = false;
  std::optional<diag::Diagnostic> error_;
};

}  // namespace hefesto::shell::mcp
