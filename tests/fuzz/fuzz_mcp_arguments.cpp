// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for MCP tool arguments (capability agent-mcp-server "MCP
// input limits", "Argument units and coordinates"; design D17,
// tasks.md 4.5). Every input line is one `tools/call`: its first byte picks
// the tool (index into the registry's tools in name order), the rest is the
// JSON `arguments` object, read by parse_json under the Q-AGENT-23 limits,
// then validated and run through Registry::call with every class granted.
// The first byte of the input selects magic-compat (bit 0: OFF). At most
// kMaxCalls lines run.
//
// The session is fresh per input: a small technology (metal1 and metal2, a
// 10 nm internal unit, two DRC rules) read from an in-memory file system,
// one layout window and an edit cell `t` with some paint and a label; every
// file the tools write goes to that in-memory file system. Nothing may
// crash, leak, hang or allocate without bound.
//
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/tools/builtin.hpp"
#include "hefesto/mcp/tools/call_context.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace {

constexpr std::size_t kMaxCalls = 6;

constexpr std::string_view kTech = R"(tech
    format 35
    mcpfuzz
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
end
cifinput
end
drc
    width m1 14 "m1 width"
    spacing m1 m1 14 touching_ok "m1 spacing"
end
extract
end
)";

const hefesto::cmd::CommandRegistry& commands() {
  static const auto* registry = [] {
    auto* r = new hefesto::cmd::CommandRegistry;  // NOLINT(cppcoreguidelines-owning-memory): process lifetime
    (void)hefesto::cmd::register_all_commands(*r);
    return r;
  }();
  return *registry;
}

const hefesto::mcp::tools::Registry& tools() {
  static const auto* registry = [] {
    auto* r = new hefesto::mcp::tools::Registry;  // NOLINT(cppcoreguidelines-owning-memory): process lifetime
    hefesto::mcp::tools::register_builtin_tools(*r);
    return r;
  }();
  return *registry;
}

struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::editor::EditorState editor;
  hefesto::cmd::Dispatcher dispatcher{commands(), services.view(), project, script};

  explicit Session(bool magic_compat) {
    project.compat.magic_compat = magic_compat;
    dispatcher.set_editor(&editor);
    dispatcher.set_typed_abbreviations(false);
    (void)services.files().create_directories("/work");
    editor.cell_session.host = hefesto::cell::make_memory_file_host(services.files(), "/work");
    (void)services.files().write_atomic("/t/fuzz.tech", kTech);
    run("tech load /t/fuzz.tech -noprompt");
    (void)editor.windows.open_frame(nullptr);
    run("cellname create t; load t; box values 0i 0i 100i 20i; paint metal1; "
        "box values 0i 30i 50i 60i; paint metal2; box values 5i 5i 5i 5i; label A n metal1");
  }

  void run(std::string_view line) { (void)hefesto::ui::run_command_line(dispatcher, line, hefesto::cmd::Origin::script); }

  void call(std::string_view line) {
    if (line.empty()) {
      return;
    }
    const auto all = tools().all();
    const auto* descriptor = all[static_cast<std::uint8_t>(line.front()) % all.size()];
    auto arguments = hefesto::mcp::parse_json(line.substr(1));
    if (!arguments.ok()) {
      return;
    }
    hefesto::mcp::tools::CallContext ctx;
    ctx.dispatcher = &dispatcher;
    ctx.editor = &editor;
    ctx.grant = hefesto::mcp::tools::Grant::all();
    ctx.files = &services.files();
    ctx.client = "fuzz";
    (void)tools().call(descriptor->name, arguments.value(), ctx);
  }
};

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto [mode, rest] = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  Session session{(mode & 1U) == 0};
  std::string_view text = rest;
  for (std::size_t n = 0; n < kMaxCalls && !text.empty(); ++n) {
    const std::size_t end = text.find('\n');
    session.call(text.substr(0, end));
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
  }
  return 0;
}
