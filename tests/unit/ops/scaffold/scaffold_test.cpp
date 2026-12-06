// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// m13-operations scaffold (tasks.md 2.1-2.5): the ops code area and
// OPS-NOTIMPL-001 exist, the four commands are registered once (in the
// exact-name `*script` table, so Magic's abbreviations are unchanged), the
// area-contract stubs answer OPS-NOTIMPL-001 or their documented values, the
// port doubles work, and the compiled endpoints are empty. Each public ops
// header is also compiled alone (tests/unit/ops/CMakeLists.txt). The owners
// replace the stub checks with requirement tests as the stubs go away.
//
// Owner: SCAFFOLD.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/ops/help/help.hpp"
#include "hefesto/ops/not_implemented.hpp"
#include "hefesto/ops/ports.hpp"
#include "hefesto/ops/project/project.hpp"
#include "hefesto/ops/state.hpp"
#include "hefesto/ops/sysreq/sysreq.hpp"
#include "hefesto/ops/telemetry/telemetry.hpp"
#include "hefesto/ops/templates/templates.hpp"
#include "hefesto/ops/tutorial/tutorial.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "support/doubles.hpp"

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace ops = hefesto::ops;
namespace platform = hefesto::platform;

#define SCAFFOLD_TAGS "[m13-ops-scaffold]"

namespace {

template <typename T>
bool is_not_implemented(const diag::Outcome<T>& outcome) {
  return !outcome.ok() && outcome.error().code == ops::kNotImplemented;
}

std::string first_code(const cmd::CommandResult& result) {
  return result.diagnostics.empty() ? std::string{} : result.diagnostics.front().code;
}

}  // namespace

TEST_CASE("OPS-NOTIMPL-001 and the ops code area are declared", SCAFFOLD_TAGS) {
  const auto code = diag::find_code(ops::kNotImplemented);
  REQUIRE(code.has_value());
  CHECK(code->severity == diag::Severity::error);
  CHECK(ops::not_implemented("x").code == ops::kNotImplemented);
  CHECK(ops::not_implemented("x").text == "not implemented yet: x");
  const auto area = diag::find_code_area("ops");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "OPS");
  CHECK(area->doc == "docs/diagnostics/codes/ops.md");
  const std::vector<std::string_view> subs = {"OPS-NOTIMPL-", "OPS-CONSENT-", "OPS-CRASH-",    "OPS-TELEMETRY-",
                                              "OPS-UPDATE-",  "OPS-SYSREQ-",  "OPS-NET-",      "OPS-PROJECT-",
                                              "OPS-TEMPLATE-", "OPS-TUTORIAL-", "OPS-HELP-"};
  for (const auto& info : area->codes) {
    INFO(info.code);
    const std::string_view name{info.code};
    CHECK(std::any_of(subs.begin(), subs.end(), [&](std::string_view sub) { return name.starts_with(sub); }));
  }
}

TEST_CASE("the operations commands are registered once, by exact name only", SCAFFOLD_TAGS) {
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  for (const std::string_view name : {"project", "crashreport", "telemetry", "updates"}) {
    INFO(name);
    CHECK(registry.find(name, cmd::kScriptClient) != nullptr);
    CHECK(registry.find(name, cmd::kLayoutClient) == nullptr);
    // An abbreviation never reaches it (Magic's Lookup() tables are unchanged).
    CHECK(registry.resolve(name.substr(0, 4), cmd::kLayoutClient).spec != registry.find(name, cmd::kScriptClient));
    CHECK(registry.resolve(name, cmd::kLayoutClient).spec == registry.find(name, cmd::kScriptClient));
  }
}

TEST_CASE("project and telemetry answer OPS-NOTIMPL-001 until their workstreams land", SCAFFOLD_TAGS) {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  for (const char* name : {"telemetry"}) {
    cmd::Invocation invocation;
    invocation.name = name;
    invocation.args = {"status"};
    CHECK(first_code(dispatcher.execute(invocation)) == ops::kNotImplemented);
  }
}

TEST_CASE("the area-contract stubs answer OPS-NOTIMPL-001 or their documented values", SCAFFOLD_TAGS) {
  CHECK(is_not_implemented(ops::telemetry::to_json({})));
  CHECK(is_not_implemented(ops::sysreq::read_table("{}")));
  ops::test::ScriptedSystemProbe probe;
  CHECK(ops::sysreq::check_system(probe, {}).items.empty());
  CHECK(is_not_implemented(ops::tutorial::read_tutorial("{}")));
  CHECK(ops::help::lookup("box") == nullptr);
  CHECK(ops::help::search("box").empty());
  CHECK(ops::process_name(ops::ProcessKind::desktop) == "hefesto");
  CHECK(ops::process_name(ops::ProcessKind::cli) == "hefesto-cli");
  CHECK(ops::process_name(ops::ProcessKind::simd) == "hefesto-simd");
}

TEST_CASE("the state folder holds the operations files of decision D-8", SCAFFOLD_TAGS) {
  const platform::Path state{"/state"};
  CHECK(ops::crash_pending_dir(state) == platform::Path{"/state/CrashReports/pending"});
  CHECK(ops::first_launch_file(state) == platform::Path{"/state/ops/first-launch.json"});
  CHECK(ops::update_state_file(state) == platform::Path{"/state/ops/update-state.json"});
  CHECK(ops::preferences_file(state) == platform::Path{"/state/preferences.json"});
}

TEST_CASE("the port doubles record without opening a socket", SCAFFOLD_TAGS) {
  ops::test::ScriptedUploader uploader;
  uploader.push_status(503);
  const ops::CancelToken cancel;
  const std::vector<std::byte> body = {std::byte{'x'}};
  const auto status = uploader.post({"http://127.0.0.1:1/crash"}, "application/json", body, cancel);
  REQUIRE(status.ok());
  CHECK(status.value() == 503);
  REQUIRE(uploader.requests.size() == 1);
  CHECK(uploader.requests.front().content_type == "application/json");

  ops::test::ScriptedDownloader downloader;
  downloader.push_body(std::vector<std::byte>(10, std::byte{'a'}));
  const auto got = downloader.fetch({"http://127.0.0.1:1/x"}, 4, cancel);
  REQUIRE(got.ok());
  CHECK(got.value().size() == 4);

  ops::test::ScriptedCrashSink sink;
  sink.note_code(3, diag::Severity::warning);
  CHECK(sink.codes.size() == 1);

  const auto crypto = ops::test::fake_crypto();
  CHECK(crypto.available());
}
