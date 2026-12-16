// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M11 MCP server in the main window (openspec/changes/m11-agent-mcp-server
// tasks 17.2-17.4, round 3; design D7, D14, D19): constructs the desktop
// endpoint with its wiring (mcp_window_wiring.hpp) and screens
// (mcp_screens.hpp) for the session's project (the working directory, the
// desktop's project folder), adds the approval card and the highlight over
// the canvas, gives the Agent menu its actions, drains agent calls between
// user commands (drain_mcp, once per frame from on_frame) and feeds the
// status chip (mcp_chip, from status_text). While an approval card waits,
// frames are pumped with the layout's input blocked, as for a running
// script's Interrupt card: the card's buttons work, no other command
// starts inside the agent's call.
//
// Owner: SHELL (openspec/changes/m11-agent-mcp-server/design.md D3).

#include <atomic>
#include <filesystem>
#include <memory>
#include <system_error>
#include <utility>

#include "hefesto/platform/session_log.hpp"
#include "hefesto/shell/canvas_overlay.hpp"
#include "hefesto/shell/gui_script.hpp"
#include "main_window.hpp"

namespace hefesto::shell {

namespace {

platform::Path project_folder() {
  std::error_code ec;
  platform::Path folder = std::filesystem::current_path(ec);
  platform::Path canonical = std::filesystem::canonical(folder, ec);
  return ec ? folder : canonical;
}

}  // namespace

void MainWindow::build_mcp() {
  mcp_alive_ = std::make_shared<std::atomic<bool>>(true);
  mcp::McpWiringHost host;
  host.session.dispatcher = &ctx_.core.dispatcher();
  host.session.editor = &ctx_.core.editor();
  host.session.commands = &ctx_.core.registry();
  host.session.services.emplace(ctx_.core.services());
  host.session.project = ctx_.core.project();
  host.project = project_folder();
  host.preferences = platform::default_storage_dir() / "preferences.json";
  host.pump = [this] {
    const ScriptInputBlock no_input;  // only the card takes clicks while the agent's call waits
    if (mcp_screens_) mcp_screens_->sync_card();
    refresh_status();
    ui::pump_frame();
  };
  host.wake = [this, alive = mcp_alive_] {
    ui::post_task([this, alive] {
      if (alive->load()) window_.request_redraw();
    });
  };
  host.units_per_micron = [this] { return mcp::internal_units_per_micron(canvas_->unit_scale()); };
  host.open_sheet = [this] {
    if (mcp_screens_) mcp_screens_->open_sheet();
  };
  host.toggle_activity = [this] {
    if (mcp_screens_) mcp_screens_->toggle_activity();
  };
  mcp_wiring_ = std::make_unique<mcp::McpWindowWiring>(std::move(host));
  mcp_screens_ = std::make_unique<mcp::McpScreens>(ctx_, *mcp_wiring_, [this](float w, float h) {
    std::optional<mcp::CanvasView> view;
    const view::LayoutWindow* win = ctx_.editor().windows.current();
    if (win == nullptr) return view;
    view.emplace();
    view->pixel_ratio = static_cast<double>(window_.scale());
    view->camera.set_viewport(static_cast<int>(w * window_.scale()), static_cast<int>(h * window_.scale()));
    camera_from_mapping(win->mapping(), view->camera);
    return view;
  });
  canvas_->add_overlay(mcp_screens_->highlight_widget());
  canvas_->add_overlay(mcp_screens_->card_widget());
}

void MainWindow::teardown_mcp() {
  if (mcp_alive_) mcp_alive_->store(false);
  mcp_screens_.reset();
  mcp_wiring_.reset();  // closes the connections and removes the socket and descriptor
}

void MainWindow::drain_mcp() {
  if (!mcp_wiring_) return;
  (void)mcp_wiring_->drain(in_command_ || ScriptInputBlock::active());  // design D7: between user commands
  const mcp::McpScreens::Synced synced = mcp_screens_->sync();
  if (synced.status_changed) refresh_status();
  if (synced.animate) window_.request_redraw();
}

std::optional<StatusChip> MainWindow::mcp_chip() const {
  if (!mcp_wiring_) return std::nullopt;
  return mcp_wiring_->status_chip();
}

}  // namespace hefesto::shell
