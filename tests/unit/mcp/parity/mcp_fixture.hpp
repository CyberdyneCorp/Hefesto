// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Test session of the MCP tool tests (read/, edit/, run/, resources/,
// parity/): every command registered, an in-memory file system with the
// working directory /work, a small technology (10 nm internal unit, metal1
// width and spacing 0.14 µm, metal2 width 0.2 µm), one layout window, the
// built-in tools, and a project Tcl interpreter for the equivalent scripts
// (Q-AGENT-16). One session per magic-compat setting (design D5).
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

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
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/tools/builtin.hpp"
#include "hefesto/mcp/tools/call_context.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/mcp/tools/read/region.hpp"
#include "hefesto/mcp/tools/tool_result.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/script/binding/bind.hpp"
#include "hefesto/script/project.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace hefesto::mcp::test {

/// The test technology: 1 lambda = 1 internal unit = 10 nm (scalefactor 1).
inline constexpr std::string_view kTechText = R"tech(tech
    format 35
    mcptest
end

planes
    active,a
    metal1,m1
    metal2,m2
end

types
    active  polysilicon,poly
    metal1  metal1,m1
    metal2  metal2,m2
end

contact
end

styles
    styletype mos
    poly 1
end

compose
end

connect
    metal1 metal1
end

cifoutput
style test
    scalefactor 1
    layer M1 metal1
    layer M2 metal2
end

cifinput
end

drc
    width m1 14 "Metal1 width < 0.14um (m1.1)"
    spacing m1 m1 14 touching_ok "Metal1 spacing < 0.14um (m1.2)"
    width m2 20 "Metal2 width < 0.2um (m2.1)"
end

extract
end
)tech";

class McpSession {
 public:
  explicit McpSession(bool magic_compat = true) {
    project_.compat.magic_compat = magic_compat;
    REQUIRE(cmd::register_all_commands(registry_));
    dispatcher_ = std::make_unique<cmd::Dispatcher>(registry_, services_.view(), project_, script_);
    dispatcher_->set_editor(&editor_);
    dispatcher_->set_typed_abbreviations(false);
    REQUIRE(services_.files().create_directories("/work").ok());
    REQUIRE(services_.files().create_directories("/t").ok());
    editor_.cell_session.host = cell::make_memory_file_host(services_.files(), "/work");
    REQUIRE(services_.files().write_atomic("/t/mcp.tech", kTechText).ok());
    ok("tech load /t/mcp.tech -noprompt");
    REQUIRE(editor_.windows.open_frame(nullptr).ok());
    tools::register_builtin_tools(tools_);
  }
  ~McpSession() { script::close_project_interpreter(editor_); }
  McpSession(const McpSession&) = delete;
  McpSession& operator=(const McpSession&) = delete;

  /// Runs a `;`-separated command line (origin script); the last result.
  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : ui::run_command_line(*dispatcher_, line, cmd::Origin::script)) {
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
  void ok(std::string_view line) {
    INFO(line);
    REQUIRE(run(line).ok());
  }

  /// The Tcl result of `text` evaluated in the project interpreter.
  std::string script(std::string_view text) {
    if (editor_.script.interp == nullptr) {
      script::Interpreter& opened = script::open_project_interpreter(editor_, {});
      (void)script::bind_registry(opened, registry_, *dispatcher_);
    }
    const cmd::CommandResult r = editor_.script.interp->evaluate(text);
    INFO(text);
    REQUIRE(r.ok());
    return r.value.to_string();
  }

  tools::CallContext context(tools::Grant grant = tools::Grant::all()) {
    tools::CallContext ctx;
    ctx.dispatcher = dispatcher_.get();
    ctx.editor = &editor_;
    ctx.grant = std::move(grant);
    ctx.files = &services_.files();
    ctx.client = "test";
    return ctx;
  }

  /// tools/call of `name` with `arguments` (JSON text).
  diag::Outcome<tools::ToolResult> call(std::string_view name, std::string_view arguments = "{}",
                                        tools::Grant grant = tools::Grant::all()) {
    tools::CallContext ctx = context(std::move(grant));
    auto args = parse_json(arguments);
    REQUIRE(args.ok());
    return tools_.call(name, args.value(), ctx);
  }
  /// call() that must succeed with isError false.
  tools::ToolResult ok_call(std::string_view name, std::string_view arguments = "{}") {
    auto r = call(name, arguments);
    INFO(name << " " << arguments);
    if (!r.ok()) {
      UNSCOPED_INFO(r.error().code << ": " << r.error().text);
    }
    REQUIRE(r.ok());
    for (const auto& d : r.value().diagnostics) {
      UNSCOPED_INFO(d.code << ": " << d.text);
    }
    REQUIRE_FALSE(r.value().is_error);
    return std::move(r.value());
  }

  /// A new empty cell `name` loaded for editing in the window.
  void edit_new(const std::string& name) { ok("cellname create " + name + "; load " + name); }

  /// Every cell's paint, labels and instances as text (the layout
  /// comparison of the parity tests; timestamps and file state left out).
  std::string layout() {
    std::map<std::string, std::string> cells;
    editor_.cells.for_each([&](db::CellDef& def) {
      if (def.flags().internal || def.name() == "(UNNAMED)") {
        return;
      }
      std::string text;
      read::RegionQuery q;
      q.region = {-db::kInfinity, -db::kInfinity, db::kInfinity, db::kInfinity};
      for (const read::RegionItem& item : read::query(def, *editor_.technology, q)) {
        text += item.kind + ' ' + item.name + ' ' + std::to_string(item.rect.x0) + ' ' + std::to_string(item.rect.y0) +
                ' ' + std::to_string(item.rect.x1) + ' ' + std::to_string(item.rect.y1) + '\n';
      }
      for (const db::Label& l : def.labels()) {
        text += "label " + l.text + " j" + std::to_string(l.justification) + " f" + std::to_string(l.font) + " p" +
                std::to_string(l.port_index) + " d" + std::to_string(l.port_directions) + '\n';
      }
      cells[def.name()] = text;
    });
    std::string out;
    for (const auto& [name, text] : cells) {
      out += "cell " + name + '\n' + text;
    }
    return out;
  }

  cmd::Dispatcher& dispatcher() { return *dispatcher_; }
  cmd::CommandRegistry& commands() { return registry_; }
  editor::EditorState& editor() { return editor_; }
  tools::Registry& tools() { return tools_; }
  platform::FileSystem& files() { return services_.files(); }

 private:
  platform::PortableServices services_{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project_;
  cmd::ScriptSession script_{project_};
  cmd::CommandRegistry registry_;
  editor::EditorState editor_;
  std::unique_ptr<cmd::Dispatcher> dispatcher_;
  tools::Registry tools_;
};

/// The first text block of `r`.
inline std::string text_of(const tools::ToolResult& r) {
  REQUIRE_FALSE(r.content.empty());
  REQUIRE(r.content.front().kind == tools::Content::Kind::text);
  return r.content.front().text;
}

/// Whether `r` lists a diagnostic with `code`.
inline bool has_code(const tools::ToolResult& r, std::string_view code) {
  for (const auto& d : r.diagnostics) {
    if (d.code == code) {
      return true;
    }
  }
  return false;
}

}  // namespace hefesto::mcp::test
