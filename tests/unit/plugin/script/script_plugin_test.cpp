// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Script plugins: the hefesto::plugin namespace, the shared bridge,
// permissions, isolation, unload and reload (capability plugin-api,
// Requirement "Script plugins"; capability plugin-security-and-platforms,
// Requirements "Script plugin sandbox", "Permissions"; m13-plugins tasks
// 13.1, 13.2). Every behaviour is native: each test runs in both
// magic-compat modes. Owner: SCRIPT.

#include "script/script_fixture.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>

#include "abi/test_slot.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/plugin/bridge/codes.hpp"
#include "hefesto/plugin/perm/codes.hpp"
#include "hefesto/script/interp.hpp"

namespace hefesto::plugin::test {
namespace {

namespace scr = script::codes;

constexpr std::string_view kHello = R"tcl(
hefesto::plugin::register_command greet {{name string required -help {who to greet}}} {
    return "hi $name"
} -help {returns hi <name>}
)tcl";

// hello-c's handler (plugins/samples/hello-c/hello.c) without its diagnostic.
hf_status native_greet(hf_ctx /*ctx*/, void* /*user*/, const hf_command_call* call, hf_value* result) {
  static std::string text;
  if (call->arg_count < 1 || call->args[0].kind != HF_VALUE_STRING) {
    return HF_E_INVALID_ARG;
  }
  text = "hi " + std::string{call->args[0].s.data, call->args[0].s.len};
  result->kind = HF_VALUE_STRING;
  result->s = hf_str{text.data(), text.size()};
  return HF_OK;
}

// Registers hello-c's `greet` under `prefix` through the C ABI path.
void register_native_greet(ScriptFixture& fx, TestSlot& slot) {
  slot->declare(abi::ExtensionKind::command);
  bridge::bind(*slot, &fx.services);
  hf_arg_desc name{};
  name.struct_size = sizeof name;
  name.type = HF_ARG_STRING;
  name.name = hf_str{"name", 4};
  name.required = 1;
  hf_command_desc greet{};
  greet.struct_size = sizeof greet;
  greet.name = hf_str{"greet", 5};
  greet.args = &name;
  greet.arg_count = 1;
  greet.handler = &native_greet;
  slot->in_init = true;
  REQUIRE(slot.host().register_command(slot.ctx(), &greet) == HF_OK);
  slot->in_init = false;
}

}  // namespace

TEST_CASE("Script command", "[cap:plugin-api][req:Script plugins][PLUGIN-SCR-01]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  (void)fx.load({.script = std::string{kHello}});
  const auto r = fx.session.run("hello::greet -name ada");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "hi ada");
  // A script (the project interpreter, bound after the registration) gets the same.
  CHECK(fx.session.script("hello::greet -name ada") == std::optional<std::string>{"hi ada"});
}

TEST_CASE("A script command gives the native command's result through the same bridge",
          "[cap:plugin-api][req:Script plugins][PLUGIN-ABI-01][PLUGIN-SCR-01]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  (void)fx.load({.script = std::string{kHello}});
  TestSlot native{compat, "org.hefesto.samples.hello-c", "helloc", "1.0.0"};
  register_native_greet(fx, native);
  const auto scripted = fx.session.run("hello::greet -name ada");
  const auto compiled = fx.session.run("helloc::greet -name ada");
  REQUIRE(scripted.ok());
  REQUIRE(compiled.ok());
  CHECK(scripted.value == compiled.value);
  // Argument rules are the bridge's: the same refusal for a missing argument.
  const auto missing_script = fx.session.run("hello::greet");
  const auto missing_native = fx.session.run("helloc::greet");
  CHECK_FALSE(missing_script.ok());
  CHECK_FALSE(missing_native.ok());
  CHECK(has_code(missing_script, bridge::codes::kBadArgument));
  CHECK(has_code(missing_native, bridge::codes::kBadArgument));
  bridge::bind(*native, nullptr);
}

