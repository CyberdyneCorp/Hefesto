// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `xschem clear`, `paste` and `saveas` with an editor attached
// (Q-SCHEM-72, approved by the user 2026-11-28; capability schematic-command
// "xschem compatibility command", rows "xschem clear", "xschem copy, xschem
// paste" and "xschem saveas"): the session's cmd::ScriptSession says an editor
// runs it, and the editor's question, save dialog and Paste are fake hooks
// here. Without an editor the headless behaviour stays
// (xschem_command_test.cpp "clear without force in a headless run").
//
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "../sim/sim_support.hpp"
#include "cmd_fixture.hpp"

namespace schem = hefesto::schem;
using hefesto::test::SchemSession;

namespace {

constexpr const char* kXschem = "[cap:schematic-command][req:xschem compatibility command]";

std::string caught(SchemSession& s, const std::string& script) {
  const auto result = s.tcl("list [catch {" + script + "} msg] $msg");
  REQUIRE(result.ok());
  return result.value.to_string();
}

// The editor of the tests: answers its question with `answer`, its save
// dialog with `file`, and records what it was asked.
struct FakeEditor {
  std::size_t answer = 2;
  std::optional<std::filesystem::path> file;
  bool can_paste = true;
  std::vector<std::string> questions;
  std::vector<hefesto::platform::FilePickerRequest> dialogs;
  int pastes = 0;

  void attach(SchemSession& s) {
    auto& script = s.script();
    script.editor_attached = true;
    script.editor_hooks.ask = [this](std::string_view question, std::span<const std::string> answers,
                                     std::size_t /*default_answer*/) {
      questions.emplace_back(question);
      REQUIRE(answers.size() == 3);
      return answer;
    };
    script.editor_hooks.save_file = [this](const hefesto::platform::FilePickerRequest& request) {
      dialogs.push_back(request);
      return file;
    };
    script.editor_hooks.paste_at_pointer = [this] {
      ++pastes;
      return can_paste;
    };
  }
};

// `w/a.sch`, open and modified (R1's value set to 2k).
void open_modified(SchemSession& s, bool xschem_compat) {
  s.project().compat.xschem_compat = xschem_compat;
  s.folder().write("w/a.sch", hefesto::test::kTwoInstances);
  REQUIRE(s.schematic({"open", s.folder().str("w/a.sch")}).ok());
  REQUIRE(caught(s, "xschem setprop instance R1 value 2k").starts_with("0 "));
}

bool saved_with_change(SchemSession& s) {
  return s.folder().read("w/a.sch").find("name=R1 value=2k") != std::string::npos;
}

}  // namespace

TEST_CASE("clear without force with the editor asks save, discard or cancel", kXschem) {
  const bool on = GENERATE(true, false);
  {
    INFO("xschem-compat " << (on ? "ON" : "OFF"));
    SchemSession s;
    open_modified(s, on);
    FakeEditor editor;
    editor.attach(s);
    SECTION("save") {
      editor.answer = 0;
      CHECK(caught(s, "xschem clear") == "0 {}");
      CHECK(saved_with_change(s));
      CHECK(s.tcl("xschem get current_name").value.to_string() == "untitled.sch");
    }
    SECTION("discard") {
      editor.answer = 1;
      CHECK(caught(s, "xschem clear") == "0 {}");
      CHECK(s.folder().read("w/a.sch") == hefesto::test::kTwoInstances);
      CHECK(s.tcl("xschem get instances").value.to_string() == "0");
    }
    SECTION("cancel leaves the document as it was") {
      editor.answer = 2;
      CHECK(caught(s, "xschem clear") == "0 {}");
      CHECK(s.folder().read("w/a.sch") == hefesto::test::kTwoInstances);
      CHECK(s.tcl("xschem get current_name").value.to_string() == "a.sch");
      CHECK(s.tcl("xschem getprop instance R1 value").value.to_string() == "2k");
      CHECK(s.schem().documents.back().document.modified);
    }
    REQUIRE(editor.questions.size() == 1);
    CHECK(editor.questions.front() == "Save the changes to a.sch?");
  }
}

