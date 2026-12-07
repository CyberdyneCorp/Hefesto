// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Built-in command classes for plugins (m13-plugins tasks.md 7.3,
// Q-PLUGIN-18): "Plugin cannot quit", "Save outside the project", the
// enumeration over every registered command, subcommand classes, the
// file-write target check, and the read undo guard with a misclassified
// command. Owner: PERM.

#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "abi/test_slot.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/plugin/perm/command_class.hpp"
#include "hefesto/undo/undo_log.hpp"

using namespace hefesto::plugin;
using hefesto::cmd::Invocation;
using perm::CommandClass;

namespace {
hefesto::cmd::Invocation inv(std::string name, std::vector<std::string> args = {}) {
  hefesto::cmd::Invocation out;
  out.name = std::move(name);
  out.args = std::move(args);
  return out;
}
}  // namespace

#define CLASS_TAGS "[cap:plugin-security-and-platforms][req:Built-in command classes for plugins]"

namespace {

test::TestSlot all_permissions() {
  test::TestSlot slot;
  slot->granted = perm::PermissionSet::all_fixed();
  return slot;
}

}  // namespace

TEST_CASE("Plugin cannot quit", CLASS_TAGS "[PLUGIN-SEC-08]") {
  auto slot = all_permissions();
  for (const std::string name : {"quit", "exit", "shell", "source", "plugin", "crash", "mcp", "*crash",
                                 "saveallandquit", "magic::quit"}) {
    INFO(name);
    const auto r = perm::admit(*slot, inv(name, {}), "/work/chip");
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == "PLUGIN-SEC-001");
    CHECK(r.error().text.find("denied") != std::string::npos);
    CHECK(r.error().text.find("org.example.viafix") != std::string::npos);
  }
  CHECK(perm::classify(inv("quit", {"-noprompt"})) == CommandClass::denied);
}

TEST_CASE("Save outside the project", CLASS_TAGS "[PLUGIN-SEC-06]") {
  test::TestSlot slot;
  slot->granted.add(perm::Permission{perm::Kind::project_write, {}, false});
  const auto outside = perm::admit(*slot, inv("gds", {"write", "/tmp/out.gds"}), "/work/chip");
  REQUIRE_FALSE(outside.ok());
  CHECK(outside.error().code == "PLUGIN-SEC-003");
  CHECK(outside.error().text.find("/tmp/out.gds") != std::string::npos);

  CHECK(perm::admit(*slot, inv("gds", {"write", "/work/chip/out.gds"}), "/work/chip").ok());
  CHECK(perm::admit(*slot, inv("gds", {"write", "gds/out.gds"}), "/work/chip").ok());
  CHECK_FALSE(perm::admit(*slot, inv("gds", {"write", "../out.gds"}), "/work/chip").ok());
  CHECK_FALSE(perm::admit(*slot, inv("gds", {"write", "/work/chip2/out.gds"}), "/work/chip").ok());
  CHECK_FALSE(perm::admit(*slot, inv("gds", {"write", "/work/chip/a/../../x.gds"}), "/work/chip").ok());
  // An abbreviated subcommand is still a write.
  CHECK(perm::admit(*slot, inv("gds", {"wr", "/tmp/out.gds"}), "/work/chip").error().code ==
        "PLUGIN-SEC-003");
  CHECK(perm::admit(*slot, inv("calma", {"WRITE", "/tmp/out.gds"}), "/work/chip").error().code ==
        "PLUGIN-SEC-003");
  // No output path to check, or no project: refused.
  CHECK(perm::admit(*slot, inv("gds", {"write"}), "/work/chip").error().code == "PLUGIN-SEC-003");
  CHECK(perm::admit(*slot, inv("writeall", {}), "/work/chip").error().code == "PLUGIN-SEC-003");
  CHECK(perm::admit(*slot, inv("save", {"top"}), "").error().code == "PLUGIN-SEC-003");
  CHECK(perm::admit(*slot, inv("save", {"top"}), "/work/chip").ok());
  // file-write needs project.write first.
  test::TestSlot reader;
  reader->granted.add(perm::Permission{perm::Kind::layout_write, {}, false});
  const auto no_grant = perm::admit(*reader, inv("save", {"top"}), "/work/chip");
  REQUIRE_FALSE(no_grant.ok());
  CHECK(no_grant.error().code == "PLUGIN-SEC-001");
  CHECK(no_grant.error().text.find("project.write") != std::string::npos);
}

TEST_CASE("Plugin export writes only inside the project", CLASS_TAGS "[PLUGIN-SEC-06]") {
  // The output path of `export` is its last argument, after any options.
  test::TestSlot slot;
  slot->granted.add(perm::Permission{perm::Kind::project_write, {}, false});
  CHECK(perm::admit(*slot, inv("export", {"-format", "example.rect-csv", "out.csv"}), "/work/chip").ok());
  CHECK(perm::admit(*slot, inv("export", {"-format", "example.rect-csv", "-cell", "top", "/work/chip/o.csv"}),
                    "/work/chip")
            .ok());
  const auto outside = perm::admit(*slot, inv("export", {"-format", "example.rect-csv", "-cell", "top", "/tmp/o.csv"}),
                                   "/work/chip");
  REQUIRE_FALSE(outside.ok());
  CHECK(outside.error().code == "PLUGIN-SEC-003");
  CHECK(outside.error().text.find("/tmp/o.csv") != std::string::npos);
  CHECK(perm::admit(*slot, inv("export", {}), "/work/chip").error().code == "PLUGIN-SEC-003");
  // `-list` writes nothing.
  CHECK(perm::classify(inv("export", {"-list"})) == CommandClass::read);
  CHECK(perm::classify(inv("import", {"-list"})) == CommandClass::read);
  CHECK(perm::classify(inv("import", {"-format", "example.rect-csv", "a.csv"})) == CommandClass::mutate);
}