TEST_CASE("Missing permission (script plugin)",
          "[cap:plugin-security-and-platforms][req:Permissions][PLUGIN-SEC-01]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  fx.session.edit_new("top");
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_command paint_it {} {
    hefesto::plugin::run_command "paint m1"
}
hefesto::plugin::register_command try_paint {} {
    catch {hefesto::plugin::run_command "paint m1"} message
    return $message
}
)tcl",
                 .permissions = {"layout.read"}});
  fx.session.ok("box 0 0 10 10");
  const auto r = fx.session.run("hello::paint_it");
  CHECK_FALSE(r.ok());
  const auto* refusal = find_code(r, plugin::codes::kSecPermission);
  REQUIRE(refusal != nullptr);
  CHECK(refusal->text.find("layout.write") != std::string::npos);
  CHECK(fx.session.paint("top").empty());  // the layout is unchanged
  // The refusal is a Tcl error the plugin can catch, naming the code and the permission.
  const auto caught = fx.session.run("hello::try_paint");
  REQUIRE(caught.ok());
  CHECK(caught.value.to_string().find("PLUGIN-SEC-001") != std::string::npos);
  CHECK(caught.value.to_string().find("layout.write") != std::string::npos);
  CHECK(fx.session.paint("top").empty());
}

TEST_CASE("A granted script plugin edits through run_command in one undo step",
          "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  fx.session.edit_new("top");
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_command square {{size int required}} {
    hefesto::plugin::run_command "box 0 0 $size $size"
    hefesto::plugin::run_command "paint m1"
    return $size
} -mutates 1
)tcl"});
  const auto r = fx.session.run("hello::square -size 20");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "20");
  CHECK(fx.session.paint("top") == "0 0 20 20;");
  fx.session.ok("undo");
  CHECK(fx.session.paint("top").empty());
}

TEST_CASE("magic:: is not visible to script plugins", "[cap:plugin-api][req:Script plugins][Q-PLUGIN-8]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  fx.session.edit_new("top");
  // The project interpreter has magic:: (bound by the session) ...
  REQUIRE(fx.session.script("namespace exists ::magic") == std::optional<std::string>{"1"});
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_command probe {} {
    list [namespace exists ::magic] [llength [info commands ::magic::*]] [llength [info commands box]]
}
hefesto::plugin::register_command via_run {} {
    hefesto::plugin::run_command "box 0 0 4 4"
    return ok
}
)tcl"});
  // ... the plugin's has none of it, and reaches Magic's commands through run_command only.
  CHECK(fx.session.run("hello::probe").value.to_string() == "0 0 0");
  CHECK(fx.session.run("hello::via_run").ok());
}

TEST_CASE("Script plugin interpreters share no variables, namespaces or channels",
          "[cap:plugin-security-and-platforms][req:Script plugin sandbox]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  script::ScriptPlugin& a = fx.load({.id = "org.example.a", .prefix = "pa", .script = R"tcl(
set ::secret 42
namespace eval ::shared { variable x 1 }
set ::chan [lindex [chan pipe] 0]
hefesto::plugin::register_command chan {} { return $::chan }
)tcl"});
  script::ScriptPlugin& b = fx.load({.id = "org.example.b", .prefix = "pb", .script = R"tcl(
hefesto::plugin::register_command probe {{chan string required}} {
    list [info exists ::secret] [namespace exists ::shared] [expr {$chan in [chan names]}] \
        [catch {puts $chan x}]
}
)tcl"});
  REQUIRE(a.interpreter() != nullptr);
  REQUIRE(b.interpreter() != a.interpreter());
  const std::string chan = fx.session.run("pa::chan").value.to_string();
  REQUIRE(chan.starts_with("file"));
  CHECK(fx.session.run("pb::probe -chan " + chan).value.to_string() == "0 0 0 1");
  // Nor does the project's interpreter see them.
  CHECK(fx.session.script("list [info exists ::secret] [namespace exists ::shared]") ==
        std::optional<std::string>{"0 0"});
}

TEST_CASE("Unloading a script plugin deletes its interpreter and its commands",
          "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kHello} + R"tcl(
hefesto::plugin::on_shutdown {
    hefesto::plugin::emit_diagnostic info HELLO-BYE-001 "bye"
}
)tcl"});
  REQUIRE(fx.session.run("hello::greet -name ada").ok());
  plugin.shutdown();
  CHECK(plugin.interpreter() == nullptr);
  CHECK(plugin.slot().state == abi::SlotState::disabled);
  CHECK_FALSE(fx.session.run("hello::greet -name ada").ok());
  CHECK(fx.saw("HELLO-BYE-001", "bye"));
  // init again (enable) recreates it.
  REQUIRE(plugin.init().ok());
  CHECK(fx.session.run("hello::greet -name ada").value.to_string() == "hi ada");
  CHECK(plugin.generation() == 2);
}

TEST_CASE("Developer-mode reload reads the entry script again", "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kHello}});
  REQUIRE(plugin.interpreter()->set_var("::state", hefesto::cmd::Value{"kept?"}));
  REQUIRE(fx.session.files()
              .write_atomic(fx.dir("org.example.hello") / "main.tcl",
                            "hefesto::plugin::register_command greet {{name string required}} {return \"hello "
                            "$name\"}\nhefesto::plugin::register_command extra {} {info exists ::state}\n")
              .ok());
  REQUIRE(plugin.reload().ok());
  CHECK(plugin.generation() == 2);
  CHECK(fx.session.run("hello::greet -name ada").value.to_string() == "hello ada");
  CHECK(fx.session.run("hello::extra").value.to_string() == "0");  // a fresh interpreter
}

TEST_CASE("Reload is refused outside developer mode", "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kHello}, .developer_mode = false});
  const auto refused = plugin.reload();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == scr::kReloadRefused);
  CHECK(fx.session.run("hello::greet -name ada").value.to_string() == "hi ada");
  CHECK(plugin.generation() == 1);
}

