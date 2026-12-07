// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "hefesto/shell/mcp_endpoint_adapter.hpp"

#include <charconv>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/lock.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::shell::mcp {

std::optional<std::uint64_t> connection_number(std::string_view connection_id) noexcept {
  std::uint64_t n = 0;
  const char* end = connection_id.data() + connection_id.size();
  const auto [ptr, ec] = std::from_chars(connection_id.data(), end, n);
  if (connection_id.empty() || ec != std::errc{} || ptr != end) {
    return std::nullopt;
  }
  return n;
}

// ---- EndpointPortAdapter -----------------------------------------------------

EndpointPortAdapter::EndpointPortAdapter(McpEndpoint& endpoint, OptionsFactory options)
    : endpoint_(endpoint), options_(std::move(options)) {}

diag::Status EndpointPortAdapter::enable(const McpEnableOptions& options) {
  // The opt-in itself is read again from the settings the factory gives:
  // the sheet saved it through McpOptInStore before enabling.
  McpEndpointOptions start = options_ ? options_() : McpEndpointOptions{};
  start.project = options.project;
  start.scratch = options.scratch;
  auto status = endpoint_.enable(std::move(start));
  scratch_ = status.ok() && options.scratch;
  return status;
}

void EndpointPortAdapter::disable() {
  endpoint_.disable();
  scratch_ = false;
}

McpEndpointSnapshot EndpointPortAdapter::snapshot() const {
  const McpEndpointState state = endpoint_.state();
  McpEndpointSnapshot out;
  out.enabled = state.enabled;
  out.socket_path = state.enabled ? state.socket.string() : std::string{};
  std::size_t pending = 0;
  for (const McpClientState& c : state.clients) {
    out.clients.push_back(McpClient{std::to_string(c.connection), c.client, {}, scratch_});
    pending += c.pending;
  }
  out.waiting_calls = pending > 0 ? pending - 1 : 0;  // queued behind the running call
  return out;
}

void EndpointPortAdapter::disconnect(std::string_view connection_id) {
  if (const auto n = connection_number(connection_id)) {
    endpoint_.disconnect(*n);
  }
}

// ---- ScratchPortAdapter ------------------------------------------------------

ScratchPortAdapter::ScratchPortAdapter(McpEndpoint& endpoint, editor::EditorState& user, std::uint64_t connection,
                                       std::string client)
    : endpoint_(endpoint), user_(user), connection_(connection), client_(std::move(client)) {}

std::vector<ScratchCell> ScratchPortAdapter::changed_cells() const {
  std::vector<ScratchCell> out;
  const editor::EditorState* scratch = endpoint_.scratch_state(connection_);
  if (scratch == nullptr) {
    return out;
  }
  const db::DatabaseLock::Shared reading{user_.database_lock};
  for (const std::string& name : endpoint_.scratch_changed(connection_)) {
    ScratchCell cell{name, ScratchChange::created, {}, std::nullopt};
    if (const db::CellDef* def = scratch->cells.find(name)) {
      cell.scratch_bbox = def->bbox();
    }
    if (const db::CellDef* mine = user_.cells.find(name)) {
      cell.change = ScratchChange::modified;
      cell.layout_bbox = mine->bbox();
    }
    out.push_back(std::move(cell));
  }
  return out;
}

diag::Outcome<ScratchApplied> ScratchPortAdapter::apply(const std::vector<std::string>& cells) {
  auto applied = endpoint_.apply_scratch(connection_, cells);
  if (!applied.ok()) {
    return applied.error();
  }
  ScratchApplied out{std::move(applied).value(), {}};
  if (!out.cells.empty() && user_.undo.step_count() > 0) {
    out.undo_step = user_.undo.step_label(user_.undo.step_count() - 1);
  }
  return out;
}

void ScratchPortAdapter::discard() {
  static_cast<void>(endpoint_.discard_scratch(connection_));
}

}  // namespace hefesto::shell::mcp
