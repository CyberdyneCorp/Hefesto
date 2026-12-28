// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The reliability scaffold (openspec/changes/m10-reliability tasks 2.1,
// 2.2) and `emrules` (task 3.6): the codes, the CORE-NOTIMPL-017 stubs, the
// registration by exact name only, help, and the commands on a session.
//
// Owner: SCAFFOLD; `emrules` cases by RULES.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>
#include <vector>

#include "fixture.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/reliability/cmd/commands.hpp"
#include "hefesto/reliability/devcur/devcur.hpp"
#include "hefesto/reliability/em/run.hpp"
#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/reliability/signoff/signoff.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/reliability/vis/vis.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace rel = hefesto::reliability;
namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;
using hefesto::test::rel::env;

#define SCAFFOLD "[m10-reliability][scaffold]"
#define AUTHORING "[cap:reliability-em-rules][req:Rule file authoring and inspection]"

namespace {

struct Harness {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  diag::CollectingSink printed;

  Harness() {
    REQUIRE(cmd::register_all_commands(registry));
    editor.technology = env().technology;
    dispatcher.set_editor(&editor);
    dispatcher.add_sink(printed);
  }

  cmd::CommandResult run(std::string name, std::vector<std::string> args = {}) {
    return dispatcher.execute(cmd::Invocation{std::move(name), std::move(args), cmd::Origin::script, std::nullopt});
  }

  std::vector<std::string> lines() {
    std::vector<std::string> out;
    for (const diag::Diagnostic& d : printed.take()) {
      if (d.code == "REL-CMD-003") {
        out.push_back(d.text);
      }
    }
    return out;
  }
};

std::string first_code(const cmd::CommandResult& r) {
  return r.diagnostics.empty() ? std::string{} : r.diagnostics.front().code;
}

}  // namespace

TEST_CASE("the reliability area's codes are declared with the REL prefix", SCAFFOLD) {
  const auto area = diag::find_code_area("reliability");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "REL");
  CHECK(area->doc == "docs/diagnostics/codes/reliability.md");
  for (const char* code : {"REL-EMR-001", "REL-EMR-020", "REL-IR-003", "REL-IR-020", "REL-EM-010", "REL-VIS-001",
                           "REL-LIMIT-008", "REL-NET-001", "REL-CMD-003"}) {
    INFO(code);
    CHECK(diag::find_code(code).has_value());
  }
  CHECK(diag::find_code("CORE-NOTIMPL-017").has_value());
  CHECK(diag::find_code("CORE-NOTIMPL-015") == std::nullopt);  // reserved by the m12-plowing plan
  // CORE-NOTIMPL-016 is m10-diff-collab's.
}

TEST_CASE("irdrop, emcheck and emrules are registered by exact name only", SCAFFOLD) {
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  for (const std::string_view name : {"irdrop", "emcheck", "emrules"}) {
    INFO(name);
    CHECK(registry.find(name, cmd::kScriptClient) != nullptr);
    CHECK(registry.find(name, cmd::kLayoutClient) == nullptr);
    CHECK(registry.resolve(name, cmd::kLayoutClient).spec == registry.find(name, cmd::kScriptClient));
  }
}

TEST_CASE("no existing command abbreviation changes, in either lookup mode", SCAFFOLD) {
  // Every prefix of every command name resolves as it did before the three
  // reliability commands were registered (both NameLookup modes; the
  // magic-compat setting selects between them for typed lines).
  cmd::CommandRegistry with;
  REQUIRE(cmd::register_all_commands(with));
  cmd::CommandRegistry without;
  REQUIRE(cmd::register_all_commands(without));
  for (const std::string_view name : {"irdrop", "emcheck", "emrules"}) {
    REQUIRE(without.remove(name, cmd::kScriptClient));
  }
  for (const std::string& name : without.names()) {
    for (std::size_t n = 1; n <= name.size(); ++n) {
      const std::string prefix = name.substr(0, n);
      for (const auto mode : {cmd::NameLookup::abbreviated, cmd::NameLookup::exact}) {
        for (const std::string& client : without.clients()) {
          if (client.starts_with('*')) {
            continue;  // hidden tables are never a window's client
          }
          const auto a = without.resolve(prefix, client, true, mode);
          const auto b = with.resolve(prefix, client, true, mode);
          INFO(prefix << " in " << client);
          CHECK(a.status == b.status);
          if (a.status == cmd::LookupStatus::found && b.spec != nullptr) {
            CHECK(a.spec->name == b.spec->name);
          }
        }
      }
    }
  }
}

