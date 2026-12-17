// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `signoff` command (openspec/changes/m13-tapeout-signoff tasks.md 14.1;
// design D3 CMD, Q-TAPEOUT-56, -62, -67, -191, -197): one test per subcommand and
// per argument error, through the dispatcher on an in-memory file system.
//
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "../round2_fixture.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "hefesto/tapeout/signoff/cmd/support.hpp"

using namespace signoff_test;
namespace cmd = hefesto::cmd;

namespace {

struct Console {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  Console() {
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    REQUIRE(services.files().create_directories("/p").ok());
  }

  cmd::CommandResult signoff(std::vector<std::string> args) {
    cmd::Invocation inv;
    inv.name = "signoff";
    inv.args = std::move(args);
    return dispatcher->execute(inv);
  }

  void write(const std::string& path, const std::string& text) { REQUIRE(services.files().write_atomic(path, text).ok()); }
};

std::string first_code(const cmd::CommandResult& r) { return r.diagnostics.empty() ? std::string{} : r.diagnostics.front().code; }

const cmd::Value::List& as_list(const cmd::Value& v) { return std::get<cmd::Value::List>(v.data()); }

std::string lyrdb(std::string_view top, int markers) {
  std::string items;
  for (int i = 0; i < markers; ++i) {
    items += "<item><category>'m1.1'</category><cell>" + std::string{top} +
             "</cell><values><value>box: (0,0;1,1)</value></values></item>";
  }
  return "<report-database><top-cell>" + std::string{top} + "</top-cell><categories><category><name>m1.1</name>"
         "</category></categories><items>" + items + "</items></report-database>";
}

}  // namespace

TEST_CASE("signoff run, status, list, report and delete", "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  Console c;
  c.write("/p/top.gds", text_of(one_rect_gds()));
  const auto run = c.signoff({"run", "-profile", "generic-sky130", "-out", "/p/signoff", "/p/top.gds"});
  REQUIRE(run.ok());
  const auto& words = as_list(run.value);
  REQUIRE(words.size() == 3);
  const std::string id = words[0].to_string();
  CHECK(words[1].to_string() == "not-ready");  // no PDK technology: engine items are not-run
  CHECK(c.services.files().exists("/p/signoff/" + id + "/profile.json"));
  const auto status = c.signoff({"status", "-out", "/p/signoff"});
  REQUIRE(status.ok());
  CHECK(as_list(status.value)[0].to_string() == "not-ready");
  CHECK(as_list(status.value)[1].to_string() == words[2].to_string());
  CHECK(c.signoff({"status", id, "-out", "/p/signoff"}).ok());
  const auto listed = c.signoff({"list", "-out", "/p/signoff"});
  REQUIRE(listed.ok());
  CHECK(listed.value.to_string() == id);
  const auto report = c.signoff({"report", id, "-out", "/p/signoff"});
  REQUIRE(report.ok());
  CHECK(as_list(report.value).size() == 3);
  REQUIRE(c.signoff({"delete", id, "-out", "/p/signoff"}).ok());
  CHECK_FALSE(c.services.files().exists("/p/signoff/" + id + "/results.json"));
  CHECK(first_code(c.signoff({"delete", id, "-out", "/p/signoff"})) == "TAPEOUT-SIGNOFF-603");
  CHECK(first_code(c.signoff({"status", "-out", "/p/none"})) == "TAPEOUT-SIGNOFF-603");
}

TEST_CASE("Unknown profile", "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  Console c;
  c.write("/p/top.gds", text_of(one_rect_gds()));
  const auto r = c.signoff({"run", "-profile", "no-such-profile", "-out", "/p/signoff", "/p/top.gds"});
  CHECK_FALSE(r.ok());
  CHECK(first_code(r) == "TAPEOUT-SIGNOFF-001");
  CHECK_FALSE(c.services.files().exists("/p/signoff"));
}