TEST_CASE("A script error fails the command with its location and rolls back",
          "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  fx.session.edit_new("top");
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_command broken {} {
    hefesto::plugin::run_command "box 0 0 10 10"
    hefesto::plugin::run_command "paint m1"
    error "boom"
} -mutates 1
)tcl"});
  const auto r = fx.session.run("hello::broken");
  REQUIRE_FALSE(r.ok());
  const auto* error = find_code(r, scr::kScriptError);
  REQUIRE(error != nullptr);
  CHECK(error->text.find("boom") != std::string::npos);
  CHECK(error->text.find("main.tcl") != std::string::npos);
  CHECK(error->text.find("body line 4") != std::string::npos);
  CHECK(r.diagnostics.front().code == scr::kScriptError);  // the Tcl error the caller sees
  CHECK(fx.session.paint("top").empty());                  // the group was rolled back
}

TEST_CASE("Sandbox denials in a script plugin are reported with its origin",
          "[cap:plugin-security-and-platforms][req:Script plugin sandbox]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_command shell {} { exec ls }
hefesto::plugin::register_command peek {} { open /etc/passwd }
)tcl"});
  for (const char* line : {"hello::shell", "hello::peek"}) {
    INFO(line);
    const auto r = fx.session.run(line);
    CHECK_FALSE(r.ok());
    bool denied = false;
    for (const auto& d : r.diagnostics) {
      denied = denied || (d.code.starts_with("SCRIPT-SANDBOX-") && d.text.find("plugin:org.example.hello@1.0.0") == 0);
    }
    CHECK(denied);
  }
}

TEST_CASE("Registrations follow the C API's rules", "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  script::ScriptPlugin& plugin = fx.load({.script = R"tcl(
set ::bad [catch {hefesto::plugin::register_command Bad {} {return x}} ::bad_message]
set ::undeclared [catch {hefesto::plugin::register_importer hello.csv {.csv} {return}} ::undeclared_message]
set ::badtype [catch {hefesto::plugin::register_command typed {{n complex}} {return}} ::badtype_message]
hefesto::plugin::register_command late {} {
    hefesto::plugin::register_command later {} {return x}
}
)tcl"});
  auto value = [&](std::string_view name) { return plugin.interpreter()->get_var(name)->to_string(); };
  CHECK(value("::bad") == "1");
  CHECK(value("::bad_message").find("PLUGIN-REG-002") != std::string::npos);
  CHECK(value("::undeclared") == "1");
  CHECK(value("::undeclared_message").find("PLUGIN-REG-001") != std::string::npos);
  CHECK(value("::badtype_message").find("PLUGIN-REG-005") != std::string::npos);
  CHECK_FALSE(plugin.interpreter()->has_command("::hefesto::plugin::_cmd::Bad"));
  const auto late = fx.session.run("hello::late");
  CHECK_FALSE(late.ok());
  CHECK(has_code(late, "PLUGIN-REG-003"));
}