TEST_CASE("help describes each reliability command", SCAFFOLD) {
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  CHECK(cmd::CommandRegistry::help_string(*registry.find("irdrop")).starts_with("irdrop [-net <name>"));
  CHECK(cmd::CommandRegistry::help_string(*registry.find("emcheck")).starts_with("emcheck [-net <name>]"));
  CHECK(cmd::CommandRegistry::help_string(*registry.find("emrules")) ==
        "emrules [show|validate <file>|export <file>]");
  Harness h;
  const cmd::CommandResult help = h.run("help", {"emrules"});
  CHECK(help.ok());
}

TEST_CASE("irdrop and emcheck run since round 2 (no edit cell: REL-NET-001)", SCAFFOLD) {
  Harness h;
  CHECK(first_code(h.run("irdrop")) == "REL-NET-001");
  CHECK(first_code(h.run("emcheck", {"-supplies"})) == "REL-NET-001");
}

TEST_CASE("the area-contract stubs of round 3 answer CORE-NOTIMPL-017; the round 2 ones are implemented",
          SCAFFOLD) {
  hefesto::editor::EditorState editor;
  platform::MemoryFileSystem fs;
  diag::CollectingSink sink;
  CHECK(rel::run_irdrop({}, editor, fs, sink, {}).error().code == "REL-NET-001");
  CHECK(rel::run_emcheck({}, editor, fs, sink, {}).error().code == "REL-NET-001");
  CHECK(rel::read_run(fs, "/r").error().code == "REL-VIS-003");
  CHECK(rel::parse_device_current_map("{}").error().code == "REL-DEVCUR-001");
  CHECK(rel::datasets(rel::StoredRun{}).error().code == "CORE-NOTIMPL-017");
  CHECK(rel::register_signoff_item().error().code == "CORE-NOTIMPL-017");
}

TEST_CASE("emrules show prints the bundled sg13g2 rules", AUTHORING) {
  // rel.tech is named `reltest`; `emrules` reads the bundled file of the
  // technology's name, so a project override stands in here.
  Harness h;
  const std::string text{*rel::bundled_rule_file("sg13g2")};
  REQUIRE(h.services.files().write_atomic("reliability/em-rules.json", text).ok());
  REQUIRE(h.run("emrules", {"show"}).ok());
  const auto lines = h.lines();
  REQUIRE(lines.size() == 19);
  CHECK(lines[3] == "JMAXM2 wire metal2 avg/any perWidth 2@105");
  REQUIRE(h.run("emrules").ok());
  CHECK(h.lines() == lines);
}

TEST_CASE("emrules with no applicable file reports REL-EMR-020", AUTHORING) {
  Harness h;
  REQUIRE(h.run("emrules").ok());
  bool warned = false;
  for (const diag::Diagnostic& d : h.printed.take()) {
    warned = warned || d.code == "REL-EMR-020";
  }
  CHECK(warned);
}

TEST_CASE("emrules validate and export", AUTHORING) {
  Harness h;
  const std::string text{*rel::bundled_rule_file("gf180mcuD")};
  REQUIRE(h.services.files().write_atomic("/in/rules.json", text).ok());
  const cmd::CommandResult valid = h.run("emrules", {"validate", "/in/rules.json"});
  REQUIRE(valid.ok());
  CHECK(valid.value.to_string() == "10");
  REQUIRE(h.services.files().write_atomic("/in/bad.json", "{").ok());
  CHECK(first_code(h.run("emrules", {"validate", "/in/bad.json"})) == "REL-EMR-001");
  CHECK(first_code(h.run("emrules", {"validate", "/in/missing.json"})) == "REL-CMD-002");
  REQUIRE(h.services.files().write_atomic("reliability/em-rules.json", text).ok());
  REQUIRE(h.run("emrules", {"export", "/out/copy.json"}).ok());
  auto copy = h.services.files().read("/out/copy.json");
  REQUIRE(copy.ok());
  CHECK(copy.value() == text);
  CHECK(first_code(h.run("emrules", {"bogus"})) == "REL-CMD-001");
  CHECK(first_code(h.run("emrules", {"validate"})) == "REL-CMD-001");
}
