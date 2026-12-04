// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook H1 (m11-agent-mcp-server tasks.md 4.1; design D3, D12; Q-AGENT-14):
// origin `agent`, the sandboxed file system for it, the prompt refusal
// (MCP-TOOL-007) and the side-channel refusal list (MCP-TOOL-008).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "../../undo/undo_fixture.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/host_access.hpp"
#include "hefesto/cmd/prompt.hpp"
#include "hefesto/mcp/codes.hpp"

using namespace hefesto;

namespace {

#define H1_TAGS "[cap:agent-mcp-server][req:Tool registry shared with the layout agent][cap:agent-architecture][req:Tools map to the command API]"

struct Probe {
  platform::FileSystem* files = nullptr;
  std::optional<bool> confirmed;
};

// A session with two probe commands: `probefiles` records the file system
// it sees; `probeask` asks a yes/no question and succeeds when confirmed.
struct HookSession {
  db::test::MtTech mt = *db::test::build_mt();
  undo::test::UndoSession s{mt};
  platform::PortableServices sandbox{platform::PortableOptions{{}, {}, true, true}};
  Probe probe;

  HookSession() {
    REQUIRE_FALSE(s.registry.add(cmd::CommandSpec{"probefiles", "probefiles", "test", [this](cmd::CommandContext& c,
                                                                                            const cmd::Invocation&) {
      probe.files = &c.services().files;
      return cmd::CommandResult::success();
    }}));
    REQUIRE_FALSE(s.registry.add(cmd::CommandSpec{"probeask", "probeask", "test", [this](cmd::CommandContext& c,
                                                                                        const cmd::Invocation&) {
      probe.confirmed = cmd::confirm(c.editor()->prompt, "Overwrite inv.mag?", true);
      return *probe.confirmed ? cmd::CommandResult::success("written") : cmd::CommandResult::success("kept");
    }}));
    s.dispatcher->set_script_files(&sandbox.view().files);
  }

  cmd::CommandResult run(std::string name, cmd::Origin origin, std::vector<std::string> args = {}) {
    cmd::Invocation inv;
    inv.name = std::move(name);
    inv.args = std::move(args);
    inv.origin = origin;
    return s.dispatcher->execute(inv);
  }
};

bool has_code(const cmd::CommandResult& r, std::string_view code) {
  return std::any_of(r.diagnostics.begin(), r.diagnostics.end(), [&](const diag::Diagnostic& d) { return d.code == code; });
}

}  // namespace

TEST_CASE("Origin agent is named and cannot reach the host", H1_TAGS) {
  CHECK(cmd::origin_name(cmd::Origin::agent) == "agent");
  CHECK(cmd::origin_name(cmd::Origin::internal) == "internal");
  CHECK_FALSE(cmd::may_reach_host(cmd::Origin::agent));
  CHECK(cmd::may_reach_host(cmd::Origin::cli));
  CHECK(cmd::may_reach_host(cmd::Origin::gui));
  CHECK_FALSE(cmd::may_reach_host(cmd::Origin::script));
}

TEST_CASE("Agent commands see the sandboxed file system", H1_TAGS) {
  HookSession h;
  REQUIRE(h.run("probefiles", cmd::Origin::agent).ok());
  CHECK(h.probe.files == h.s.dispatcher->script_files());
  REQUIRE(h.run("probefiles", cmd::Origin::script).ok());
  CHECK(h.probe.files == h.s.dispatcher->script_files());
  REQUIRE(h.run("probefiles", cmd::Origin::gui).ok());
  CHECK(h.probe.files == &h.s.dispatcher->files());  // unchanged for the user's own commands
}

TEST_CASE("Prompting command", H1_TAGS) {
  HookSession h;
  cmd::HeadlessPromptHost headless;
  h.s.editor.prompt = &headless;
  const cmd::CommandResult agent = h.run("probeask", cmd::Origin::agent);
  CHECK_FALSE(agent.ok());
  CHECK(has_code(agent, mcp::codes::kPromptRefused));
  CHECK(h.probe.confirmed == false);  // the cautious default: nothing overwritten
  CHECK(agent.diagnostics.back().text.find("Overwrite inv.mag?") != std::string::npos);
  CHECK(h.s.editor.prompt == &headless);  // the session's host is back
  // Other origins are unchanged: a headless host cannot ask, magic-compat
  // ON goes ahead (Q-SCRIPT-48).
  const cmd::CommandResult script = h.run("probeask", cmd::Origin::script);
  CHECK(script.ok());
  CHECK(h.probe.confirmed == true);
  CHECK_FALSE(has_code(script, mcp::codes::kPromptRefused));
}

TEST_CASE("Prompt refusal without a host installed", H1_TAGS) {
  HookSession h;
  h.s.editor.prompt = nullptr;
  const cmd::CommandResult agent = h.run("probeask", cmd::Origin::agent);
  CHECK(has_code(agent, mcp::codes::kPromptRefused));
  CHECK(h.probe.confirmed == false);
  CHECK(h.s.editor.prompt == nullptr);
}

TEST_CASE("Technology reload and other side channels are refused to agents", H1_TAGS) {
  using Args = std::vector<std::string>;
  for (const char* name : {"shell", "source", "crash", "quit", "exit", "magic::quit", "::magic::shell"}) {
    INFO(name);
    CHECK(cmd::refused_for_agent(name, {}));
  }
  CHECK(cmd::refused_for_agent("tech", Args{"load", "x.tech"}));
  CHECK(cmd::refused_for_agent("tech", Args{"lo", "x.tech"}));
  CHECK(cmd::refused_for_agent("tech", Args{"REVERT"}));
  CHECK(cmd::refused_for_agent("tech", Args{"unlocked", "metal1"}));
  CHECK_FALSE(cmd::refused_for_agent("tech", Args{"name"}));
  CHECK_FALSE(cmd::refused_for_agent("tech", Args{"layers", "*"}));
  CHECK_FALSE(cmd::refused_for_agent("tech", {}));
  CHECK(cmd::refused_for_agent("pdk", Args{"install", "sky130A"}));
  CHECK(cmd::refused_for_agent("pdk", Args{"enable", "sky130", "1"}));
  CHECK(cmd::refused_for_agent("pdk", Args{"uninstall", "sky130", "1"}));
  CHECK(cmd::refused_for_agent("pdk", Args{"-root", "/x", "remove-library", "a", "b", "c"}));
  CHECK_FALSE(cmd::refused_for_agent("pdk", Args{"list"}));
  CHECK_FALSE(cmd::refused_for_agent("paint", Args{"metal1"}));
}

TEST_CASE("The dispatcher refuses side channels from origin agent only", H1_TAGS) {
  HookSession h;
  REQUIRE_FALSE(h.s.registry.add(cmd::CommandSpec{"crash", "crash", "test", [](cmd::CommandContext&,
                                                                               const cmd::Invocation&) {
    return cmd::CommandResult::success("ran");
  }}));
  const cmd::CommandResult agent = h.run("crash", cmd::Origin::agent, {"save"});
  CHECK_FALSE(agent.ok());
  CHECK(has_code(agent, mcp::codes::kCommandRefused));
  CHECK(agent.value.is_none());
  const cmd::CommandResult typed = h.run("crash", cmd::Origin::cli, {"save"});
  CHECK(typed.ok());
  CHECK(typed.value == cmd::Value{"ran"});
}
