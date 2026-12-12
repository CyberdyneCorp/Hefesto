// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-run.json, input hashing, process.json, digital.json and run
// management (openspec/changes/m10-digital-flow tasks 9.7, 9.8; Q-DIGITAL-22, -35).
//
// Owner: RUN.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <limits>
#include <string>

#include "hefesto/digital/run/records.hpp"
#include "hefesto/digital/run/runs.hpp"
#include "run/run_fixture.hpp"

namespace digital = hefesto::digital;
namespace run = hefesto::digital::run;
namespace fs = std::filesystem;
using hefesto::digital::test::read_file;
using hefesto::digital::test::RunWorld;
using hefesto::digital::test::write_file;

TEST_CASE("hefesto-run.json: sorted keys, two spaces, round trip", "[cap:digital-flow-run][req:Reproducibility record]") {
  run::RunRecord r;
  r.hefesto_version = "0.0.1";
  r.tag = "RUN_2026-11-06_14-03-09";
  r.target = "/opt/ll/bin/librelane";
  r.version = "3.0.17";
  r.argv = {"/opt/ll/bin/librelane", "--run-tag", r.tag, "/w/spm/config.yaml"};
  r.pdk = run::PdkChoice{"/pdks", "sky130", "sky130A", "", "0fe599b2", std::string{"8afc8346"}};
  r.config_path = "/w/spm/config.yaml";
  r.config_sha256 = "aa";
  r.inputs.files = {{"src/spm.v", "a1"}};
  r.inputs.skipped = {"../outside.v"};
  r.status = "running";
  r.started = "2026-11-06T14:03:09+00:00";
  const std::string text = run::record_json(r);
  CHECK(text.starts_with("{\n  \"argv\": [\n"));
  CHECK(text.ends_with("}\n"));
  CHECK(text.find("\"hefesto_run\": 1") != std::string::npos);
  CHECK(text.find("\"exit_status\": null") != std::string::npos);
  CHECK(text.find("\"executable\": \"/opt/ll/bin/librelane\"") != std::string::npos);
  CHECK(text.find("\"config\"") < text.find("\"ended\""));  // sorted keys
  auto parsed = run::parse_record(text);
  REQUIRE(parsed.ok());
  CHECK(parsed.value() == r);
  CHECK(run::parse_record("{\"hefesto_run\": 2}").error().code == "DIGITAL-RUN-018");
  CHECK_FALSE(run::parse_record("not json").ok());
  run::RunLimits small;
  small.json_depth = 1;
  CHECK(run::parse_record(text, small).error().code == "DIGITAL-RUN-018");
}

TEST_CASE("Input globs stay in one component and inside the design", "[cap:digital-flow-run][req:Reproducibility record]") {
  RunWorld w;
  write_file(w.design / "src" / "b.v", "b");
  write_file(w.design / "src" / ".hidden.v", "h");
  write_file(w.design / "src" / "sub" / "c.v", "c");
  write_file(w.design / "src" / "impl.sdc", "sdc");
  write_file(w.scratch.dir / "outside.v", "o");
  fs::create_symlink(w.scratch.dir / "outside.v", w.design / "src" / "link.v");
  const std::string config =
      "VERILOG_FILES: dir::src/*.v\nPNR_SDC_FILE: \"dir::src/impl.sdc\"\nEXTRA: [\"dir::../outside.v\", "
      "\"dir::src/sub\"]\nPDN: pdk_dir::libs.tech/x.tcl\nGONE: dir::src/missing.v\n";
  auto hashes = run::hash_inputs(config, w.design, w.fs);
  REQUIRE(hashes.ok());
  std::vector<std::string> files;
  for (const auto& [path, sha] : hashes.value().files) {
    files.push_back(path);
  }
  CHECK(files == std::vector<std::string>{"src/b.v", "src/impl.sdc", "src/spm.v"});
  CHECK(hashes.value().skipped == std::vector<std::string>{"../outside.v", "src/link.v", "src/sub"});
  CHECK(hashes.value().files.at("src/b.v") == "3e23e8160039594a33894f6564e1b1348bbd7a0088d42c4acb73eeaed59c009d");
}

