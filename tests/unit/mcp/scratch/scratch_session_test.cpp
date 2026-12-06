// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop scratch session (agent-mcp-server "Scratch-session
// isolation"; agent-architecture "Scratch session isolation"; layout-undo
// "Native undo events for Hefesto compound operations"; Q-AGENT-20;
// m11-agent-mcp-server task 12.1).

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

#include "endpoint/desk_session.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/mcp/safety/provenance.hpp"
#include "hefesto/mcp/scratch/scratch_session.hpp"

namespace scratch = hefesto::mcp::scratch;
using hefesto::mcp::test::DeskSession;

#define SCRATCH_TAGS "[cap:agent-mcp-server][req:Scratch-session isolation]"

namespace {

std::unique_ptr<scratch::ScratchSession> make_scratch(DeskSession& user) {
  scratch::ScratchSource source;
  source.user = &user.editor();
  source.commands = &user.commands();
  const hefesto::platform::PlatformServices services = user.services();
  source.services = &services;
  source.project = user.project();
  source.tool_files = &user.files();
  source.prepare = [&user](hefesto::editor::EditorState& e) { user.prepare(e); };
  auto made = scratch::ScratchSession::create(std::move(source));
  REQUIRE(made.ok());
  return std::move(made).value();
}

// The user's session: cell `a` with one metal1 rectangle, saved state of the
// undo log recorded by the caller.
void user_cell_a(DeskSession& user) {
  user.ok("cellname create a");
  user.ok("load a");
  user.ok("box values 0 0 100 100");
  user.ok("paint metal1");
}

// The agent's work in the scratch session: `a` changed, `b` created.
void agent_edits(scratch::ScratchSession& s) {
  for (const char* line : {"load a", "box values 200 0 300 100", "paint metal2", "cellname create b", "load b",
                           "box values 0 0 50 50", "paint metal1"}) {
    INFO(line);
    REQUIRE(DeskSession::run_in(s.dispatcher(), line).ok());
  }
}

}  // namespace

TEST_CASE("a scratch session copies the user's cells and leaves them alone", SCRATCH_TAGS) {
  DeskSession user;
  user_cell_a(user);
  auto s = make_scratch(user);
  CHECK(DeskSession::layout(s->editor()) == user.layout());  // unsaved user edits included
  CHECK(s->changed_cells().empty());
  CHECK(&s->editor() != &user.editor());
  CHECK(s->editor().technology == user.editor().technology);
}

TEST_CASE("the user's undo history is unchanged before Apply", SCRATCH_TAGS) {
  DeskSession user;
  user_cell_a(user);
  const std::string before = user.layout();
  const std::size_t steps = user.editor().undo.step_count();
  const std::size_t position = user.editor().undo.position();
  auto s = make_scratch(user);
  agent_edits(*s);
  CHECK(s->changed_cells() == std::vector<std::string>{"a", "b"});
  CHECK(user.layout() == before);
  CHECK(user.editor().cells.find("b") == nullptr);
  CHECK(user.editor().undo.step_count() == steps);
  CHECK(user.editor().undo.position() == position);
  CHECK(user.editor().undo.open_event_count() == 0);
}

TEST_CASE("Apply as one undo step", SCRATCH_TAGS "[cap:layout-undo][req:Native undo events for Hefesto compound operations]") {
  DeskSession user;
  user_cell_a(user);
  const std::string before = user.layout();
  const std::size_t steps = user.editor().undo.step_count();
  auto s = make_scratch(user);
  agent_edits(*s);
  const std::string agent = DeskSession::layout(s->editor());

  scratch::ApplyOptions options;
  options.client = "claude-code";
  options.session_id = "s1";
  auto applied = s->apply(options);
  REQUIRE(applied.ok());
  CHECK(applied.value() == std::vector<std::string>{"a", "b"});
  CHECK(user.layout() == agent);
  CHECK(user.editor().undo.step_count() == steps + 1);
  CHECK(user.editor().undo.step_label(user.editor().undo.step_count() - 1) == "Apply agent changes");
  for (const char* name : {"a", "b"}) {
    const auto* value = user.editor().cells.find(name)->properties().find(hefesto::mcp::safety::kAgentProperty);
    REQUIRE(value != nullptr);
    CHECK(std::get<std::string>(*value).starts_with("v1:client=claude-code;session=s1;"));
  }
  CHECK(s->changed_cells().empty());  // the scratch cells count as unchanged again

  // One Undo: `a` and `b` return to their state before the apply.
  user.ok("undo");
  CHECK(user.layout() == before);
  CHECK(user.editor().cells.find("b") == nullptr);
  CHECK(user.editor().cells.find("a")->properties().find(hefesto::mcp::safety::kAgentProperty) == nullptr);
  // Redo applies again.
  user.ok("redo");
  CHECK(user.layout() == agent);
}

TEST_CASE("an apply of the checked cells leaves the others changed", SCRATCH_TAGS) {
  DeskSession user;
  user_cell_a(user);
  const std::size_t steps = user.editor().undo.step_count();
  auto s = make_scratch(user);
  agent_edits(*s);  // changes `a`, creates `b`

  scratch::ApplyOptions options;
  options.client = "claude-code";
  options.cells = {"b", "not-changed"};
  auto applied = s->apply(options);
  REQUIRE(applied.ok());
  CHECK(applied.value() == std::vector<std::string>{"b"});
  CHECK(user.editor().undo.step_count() == steps + 1);
  CHECK(user.editor().cells.find("b") != nullptr);
  CHECK(user.editor().cells.find("a")->properties().find(hefesto::mcp::safety::kAgentProperty) == nullptr);
  CHECK(s->changed_cells() == std::vector<std::string>{"a"});

  options.cells = {"not-changed"};
  auto none = s->apply(options);
  REQUIRE(none.ok());
  CHECK(none.value().empty());
  CHECK(user.editor().undo.step_count() == steps + 1);
}

TEST_CASE("an apply with nothing changed records no step", SCRATCH_TAGS) {
  DeskSession user;
  user_cell_a(user);
  const std::size_t steps = user.editor().undo.step_count();
  auto s = make_scratch(user);
  auto applied = s->apply({});
  REQUIRE(applied.ok());
  CHECK(applied.value().empty());
  CHECK(user.editor().undo.step_count() == steps);
}

TEST_CASE("Discard reverts the scratch cells; a discarded session cannot apply", SCRATCH_TAGS) {
  DeskSession user;
  user_cell_a(user);
  auto s = make_scratch(user);
  agent_edits(*s);
  s->revert();
  CHECK(s->changed_cells().empty());
  CHECK(DeskSession::cell_text(*s->editor().cells.find("a"), *user.editor().technology) ==
        DeskSession::cell_text(*user.editor().cells.find("a"), *user.editor().technology));
  CHECK(DeskSession::run_in(s->dispatcher(), "load a").ok());  // the session stays usable
  s->discard();
  CHECK(s->discarded());
  CHECK(s->changed_cells().empty());
  const auto refused = s->apply({});
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "CMD-INTERNAL-001");
}

TEST_CASE("a scratch session needs the user's session, commands and services", SCRATCH_TAGS) {
  const auto refused = scratch::ScratchSession::create({});
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "CMD-INTERNAL-001");
}