TEST_CASE("signoff profiles lists the generic profiles and run reads a profile file",
          "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  Console c;
  const auto profiles = c.signoff({"profiles"});
  REQUIRE(profiles.ok());
  // The generic profiles, then the built-in program profiles (Q-TAPEOUT-320).
  CHECK(profiles.value.to_string().starts_with("generic-gf180mcu generic-ihp-sg13g2 generic-sky130 "));
  CHECK(profiles.value.to_string().find(" tinytapeout-sky130A ") != std::string::npos);
  CHECK(profiles.value.to_string().ends_with(" waferspace-gf180mcu"));
  c.write("/p/top.gds", text_of(one_rect_gds()));
  c.write("/p/mine.json", R"({"id": "mine", "version": 3, "pdk": {"family": "sky130", "variants": ["sky130A"]},
                              "checks": [{"id": "top-cell"}]})");
  const auto run = c.signoff({"run", "-profile", "/p/mine.json", "-out", "/p/signoff", "/p/top.gds"});
  REQUIRE(run.ok());
  // Items 1-8 only: all pass or are not-applicable, except the layer item,
  // not-run without the PDK's .lyp.
  CHECK(as_list(run.value)[1].to_string() == "not-ready");
  CHECK(as_list(run.value)[2].to_string() == "layers");
}

TEST_CASE("signoff waive and unwaive keep the store and the reports in step",
          "[cap:tapeout-signoff-checklist][req:Waivers]") {
  Console c;
  c.write("/p/top.gds", text_of(one_rect_gds()));
  c.write("/p/mine.json", R"({"id": "mine", "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A"]},
                              "checks": [{"id": "top-cell"}, {"id": "density"}]})");
  REQUIRE(c.signoff({"run", "-profile", "/p/mine.json", "-out", "/p/s", "/p/top.gds"}).ok());
  CHECK(first_code(c.signoff({"waive", "density", "-out", "/p/s"})) == "TAPEOUT-SIGNOFF-601");  // no -reason
  CHECK(first_code(c.signoff({"waive", "nope", "-reason", "x", "-out", "/p/s"})) == "TAPEOUT-SIGNOFF-505");
  CHECK(first_code(c.signoff({"waive", "density", "-marker", "3", "-reason", "x", "-out", "/p/s"})) ==
        "TAPEOUT-SIGNOFF-601");  // the item has no marker 3
  const auto waived = c.signoff({"waive", "density", "-reason", "not in this build", "-out", "/p/s"});
  REQUIRE(waived.ok());
  const std::string waiver = waived.value.to_string();
  CHECK(waiver.size() == 16);
  CHECK(c.services.files().exists("/p/s/waivers.json"));
  // density is not-run, never covered by a waiver: still not ready.
  CHECK(as_list(c.signoff({"status", "-out", "/p/s"}).value)[0].to_string() == "not-ready");
  REQUIRE(c.signoff({"unwaive", waiver, "-out", "/p/s"}).ok());
  CHECK(first_code(c.signoff({"unwaive", waiver, "-out", "/p/s"})) == "TAPEOUT-SIGNOFF-506");
}

TEST_CASE("signoff attach applies a matching report and refuses a foreign one",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  Console c;
  c.write("/p/top.gds", text_of(one_rect_gds()));
  REQUIRE(c.signoff({"run", "-profile", "generic-sky130", "-out", "/p/s", "/p/top.gds"}).ok());
  const auto stored = so::load_run(c.services.files(), "/p/s", std::nullopt);
  REQUIRE(stored.ok());
  c.write("/w/core.lyrdb", lyrdb("core", 1));
  const auto refused = c.signoff({"attach", "klayout:sky130-feol", "/w/core.lyrdb", "-out", "/p/s"});
  CHECK(first_code(refused) == "TAPEOUT-SIGNOFF-316");
  c.write("/w/top.lyrdb", lyrdb("top", 2));
  c.write("/w/top.lyrdb.meta.json", "{\"schema\":1,\"input_sha256\":\"" + stored.value().run.key.input_sha256 +
                                        "\",\"input_size\":1}");
  const auto attached = c.signoff({"attach", "klayout:sky130-feol", "/w/top.lyrdb", "-out", "/p/s"});
  REQUIRE(attached.ok());
  CHECK(attached.value.to_string() == "matched by input hash");
  const auto after = so::load_run(c.services.files(), "/p/s", std::nullopt);
  REQUIRE(after.ok());
  for (const auto& item : after.value().run.items) {
    if (item.id == "klayout:sky130-feol") {
      CHECK(item.result == so::Result::fail);
      CHECK(item.markers.size() == 2);
    }
  }
}