TEST_CASE("Glob matching", "[cap:digital-flow-run][req:Reproducibility record]") {
  CHECK(run::glob_match("*.v", "spm.v"));
  CHECK_FALSE(run::glob_match("*.v", ".spm.v"));
  CHECK(run::glob_match(".*.v", ".spm.v"));
  CHECK(run::glob_match("spm_?.v", "spm_1.v"));
  CHECK(run::glob_match("spm_[0-9].v", "spm_7.v"));
  CHECK_FALSE(run::glob_match("spm_[!0-9].v", "spm_7.v"));
  CHECK(run::glob_match("a[", "a["));
  CHECK_FALSE(run::glob_match("*.v", "spm.vh"));
}

TEST_CASE("Too many inputs", "[cap:digital-flow-run][req:Flow input limits]") {
  RunWorld w;
  for (int i = 0; i < 4; ++i) {
    write_file(w.design / "src" / ("f" + std::to_string(i) + ".v"), "x");
  }
  run::flow_runtime().limits.input_files = 3;  // stands for the 100,000-file limit
  auto refused = w.prepare();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-018");
  CHECK(refused.error().text.find("3 files") != std::string::npos);
  CHECK(w.host->flow_starts() == 0);
  CHECK_FALSE(fs::exists(w.design / "runs"));
  CHECK(run::RunLimits{}.input_files == 100'000);
}

TEST_CASE("Rerun after an input changed", "[cap:digital-flow-run][req:Reproducibility record]") {
  RunWorld w;
  auto first = w.launch();
  REQUIRE(first.ok());
  const std::string tag = first.value().tag;
  REQUIRE(run::finish_run(run::flow_runtime(), w.fs, w.clock, w.design, tag, 0, false).ok());
  const auto record = run::read_record(w.fs, w.design, tag);
  REQUIRE(record.ok());
  CHECK(record.value().inputs.files.contains("src/spm.v"));
  CHECK(record.value().status == "failed");  // exit 0 without final/
  write_file(w.design / "src" / "spm.v", "module spm(input a); endmodule\n");
  run::LaunchOptions rerun;
  rerun.rerun_of = tag;
  w.answer = false;
  w.asked.clear();
  auto refused = w.prepare(rerun);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-011");
  CHECK(refused.error().text.find("input src/spm.v changed") != std::string::npos);
  w.answer = true;
  auto again = w.launch(rerun);
  REQUIRE(again.ok());
  CHECK(again.value().tag == tag + "_2");
  const auto diffs = run::rerun_differences(record.value(), "3.0.17", record.value().pdk.store_commit,
                                            record.value().config_sha256, record.value().inputs);
  CHECK(diffs.empty());
}

TEST_CASE("process.json is bounded and names a process", "[cap:digital-flow-run][req:Hefesto data of a design]") {
  const run::ProcessRecord rec{4242, 4242, "1733400000.123456", "2026-11-06T14:03:09+00:00"};
  const std::string text = run::process_json(rec);
  CHECK(text == "{\n  \"launched\": \"2026-11-06T14:03:09+00:00\",\n  \"pgid\": 4242,\n  \"pid\": 4242,\n"
                "  \"start_time\": \"1733400000.123456\"\n}\n");
  CHECK(run::parse_process(text).value() == rec);
  CHECK_FALSE(run::parse_process("{\"pid\": 1, \"pgid\": 1, \"start_time\": \"x\"}").ok());  // never init's group
  CHECK_FALSE(run::parse_process("{\"pid\": -5, \"pgid\": 4242, \"start_time\": \"x\"}").ok());
  run::RunLimits small;
  small.process_json_bytes = 10;
  CHECK(run::parse_process(text, small).error().code == "DIGITAL-RUN-018");
}

TEST_CASE("Label stored with the design", "[cap:digital-flow-run][req:Hefesto data of a design]") {
  RunWorld w;
  const auto run_dir = w.design / "runs" / "RUN_2026-11-06_14-03-09";
  write_file(run_dir / "flow.log", "x\n");
  write_file(w.design / ".hefesto" / "digital.json", "{\"consent\": true, \"gates\": {\"x\": 1}}\n");
  const auto before = fs::last_write_time(run_dir / "flow.log");
  run::DesignData data = run::DesignData::load(w.fs, w.design);
  data.set_label("RUN_2026-11-06_14-03-09", "baseline");
  data.set_kept("RUN_2026-11-06_14-03-09", true);
  REQUIRE(data.save(w.fs, w.design).ok());
  const std::string text = read_file(w.design / ".hefesto" / "digital.json");
  CHECK(text == "{\n  \"consent\": true,\n  \"gates\": {\n    \"x\": 1\n  },\n  \"kept\": [\n"
                "    \"RUN_2026-11-06_14-03-09\"\n  ],\n  \"labels\": {\n    \"RUN_2026-11-06_14-03-09\": "
                "\"baseline\"\n  }\n}\n");
  CHECK(std::distance(fs::directory_iterator(run_dir), {}) == 1);  // nothing inside the run changed
  const bool unchanged = fs::last_write_time(run_dir / "flow.log") == before;
  CHECK(unchanged);
  write_file(w.design / ".hefesto" / "digital.json", "{broken");
  const run::DesignData fallback = run::DesignData::load(w.fs, w.design);
  CHECK(fallback.notes.size() == 1);
  CHECK(fallback.notes[0].severity == hefesto::diag::Severity::warning);
}

TEST_CASE("Second run on the same design", "[cap:digital-flow-run][req:Run directory management]") {
  RunWorld w;
  w.host->polls_to_exit = -1;
  auto first = w.launch();
  REQUIRE(first.ok());
  auto second = w.prepare();
  REQUIRE_FALSE(second.ok());
  CHECK(second.error().code == "DIGITAL-RUN-006");
  CHECK(second.error().text.find(first.value().tag) != std::string::npos);
  CHECK(w.host->flow_starts() == 1);
}

TEST_CASE("The global run limit", "[cap:digital-flow-run][req:Run directory management]") {
  RunWorld w;
  w.host->polls_to_exit = -1;
  REQUIRE(w.launch().ok());
  RunWorld other;  // another design while the first runs (both share the process-wide runtime)
  run::flow_runtime().set_host(w.host);
  auto refused = other.prepare();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-006");
  other.settings.set(hefesto::app::SettingLayer::user, "flow-run-limit", "2");
  CHECK(other.prepare().ok());
  run::flow_runtime().remove_active(w.design);
}

TEST_CASE("Runs listed newest first; delete and cleanup", "[cap:digital-flow-run][req:Run directory management]") {
  RunWorld w;
  const auto runs = w.design / "runs";
  for (const char* tag : {"RUN_a", "RUN_b", "RUN_c"}) {
    write_file(runs / tag / "flow.log", "x");
  }
  const auto now = fs::file_time_type::clock::now();
  fs::last_write_time(runs / "RUN_a", now - std::chrono::hours{24 * 10});
  fs::last_write_time(runs / "RUN_b", now - std::chrono::hours{24 * 5});
  fs::last_write_time(runs / "RUN_c", now);
  run::DesignData data;
  data.set_kept("RUN_a", true);
  REQUIRE(data.save(w.fs, w.design).ok());
  auto listed = run::list_runs(w.fs, w.design);
  REQUIRE(listed.ok());
  REQUIRE(listed.value().size() == 3);
  CHECK(listed.value()[0].tag == "RUN_c");
  CHECK(listed.value()[2].tag == "RUN_a");
  CHECK(listed.value()[2].kept);
  CHECK(listed.value()[0].status == "unknown");  // started outside Hefesto
  CHECK(run::cleanup_candidates(listed.value(), 3, now) == std::vector<std::string>{"RUN_b"});  // kept is excluded
  // Q-DIGITAL-74: a huge age is clamped, never overflows the file clock into "everything is old".
  CHECK(run::cleanup_candidates(listed.value(), std::numeric_limits<int>::max(), now).empty());
  CHECK(run::cleanup_candidates(listed.value(), run::kMaxCleanupDays, now).empty());
  const auto usage = run::run_disk_usage(w.fs, runs / "RUN_b");
  INFO((usage.ok() ? std::string{} : usage.error().text));
  CHECK(usage.value() == 1);
  fs::create_symlink(w.scratch.dir, runs / "RUN_b" / "link");
  write_file(w.design / ".hefesto" / "runs" / "RUN_b" / "process.json", "{}");
  const auto deleted = run::delete_run(w.fs, w.design, "RUN_b");
  INFO((deleted.ok() ? std::string{} : deleted.error().text));
  REQUIRE(deleted.ok());
  CHECK_FALSE(fs::exists(runs / "RUN_b"));
  CHECK_FALSE(fs::exists(w.design / ".hefesto" / "runs" / "RUN_b"));
  CHECK(fs::exists(w.design / "config.yaml"));
  CHECK_FALSE(run::delete_run(w.fs, w.design, "../spm").ok());
  run::RunLimits small;
  small.runs_listed = 1;
  CHECK(run::list_runs(w.fs, w.design, small).error().code == "DIGITAL-RUN-018");
}
