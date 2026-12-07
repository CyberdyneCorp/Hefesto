// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A headless "desktop" session for the ENDPOINT and SCRATCH tests
// (m11-agent-mcp-server tasks 11.2, 11.3, 12.1, 14.6): every command
// registered, an in-memory file system with the working directory /work,
// the small MCP test technology (10 nm internal unit) and one layout window,
// as the desktop builds its session but without a window or GPU. The
// endpoint tests drive it with a fake UI loop (a thread that calls
// McpEndpoint::drain_one() between "user commands") and a fake approver
// whose 120 s timeout follows a fake clock.
// Owner: ENDPOINT (openspec/changes/m11-agent-mcp-server design D3).

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/tools/read/region.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/script/project.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"
#include "parity/mcp_fixture.hpp"

namespace hefesto::mcp::test {

class DeskSession {
 public:
  explicit DeskSession(bool magic_compat = true) {
    project_.compat.magic_compat = magic_compat;
    REQUIRE(cmd::register_all_commands(registry_));
    dispatcher_ = std::make_unique<cmd::Dispatcher>(registry_, services_.view(), project_, script_);
    dispatcher_->set_editor(&editor_);
    dispatcher_->set_typed_abbreviations(false);
    REQUIRE(services_.files().create_directories("/work").ok());
    REQUIRE(services_.files().create_directories("/t").ok());
    prepare(editor_);
    REQUIRE(services_.files().write_atomic("/t/mcp.tech", kTechText).ok());
    ok("tech load /t/mcp.tech -noprompt");
    REQUIRE(editor_.windows.open_frame(nullptr).ok());
  }
  ~DeskSession() { script::close_project_interpreter(editor_); }
  DeskSession(const DeskSession&) = delete;
  DeskSession& operator=(const DeskSession&) = delete;

  /// The host mechanisms of an editor state of this session.
  void prepare(editor::EditorState& editor) {
    editor.cell_session.host = cell::make_memory_file_host(services_.files(), "/work");
  }

  /// A `;`-separated line typed by the user (origin cli); the last result.
  cmd::CommandResult run(std::string_view line) { return run_in(*dispatcher_, line); }
  void ok(std::string_view line) {
    INFO(line);
    REQUIRE(run(line).ok());
  }

  static cmd::CommandResult run_in(cmd::Dispatcher& dispatcher, std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : ui::run_command_line(dispatcher, line, cmd::Origin::cli)) {
      for (const auto& d : r.diagnostics) {
        UNSCOPED_INFO(d.code << ": " << d.text);
      }
      if (!r.ok()) {
        return std::move(r);
      }
      last = std::move(r);
    }
    return last;
  }

  /// Every cell's paint and labels as text (parity/mcp_fixture.hpp's form).
  static std::string layout(editor::EditorState& editor) {
    std::map<std::string, std::string> cells;
    editor.cells.for_each([&](db::CellDef& def) {
      if (def.flags().internal || def.name() == "(UNNAMED)") {
        return;
      }
      cells[def.name()] = cell_text(def, *editor.technology);
    });
    std::string out;
    for (const auto& [name, text] : cells) {
      out += "cell " + name + '\n' + text;
    }
    return out;
  }
  [[nodiscard]] std::string layout() { return layout(editor_); }

  static std::string cell_text(const db::CellDef& def, const tech::Technology& tech) {
    std::string text;
    read::RegionQuery q;
    q.region = {-db::kInfinity, -db::kInfinity, db::kInfinity, db::kInfinity};
    for (const read::RegionItem& item : read::query(def, tech, q)) {
      text += item.kind + ' ' + item.name + ' ' + std::to_string(item.rect.x0) + ' ' + std::to_string(item.rect.y0) +
              ' ' + std::to_string(item.rect.x1) + ' ' + std::to_string(item.rect.y1) + '\n';
    }
    for (const db::Label& l : def.labels()) {
      text += "label " + l.text + '\n';
    }
    return text;
  }

  cmd::Dispatcher& dispatcher() { return *dispatcher_; }
  cmd::CommandRegistry& commands() { return registry_; }
  editor::EditorState& editor() { return editor_; }
  platform::FileSystem& files() { return services_.files(); }
  [[nodiscard]] platform::PlatformServices services() { return services_.view(); }
  settings::ProjectSettings& project() { return project_; }

 private:
  platform::PortableServices services_{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project_;
  cmd::ScriptSession script_{project_};
  cmd::CommandRegistry registry_;
  editor::EditorState editor_;
  std::unique_ptr<cmd::Dispatcher> dispatcher_;
};

}  // namespace hefesto::mcp::test
