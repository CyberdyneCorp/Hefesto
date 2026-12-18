// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the script plugin API (capability plugin-api,
// Requirement "Script plugins"; capability plugin-security-and-platforms,
// Requirements "Script plugin sandbox", "Script plugin memory accounting",
// "Plugin input limits"; m13-plugins design D14, D19, task 13.4).
//
// Each input is the entry script of a script plugin (prefix `fz`, granted
// layout.read and layout.write, declaring commands, importers and
// exporters) loaded into a session with a small technology and an edit
// cell. Its init may call any `hefesto::plugin::*` command with any words:
// registrations with malformed specs, snapshot queries with forged
// handles, streams, diagnostics, run_command lines. When it registers a
// command `fz::go`, that command runs once through the dispatcher, then
// the plugin is shut down. The plugin's limits are small (1 s per
// callback, 16 MiB of Tcl memory) so loops and allocations end.
//
// Besides crashes, hangs, leaks and memory errors, the filesystem layer's
// audit checks that no path outside the plugin's own (non-existent)
// install folder ever reaches the host filesystem: a script plugin granted
// no file permission touches no host file.
//
// Owner: SCRIPT (openspec/changes/m13-plugins design D3).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/app/settings_stack.hpp"
#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/bridge/session.hpp"
#include "hefesto/plugin/cmd/io_commands.hpp"
#include "hefesto/plugin/io/format_registry.hpp"
#include "hefesto/plugin/manifest/manifest.hpp"
#include "hefesto/plugin/registry/discovery.hpp"
#include "hefesto/script/tcl/sandbox.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"
#include "hefesto/plugin/script/script_plugin.hpp"

namespace {

namespace plugin = hefesto::plugin;

constexpr std::string_view kPluginDir = "/nonexistent-hefesto-fuzz/plugins/org.fuzz.script/1.0.0";

constexpr std::string_view kManifest = R"json({
  "schema": 1, "id": "org.fuzz.script", "name": "Fuzz", "version": "1.0.0", "prefix": "fz",
  "kind": "script", "api": {"major": 1, "minorMin": 0}, "entry": "main.tcl",
  "provides": ["command", "importer", "exporter"], "permissions": ["layout.read", "layout.write"],
  "license": "Apache-2.0"})json";

constexpr std::string_view kTech = R"tech(tech
    format 35
    fuzztest
end
planes
    metal1,m1
end
types
    metal1  metal1,m1
end
contact
end
styles
    styletype mos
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

void audit(const hefesto::script::FilesystemAccess& access) {
  if (access.verdict != hefesto::script::FilesystemAccess::Verdict::allowed) {
    return;
  }
  if (!access.path.starts_with(kPluginDir)) {
    std::fprintf(stderr, "script plugin reached the host filesystem: %s\n", access.path.c_str());
    std::abort();
  }
}

// One session for the whole run: every command, a dispatcher on this
// thread, a technology and an edit cell.
struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher;
  plugin::bridge::Session bridge;
  plugin::io::FormatRegistry formats;
  plugin::io_cmd::IoServices io;
  plugin::bridge::Services bridge_services;
  hefesto::diag::NullSink sink;

  Session() {
    (void)hefesto::cmd::register_all_commands(registry);
    dispatcher = std::make_unique<hefesto::cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->set_typed_abbreviations(false);
    auto& files = services.files();
    (void)files.create_directories("/work");
    (void)files.create_directories(std::string{kPluginDir});
    editor.cell_session.host = hefesto::cell::make_memory_file_host(files, "/work");
    (void)files.write_atomic("/work/fuzz.tech", std::string{kTech});
    (void)files.write_atomic("/work/in.fz", "0 0 4 4\n");
    run("tech load /work/fuzz.tech -noprompt");
    run("cellname create top; load top; box 0 0 10 10; paint m1");
    bridge.attach(*dispatcher);
    io.formats = &formats;
    io.session = &bridge;
    plugin::io_cmd::attach(editor, &io);
    bridge_services = plugin::bridge::Services{};  // members by name: the round-2 ones keep their defaults
    bridge_services.session = &bridge;
    bridge_services.commands = &registry;
    bridge_services.formats = &formats;
    bridge_services.project_root = "/work";
    editor.settings.set(hefesto::app::SettingLayer::user, "plugins.script.timeLimitSeconds.org.fuzz.script", "1");
    editor.settings.set(hefesto::app::SettingLayer::user, "plugins.script.memoryLimitMiB.org.fuzz.script", "16");
  }

  void run(std::string_view line) { (void)hefesto::ui::run_command_line(*dispatcher, line, hefesto::cmd::Origin::script); }
};

Session& session() {
  static Session s;
  return s;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  static const bool installed = [] {
    hefesto::script::set_filesystem_audit(audit);
    return true;
  }();
  static_cast<void>(installed);
  Session& s = session();
  auto& files = s.services.files();
  (void)files.write_atomic(std::string{kPluginDir} + "/main.tcl", std::string{hefesto::fuzz::as_text(data, size)});
  auto parsed = plugin::manifest::parse_manifest(kManifest);
  if (!parsed.ok()) {
    std::abort();
  }
  plugin::registry::Discovered discovered;
  discovered.manifest = std::move(parsed).value().manifest;
  discovered.dir = std::string{kPluginDir};
  const std::vector<std::string> granted{"layout.read", "layout.write"};
  plugin::script::Host host;
  host.files = &files;
  host.bridge = &s.bridge_services;
  host.editor = &s.editor;
  auto made = plugin::script::make_instance(plugin::registry::LoadRequest{discovered, granted, &s.registry, s.sink},
                                            host);
  if (!made.ok()) {
    std::abort();  // the host is complete: loading never fails
  }
  auto instance = std::move(made).value();
  if (instance->init().ok() && s.registry.find("fz::go") != nullptr) {
    s.run("fz::go");
    s.run("import -format fz.data /work/in.fz");
    s.run("export -format fz.data /work/out.fz");
  }
  instance->shutdown();
  s.run("undo");  // keep the edit cell small across inputs
  return 0;
}