// Q-TAPEOUT-324: `signoff panel` opens the host's Sign-off panel (Window >
// Sign-off and the DRC panel's Sign-off row run it); a host without one
// (hefesto-cli, headless scripts) answers PLATFORM-UNSUPPORTED-001. Native: the
// same in both magic-compat modes.
TEST_CASE("signoff panel opens the host's Sign-off panel or says the host has none",
          "[cap:tapeout-signoff-checklist][req:Sign-off panel]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Console c;
    c.project.compat.magic_compat = compat;
    so::set_signoff_host(nullptr);
    CHECK(first_code(c.signoff({"panel"})) == "PLATFORM-UNSUPPORTED-001");
    CHECK(first_code(c.signoff({"panel", "extra"})) == "TAPEOUT-SIGNOFF-601");
    int opened = 0;
    so::SignoffHost host;
    host.open_panel = [&opened] { ++opened; };
    so::set_signoff_host(&host);
    CHECK(c.signoff({"panel"}).ok());
    CHECK(opened == 1);
    so::set_signoff_host(nullptr);
  }
}

TEST_CASE("signoff argument errors", "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  Console c;
  CHECK(first_code(c.signoff({})) == "CMD-USAGE-001");
  CHECK(first_code(c.signoff({"frobnicate"})) == "CMD-USAGE-001");
  CHECK(first_code(c.signoff({"run"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"run", "a.gds", "b.gds"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"run", "-bogus", "x", "a.gds"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"run", "a.gds", "-profile"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"report"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"attach", "only-item"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"unwaive"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"delete"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"list", "extra"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"profiles", "extra"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"status", "a", "b"})) == "TAPEOUT-SIGNOFF-601");
  CHECK(first_code(c.signoff({"delete", "../x"})) == "TAPEOUT-SIGNOFF-603");
  CHECK(first_code(c.signoff({"run", "-out", "/p/s", "/p/missing.gds"})) == "TAPEOUT-SIGNOFF-013");
  std::vector<std::string> many(65, "x");
  many.front() = "list";
  CHECK(first_code(c.signoff(many)) == "TAPEOUT-SIGNOFF-602");
  CHECK(first_code(c.signoff({"report", std::string(4097, 'r')})) == "TAPEOUT-SIGNOFF-602");
  CHECK(so::parse_signoff_arguments({"report", std::string(4096, 'r')}).ok());
}

TEST_CASE("signoff delete removes a symbolic link in the run folder without following it",
          "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  namespace stdfs = std::filesystem;
  const stdfs::path root = stdfs::temp_directory_path() / ("hefesto-signoff-delete-" + std::to_string(::getpid()));
  stdfs::remove_all(root);
  const stdfs::path outside = root / "outside";
  const stdfs::path run = root / "signoff" / "20260101-000000-abcd";
  stdfs::create_directories(outside / "deep");
  stdfs::create_directories(run);
  std::ofstream(outside / "keep.txt") << "keep";
  std::ofstream(outside / "deep" / "keep.txt") << "keep";
  std::ofstream(run / "results.json") << "{}";
  stdfs::create_directory_symlink(outside, run / "link");
  stdfs::create_directory_symlink(outside, root / "signoff" / "20260101-000001-abcd");
  std::ofstream(outside / "results.json") << "{}";  // the linked run folder passes the results.json check
  platform::LocalFileSystem files;
  REQUIRE(so::delete_run(files, root / "signoff", "20260101-000000-abcd").ok());
  CHECK_FALSE(stdfs::exists(run));
  REQUIRE(so::delete_run(files, root / "signoff", "20260101-000001-abcd").ok());
  CHECK_FALSE(stdfs::exists(stdfs::symlink_status(root / "signoff" / "20260101-000001-abcd")));
  CHECK(stdfs::exists(outside / "keep.txt"));
  CHECK(stdfs::exists(outside / "deep" / "keep.txt"));
  CHECK(stdfs::exists(outside / "results.json"));
  stdfs::remove_all(root);
}

