// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Test session of the bridge, cmd, io and snapshot tests: every command
// registered (with `import` and `export`), an in-memory file system with
// the working directory /work, a small technology (metal1, metal2), one
// layout window, a bridge::Session attached on the test thread and a format
// registry attached to the editor. Plugins are in-process fakes: bridge
// tests register CommandDescs with a PluginInvoke lambda, ABI tests go
// through hand-built hf_* structs. One session per magic-compat setting.
// Owner: CMD (openspec/changes/m13-plugins design D3).

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command_log.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/plugin/bridge/handler.hpp"
#include "hefesto/plugin/bridge/session.hpp"
#include "hefesto/plugin/cmd/io_commands.hpp"
#include "hefesto/plugin/io/format_registry.hpp"
#include "hefesto/script/binding/bind.hpp"
#include "hefesto/script/project.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace hefesto::plugin::test {

inline constexpr std::string_view kTechText = R"tech(tech
    format 35
    plugintest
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
end

cifoutput
end

cifinput
end

drc
end

extract
end
)tech";

class PluginSession {
 public:
  explicit PluginSession(bool magic_compat = true) {
    project_.compat.magic_compat = magic_compat;
    (void)hefesto::cmd::register_all_commands(registry_);
    REQUIRE(registry_.find("import") != nullptr);
    REQUIRE(registry_.find("export") != nullptr);
    dispatcher_ = std::make_unique<hefesto::cmd::Dispatcher>(registry_, services_.view(), project_, script_);
    dispatcher_->set_editor(&editor_);
    dispatcher_->set_typed_abbreviations(false);
    dispatcher_->add_observer(log_);
    REQUIRE(services_.files().create_directories("/work").ok());
    REQUIRE(services_.files().create_directories("/t").ok());
    editor_.cell_session.host = cell::make_memory_file_host(services_.files(), "/work");
    REQUIRE(services_.files().write_atomic("/t/plugin.tech", kTechText).ok());
    ok("tech load /t/plugin.tech -noprompt");
    REQUIRE(editor_.windows.open_frame(nullptr).ok());
    session_.attach(*dispatcher_);
    io_.formats = &formats_;
    io_.session = &session_;
    io_cmd::attach(editor_, &io_);
  }
  ~PluginSession() {
    io_cmd::attach(editor_, nullptr);
    script::close_project_interpreter(editor_);
  }
  PluginSession(const PluginSession&) = delete;
  PluginSession& operator=(const PluginSession&) = delete;

  /// Runs a `;`-separated command line; the first failing or the last result.
  hefesto::cmd::CommandResult run(std::string_view line, hefesto::cmd::Origin origin = hefesto::cmd::Origin::script) {
    hefesto::cmd::CommandResult last = hefesto::cmd::CommandResult::success();
    for (auto& r : ui::run_command_line(*dispatcher_, line, origin)) {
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

  /// The Tcl result of `text` in the project interpreter (bound after the
  /// plugin commands were registered); nullopt when it raised an error.
  std::optional<std::string> script(std::string_view text) {
    if (editor_.script.interp == nullptr) {
      script::Interpreter& opened = script::open_project_interpreter(editor_, {});
      (void)script::bind_registry(opened, registry_, *dispatcher_);
    }
    const hefesto::cmd::CommandResult r = editor_.script.interp->evaluate(text);
    if (!r.ok()) {
      return std::nullopt;
    }
    return r.value.to_string();
  }

  /// A new empty cell `name` loaded for editing.
  void edit_new(const std::string& name) { ok("cellname create " + name + "; load " + name); }

  /// Registers a plugin command.
  void add(bridge::CommandDesc desc, bridge::PluginInvoke invoke) {
    REQUIRE_FALSE(bridge::register_plugin_command(registry_, session_, std::move(desc), std::move(invoke)).has_value());
  }

  /// The metal1 tiles of `cell` as "x0 y0 x1 y1;" text.
  std::string paint(std::string_view cell, std::string_view layer = "metal1");

  hefesto::cmd::Dispatcher& dispatcher() { return *dispatcher_; }
  hefesto::cmd::CommandRegistry& commands() { return registry_; }
  hefesto::cmd::CommandLog& log() { return log_; }
  editor::EditorState& editor() { return editor_; }
  platform::FileSystem& files() { return services_.files(); }
  bridge::Session& session() { return session_; }
  io::FormatRegistry& formats() { return formats_; }
  io_cmd::IoServices& io() { return io_; }

 private:
  platform::PortableServices services_{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project_;
  hefesto::cmd::ScriptSession script_{project_};
  hefesto::cmd::CommandRegistry registry_;
  hefesto::cmd::CommandLog log_;
  editor::EditorState editor_;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher_;
  bridge::Session session_;
  io::FormatRegistry formats_;
  io_cmd::IoServices io_;
};

/// Whether `r` carries a diagnostic with `code`.
inline bool has_code(const hefesto::cmd::CommandResult& r, std::string_view code) {
  for (const auto& d : r.diagnostics) {
    if (d.code == code) {
      return true;
    }
  }
  return false;
}

/// A reply of a plugin call.
inline bridge::PluginReply reply_ok(hefesto::cmd::Value value = {}) {
  bridge::PluginReply r;
  r.ok = true;
  r.value = std::move(value);
  return r;
}
inline bridge::PluginReply reply_error(std::int32_t status) {
  bridge::PluginReply r;
  r.ok = false;
  r.status = status;
  return r;
}

}  // namespace hefesto::plugin::test

#include "hefesto/db/cell.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/tech/technology.hpp"

inline std::string hefesto::plugin::test::PluginSession::paint(std::string_view cell, std::string_view layer) {
  const db::CellDef* def = editor_.cells.find(cell);
  REQUIRE(def != nullptr);
  const auto type = editor_.technology->find_type(layer);
  REQUIRE(type.ok());
  const auto plane = editor_.technology->home_plane(*type.id);
  REQUIRE(plane);
  std::string out;
  def->plane(*plane).enumerate(db::Rect{-db::kInfinity, -db::kInfinity, db::kInfinity, db::kInfinity},
                               tech::TypeMask::of(*type.id), [&](const db::TileView& t) {
                                 out += std::to_string(t.area.x0) + ' ' + std::to_string(t.area.y0) + ' ' +
                                        std::to_string(t.area.x1) + ' ' + std::to_string(t.area.y1) + ';';
                                 return true;
                               });
  return out;
}