TEST_CASE("inside_project is lexical and refuses the root itself", CLASS_TAGS) {
  CHECK(perm::inside_project("/work/chip/a.gds", "/work/chip"));
  CHECK(perm::inside_project("/work/chip/a.gds", "/work/chip/"));
  CHECK(perm::inside_project("sub/./a.gds", "/work/chip"));
  CHECK_FALSE(perm::inside_project("/work/chip", "/work/chip"));
  CHECK_FALSE(perm::inside_project(".", "/work/chip"));
  CHECK_FALSE(perm::inside_project("/work/chipper/a", "/work/chip"));
  CHECK_FALSE(perm::inside_project("a.gds", ""));
}

TEST_CASE("subcommands whose class differs", CLASS_TAGS) {
  CHECK(perm::classify(inv("gds", {"read", "a.gds"})) == CommandClass::mutate);
  CHECK(perm::classify(inv("gds", {"write", "a.gds"})) == CommandClass::file_write);
  CHECK(perm::classify(inv("cif", {"write", "a.cif"})) == CommandClass::file_write);
  CHECK(perm::classify(inv("lef", {"write", "top"})) == CommandClass::file_write);
  CHECK(perm::classify(inv("def", {"read", "top.def"})) == CommandClass::mutate);
  CHECK(perm::classify(inv("tech", {"name"})) == CommandClass::read);
  CHECK(perm::classify(inv("tech", {"load", "x"})) == CommandClass::denied);
  CHECK(perm::classify(inv("setting", {"get", "units"})) == CommandClass::read);
  CHECK(perm::classify(inv("setting", {"set", "snap", "on"})) == CommandClass::mutate);
  CHECK(perm::classify(inv("setting", {"set", "mcp-enabled", "on"})) == CommandClass::denied);
  CHECK(perm::classify(inv("setting", {"set", "plugins.developerMode", "on"})) == CommandClass::denied);
  CHECK(perm::classify(inv("paint", {"m1"})) == CommandClass::mutate);
  CHECK(perm::classify(inv("what", {})) == CommandClass::read);
  CHECK(perm::classify(inv("plot", {"pnm", "x.pnm"})) == CommandClass::file_write);
  CHECK(perm::classify(inv("*watch", {})) == CommandClass::denied);
}

TEST_CASE("an unlisted command is mutate", CLASS_TAGS) {
  const Invocation future = inv("some_future_command", {"x"});
  CHECK_FALSE(perm::CommandClassTable::builtin().listed(future.name));
  CHECK(perm::classify(future) == CommandClass::mutate);
  auto slot = all_permissions();
  CHECK(perm::admit(*slot, future, "/work/chip").ok());
  test::TestSlot reader;
  reader->granted.add(perm::Permission{perm::Kind::layout_read, {}, false});
  CHECK(perm::admit(*reader, future, "/work/chip").error().text.find("layout.write") != std::string::npos);
}

TEST_CASE("every registered command has a plugin class", CLASS_TAGS) {
  hefesto::cmd::CommandRegistry registry;
  (void)hefesto::cmd::register_all_commands(registry);
  const auto& table = perm::CommandClassTable::builtin();
  std::vector<std::string> unclassified;
  std::size_t seen = 0;
  for (const auto& client : registry.clients()) {
    for (const auto* spec : registry.table(client)) {
      ++seen;
      if (!table.listed(spec->name)) {
        unclassified.push_back(client + " " + spec->name);
      }
    }
  }
  INFO("add a row to src/core/src/plugin/perm/command_class_table.inc for each command below");
  for (const auto& name : unclassified) {
    UNSCOPED_INFO(name);
  }
  CHECK(seen > 200);
  CHECK(unclassified.empty());
  // Every file-write row names a target argument (an index or the last
  // argument) or is refused (-1); every row's class has a permission except
  // denied.
  for (const auto& row : table.entries()) {
    INFO(row.command << " " << row.subcommand);
    CHECK(row.target_arg >= perm::kTargetLastArg);
    if (row.cls != CommandClass::file_write) {
      CHECK(row.target_arg == -1);
    }
    CHECK(perm::class_permission(row.cls).has_value() == (row.cls != CommandClass::denied));
  }
}

namespace {

class NoteEvent final : public hefesto::undo::Event {
 public:
  void undo(hefesto::editor::EditorState& /*editor*/) override {}
  void redo(hefesto::editor::EditorState& /*editor*/) override {}
  [[nodiscard]] std::string describe() const override { return "note"; }
};

}  // namespace

TEST_CASE("a read command that changes the design is caught by the guard", CLASS_TAGS) {
  hefesto::undo::UndoLog log;
  const perm::ReadGuard clean{log};
  CHECK_FALSE(clean.violated(log));

  // A command classified read that records an event: misclassified.
  const perm::ReadGuard guard{log};
  log.record(std::make_unique<NoteEvent>());
  CHECK(guard.violated(log));
  const auto d = perm::misclassified("what");
  CHECK(d.code == "PLUGIN-SEC-005");
  CHECK(d.text.find("'what'") != std::string::npos);

  // Closing a step also counts.
  const perm::ReadGuard before_close{log};
  CHECK(log.close_step("x"));
  CHECK(before_close.violated(log));
}