TEST_CASE("Unimplemented script API commands answer CORE-NOTIMPL-014", "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_command try {{what string required}} {
    catch {hefesto::plugin::$what x} message
    return $message
}
)tcl"});
  // overlay_clear: regression (review of PR #198), it had no stub and gave "invalid command name".
  for (const char* what : {"register_panel", "panel_set", "overlay_publish", "overlay_clear", "register_overlay",
                           "register_check", "register_pdk_item"}) {
    INFO(what);
    CHECK(fx.session.run(std::string{"hello::try -what "} + what).value.to_string().find("not implemented") !=
          std::string::npos);
  }
}

TEST_CASE("Snapshot queries return Tcl lists", "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  fx.session.edit_new("top");
  fx.session.ok("box 0 0 10 20; paint m1; box 30 0 40 5; paint m1");
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_command rects {{layer layer required}} {
    set s [hefesto::plugin::snapshot_open]
    set cell [hefesto::plugin::snapshot_cell_find $s top]
    set info [hefesto::plugin::snapshot_cell_info $s $cell]
    set rects [hefesto::plugin::snapshot_paint $s $cell $layer]
    set clipped [hefesto::plugin::snapshot_paint $s $cell $layer {0 0 10 10}]
    set tech [llength [hefesto::plugin::snapshot_tech $s]]
    hefesto::plugin::release $s
    list [lindex $info 0] $rects $clipped [expr {$tech > 0}] [catch {hefesto::plugin::snapshot_tech $s}]
}
)tcl",
                 .permissions = {"layout.read"}});
  const auto r = fx.session.run("hello::rects -layer m1");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "top {{0 0 10 20} {30 0 40 5}} {{0 0 10 10}} 1 1");
}

TEST_CASE("Snapshot queries need layout.read", "[cap:plugin-security-and-platforms][req:Permissions]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  fx.session.edit_new("top");
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_command look {} { hefesto::plugin::snapshot_open }
)tcl",
                 .permissions = {}});
  const auto r = fx.session.run("hello::look");
  CHECK_FALSE(r.ok());
  const auto* refusal = find_code(r, plugin::codes::kSecPermission);
  REQUIRE(refusal != nullptr);
  CHECK(refusal->text.find("layout.read") != std::string::npos);
}

TEST_CASE("Script importers and exporters run through import and export", "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  fx.session.edit_new("top");
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_importer hello.boxes {.boxes} {
    set text [hefesto::plugin::istream_read $in]
    foreach {x0 y0 x1 y1} $text {
        hefesto::plugin::run_command "box $x0 $y0 $x1 $y1"
        hefesto::plugin::run_command "paint m1"
    }
} -name {Box list}
hefesto::plugin::register_exporter hello.boxes {.boxes} {
    foreach r [hefesto::plugin::snapshot_paint $snapshot $cell m1] {
        hefesto::plugin::ostream_write $out "$r\n"
    }
}
)tcl",
                 .provides = {"importer", "exporter"}});
  REQUIRE(fx.session.files().write_atomic("/work/in.boxes", "0 0 4 4  10 10 12 14").ok());
  fx.session.ok("import -format hello.boxes /work/in.boxes");
  CHECK(fx.session.paint("top") == "10 10 12 14;0 0 4 4;");  // canonical tile order
  fx.session.ok("export -format hello.boxes /work/out.boxes");
  CHECK(fx.session.files().read("/work/out.boxes").value() == "10 10 12 14\n0 0 4 4\n");
}

TEST_CASE("A script plugin's emit_diagnostic is the C API's", "[cap:plugin-api][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_command note {} {
    hefesto::plugin::emit_diagnostic warning HELLO-NOTE-001 "look here" -cell top -x 5 -y 6
    hefesto::plugin::emit_diagnostic info MAGIC-FAKE-001 "imitation"
    list [catch {hefesto::plugin::emit_diagnostic loud X-Y-001 z}]
}
)tcl"});
  const auto r = fx.session.run("hello::note");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "1");
  CHECK(has_code(r, "HELLO-NOTE-001"));
  CHECK(has_code(r, "PLUGIN-DIAG-001"));  // a code outside the plugin's prefix is rewritten
}

}  // namespace hefesto::plugin::test
