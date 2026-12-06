// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for `hefesto://` resource URIs, template instances and
// listing cursors (capability agent-mcp-server "Resources", "MCP input
// limits"; design D11, D17; tasks.md 8.3). Every input line is read as a
// resource URI by the resource catalogue, used as the `after` key of a
// resources/list page, decoded as a cursor of every listing kind, and passed
// as the `cursor` of list_cells and query_region, subscribed to and refreshed
// (task 8.4). At most kMaxLines lines.
//
// The session is fixed: a small technology read from an in-memory file
// system, one layout window and two cells. Nothing may crash, leak or hang;
// every refusal is a diagnostic.
//
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "fuzz_common.hpp"
#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/resources/catalogue.hpp"
#include "hefesto/mcp/server/cursor.hpp"
#include "hefesto/mcp/tools/builtin.hpp"
#include "hefesto/mcp/tools/call_context.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace {

constexpr std::size_t kMaxLines = 16;

constexpr std::string_view kTech = R"(tech
    format 35
    mcpuri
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
style test
    scalefactor 1
    layer M1 metal1
end
cifinput
end
drc
    width m1 14 "m1 width"
end
extract
end
)";

struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry commands;
  hefesto::editor::EditorState editor;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher;
  hefesto::mcp::tools::Registry tools;
  std::unique_ptr<hefesto::mcp::resources::Catalogue> catalogue;

  Session() {
    (void)hefesto::cmd::register_all_commands(commands);
    dispatcher = std::make_unique<hefesto::cmd::Dispatcher>(commands, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->set_typed_abbreviations(false);
    (void)services.files().create_directories("/work");
    editor.cell_session.host = hefesto::cell::make_memory_file_host(services.files(), "/work");
    (void)services.files().write_atomic("/t/uri.tech", kTech);
    run("tech load /t/uri.tech -noprompt");
    (void)editor.windows.open_frame(nullptr);
    run("cellname create a; cellname create b; load b; box values 0i 0i 100i 20i; paint metal1");
    hefesto::mcp::tools::register_builtin_tools(tools);
    catalogue = std::make_unique<hefesto::mcp::resources::Catalogue>(
        editor, hefesto::mcp::resources::SessionInfo{"/work", hefesto::mcp::tools::Grant::read_only()});
  }

  void run(std::string_view line) { (void)hefesto::ui::run_command_line(*dispatcher, line, hefesto::cmd::Origin::script); }

  void call_with_cursor(const char* tool, std::string_view cursor) {
    hefesto::mcp::tools::CallContext ctx;
    ctx.dispatcher = dispatcher.get();
    ctx.editor = &editor;
    ctx.files = &services.files();
    ctx.client = "fuzz";
    hefesto::mcp::Json args{{"cursor", std::string{cursor}}, {"cell", "b"}};
    if (std::string_view{tool} == "list_cells") {
      args.erase("cell");
    }
    (void)tools.call(tool, args, ctx);
  }

  void line(std::string_view text) {
    (void)catalogue->read(text);
    (void)catalogue->list(std::string{text}, 2);
    // resources/subscribe of the line, then a refresh of what it subscribed (task 8.4).
    hefesto::mcp::RefreshState state;
    (void)catalogue->subscribe(text, state);
    (void)catalogue->canonical_uri(text);
    (void)catalogue->refresh(state, nullptr);
    for (std::uint8_t kind = 1; kind <= 8; ++kind) {
      (void)hefesto::mcp::Cursor::decode(text, static_cast<hefesto::mcp::CursorKind>(kind));
    }
    if (hefesto::mcp::parse_json(hefesto::mcp::write_json(hefesto::mcp::Json(std::string{text}))).ok()) {
      call_with_cursor("list_cells", text);
      call_with_cursor("query_region", text);
    }
  }
};

Session& session() {
  static Session* s = new Session;  // NOLINT(cppcoreguidelines-owning-memory): process lifetime
  return *s;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  std::string_view text = hefesto::fuzz::as_text(data, size);
  for (std::size_t n = 0; n < kMaxLines && !text.empty(); ++n) {
    const std::size_t end = text.find('\n');
    session().line(text.substr(0, end));
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
  }
  return 0;
}