TEST_CASE("clear with the editor saves a never-saved document through the save dialog", kXschem) {
  SchemSession s;
  hefesto::test::sim::copy_devices(s.folder().path(), {"res.sym"});
  REQUIRE(s.schematic({"path", "set", s.folder().str()}).ok());
  REQUIRE(caught(s, "xschem clear force; xschem instance res.sym 0 0 0 0") == "0 {}");
  FakeEditor editor;
  editor.attach(s);
  editor.answer = 0;
  SECTION("a file is chosen") {
    editor.file = s.folder().path() / "chosen.sch";
    CHECK(caught(s, "xschem clear") == "0 {}");
    CHECK(s.folder().read("chosen.sch").find("C {res.sym}") != std::string::npos);
    CHECK(s.tcl("xschem get instances").value.to_string() == "0");
  }
  SECTION("the dialog is cancelled: nothing changes") {
    CHECK(caught(s, "xschem clear") == "0 {}");
    CHECK(s.tcl("xschem get instances").value.to_string() == "1");
  }
  REQUIRE(editor.dialogs.size() == 1);
  CHECK(editor.dialogs.front().mode == hefesto::platform::FilePickerRequest::Mode::save);
  CHECK(editor.dialogs.front().initial_file == "untitled.sch");
}

TEST_CASE("clear with the editor asks nothing about an unmodified document", kXschem) {
  SchemSession s;
  s.folder().write("w/a.sch", hefesto::test::kTwoInstances);
  REQUIRE(s.schematic({"open", s.folder().str("w/a.sch")}).ok());
  FakeEditor editor;
  editor.attach(s);
  CHECK(caught(s, "xschem clear") == "0 {}");
  CHECK(editor.questions.empty());
  CHECK(s.tcl("xschem get current_name").value.to_string() == "untitled.sch");
}

TEST_CASE("saveas without a file opens the editor's save dialog", kXschem) {
  for (const bool on : {true, false}) {
    INFO("xschem-compat " << (on ? "ON" : "OFF"));
    SchemSession s;
    open_modified(s, on);
    FakeEditor editor;
    editor.attach(s);
    CHECK(caught(s, "xschem saveas") == "0 0");  // cancelled: nothing written
    editor.file = s.folder().path() / "w/copy.sch";
    CHECK(caught(s, "xschem saveas") == "0 1");
    CHECK(s.folder().read("w/copy.sch").find("name=R1 value=2k") != std::string::npos);
    CHECK(s.tcl("xschem get current_name").value.to_string() == "copy.sch");
    REQUIRE(editor.dialogs.size() == 2);
    CHECK(editor.dialogs.front().initial_file == "a.sch");
    CHECK(editor.dialogs.front().initial_directory == s.folder().path() / "w");
    // With a file the dialog is not shown.
    CHECK(caught(s, "xschem saveas " + s.folder().str("w/b.sch")) == "0 1");
    CHECK(editor.dialogs.size() == 2);
  }
}

TEST_CASE("paste without a point pastes at the editor's pointer", kXschem) {
  for (const bool on : {true, false}) {
    INFO("xschem-compat " << (on ? "ON" : "OFF"));
    SchemSession s;
    open_modified(s, on);
    FakeEditor editor;
    editor.attach(s);
    CHECK(caught(s, "xschem paste") == "0 {}");
    CHECK(editor.pastes == 1);
    editor.can_paste = false;
    CHECK(caught(s, "xschem paste") == "1 {xschem paste: the editor cannot start a paste}");
    s.script().editor_hooks.paste_at_pointer = nullptr;  // an editor that installed no Paste
    CHECK(caught(s, "xschem paste") == "1 {xschem paste: the editor cannot start a paste}");
    // Without an editor: the headless error of the table.
    s.script().editor_attached = false;
    CHECK(caught(s, "xschem paste") == "1 {xschem command 'paste' needs the editor}");
    CHECK(caught(s, "xschem saveas") == "1 {xschem command 'saveas' needs the editor}");
  }
}

TEST_CASE("CommandContext tells whether an editor runs the session", kXschem) {
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession session(project);
  hefesto::platform::PortableServices services(
      hefesto::platform::PortableOptions{.storage_root = "/storage", .pdk_roots = {}, .in_memory = true});
  hefesto::cmd::CommandRegistry registry;
  hefesto::diag::CollectingSink sink;
  hefesto::cmd::CommandContext ctx(services.view(), project, session, sink, registry);
  CHECK_FALSE(ctx.editor_attached());
  session.editor_attached = true;
  CHECK(ctx.editor_attached());
}