namespace {

// A MemoryFileSystem whose writes of a file named `fail_name` (or its
// `.tmp` temporary) fail.
class FailingFiles final : public platform::FileSystem {
 public:
  std::string fail_name;
  platform::MemoryFileSystem inner;

  hefesto::diag::Outcome<std::string> read(const platform::Path& p) override { return inner.read(p); }
  hefesto::diag::Status write_atomic(const platform::Path& p, std::string_view data) override {
    if (!fail_name.empty() && (p.filename() == fail_name || p.filename() == fail_name + ".tmp")) {
      return hefesto::diag::make("PLATFORM-IO-001", "cannot write " + p.generic_string() + ": No space left on device");
    }
    return inner.write_atomic(p, data);
  }
  hefesto::diag::Status append(const platform::Path& p, std::string_view data) override { return inner.append(p, data); }
  bool exists(const platform::Path& p) override { return inner.exists(p); }
  hefesto::diag::Outcome<std::uint64_t> size(const platform::Path& p) override { return inner.size(p); }
  hefesto::diag::Outcome<std::vector<platform::Path>> list(const platform::Path& d) override { return inner.list(d); }
  hefesto::diag::Status create_directories(const platform::Path& d) override { return inner.create_directories(d); }
  hefesto::diag::Status rename(const platform::Path& a, const platform::Path& b) override { return inner.rename(a, b); }
  hefesto::diag::Status remove(const platform::Path& p) override { return inner.remove(p); }
};

bool has_code(const cmd::CommandResult& r, std::string_view code) {
  return std::any_of(r.diagnostics.begin(), r.diagnostics.end(), [code](const auto& d) { return d.code == code; });
}

}  // namespace

TEST_CASE("report writes that fail after a run or a waiver change are reported, not dropped",
          "[cap:tapeout-signoff-checklist][req:Waivers]") {
  platform::PortableServices portable{platform::PortableOptions{{}, {}, true, true}};
  const platform::PlatformServices view = portable.view();
  FailingFiles files;
  const platform::PlatformServices services{files,          view.pdks,  view.autosave, view.clock,
                                            view.logger,    view.tasks, view.processes, view.workers};
  REQUIRE(files.write_atomic("/p/top.gds", text_of(one_rect_gds())).ok());
  REQUIRE(files.write_atomic("/p/mine.json", R"({"id": "mine", "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A"]},
                              "checks": [{"id": "top-cell"}, {"id": "density"}]})").ok());
  so::SignoffArguments args;
  args.subcommand = "run";
  args.positional = {"/p/top.gds"};
  args.profile = "/p/mine.json";
  args.out = "/p/s";
  files.fail_name = "profile.json";
  auto run = so::run_with_arguments(args, services, true);
  REQUIRE(run.ok());
  REQUIRE(run.value().warnings.size() == 1);
  CHECK(run.value().warnings[0].code == "TAPEOUT-SIGNOFF-605");
  CHECK(run.value().warnings[0].severity == hefesto::diag::Severity::warning);
  files.fail_name.clear();
  REQUIRE(so::run_with_arguments(args, services, true).ok());
  // `signoff waive` whose report rewrite fails: the waiver is kept, with a warning.
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  cmd::Dispatcher dispatcher{registry, services, project, script};
  files.fail_name = "results.md";
  cmd::Invocation inv;
  inv.name = "signoff";
  inv.args = {"waive", "density", "-reason", "not in this build", "-out", "/p/s"};
  const auto waived = dispatcher.execute(inv);
  REQUIRE(waived.ok());
  CHECK(has_code(waived, "TAPEOUT-SIGNOFF-605"));
  CHECK(files.exists("/p/s/waivers.json"));
}

