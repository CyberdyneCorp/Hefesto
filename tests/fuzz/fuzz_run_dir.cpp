// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the run-directory and Hefesto data files the RUN
// workstream reads (capability digital-flow-run "Run directory layout",
// "Reproducibility record", "Hefesto data of a design", "Flow input limits";
// openspec/changes/m10-digital-flow design.md D17, tasks.md 9.11). The first
// byte picks the file; the rest is its content, read from an in-memory file
// system under small limits:
//   0 resolved.json   (snapshot flags)       1 state_out.json (watcher metrics)
//   2 metrics.json    (snapshot, status)     3 hefesto-run.json (round trip)
//   4 digital.json    (round trip)           5 process.json   (round trip)
//   6 a configuration text through input hashing (dir:: globs)
// Every parse that succeeds must write text that parses to the same value.
// Seeds: corpus/fuzz_run_dir/ (hand-made files of each kind).
//
// Owner: RUN.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/digital/run/progress.hpp"
#include "hefesto/digital/run/records.hpp"
#include "hefesto/digital/run/status.hpp"
#include "hefesto/platform/file_system.hpp"

namespace {

namespace run = hefesto::digital::run;
using hefesto::platform::MemoryFileSystem;
using hefesto::platform::Path;

void check(bool condition) {
  if (!condition) {
    std::abort();
  }
}

run::RunLimits small_limits() {
  run::RunLimits limits;
  limits.run_json_bytes = 256 * 1024;
  limits.process_json_bytes = 4 * 1024;
  limits.step_dirs = 64;
  limits.input_files = 256;
  limits.metrics = 1024;
  return limits;
}

const Path kRun{"/d/runs/RUN_1"};

void snapshot_case(const std::string& text, const char* file) {
  MemoryFileSystem fs;
  (void)fs.write_atomic(kRun / file, text);
  (void)fs.write_atomic(kRun / "01-verilator-lint" / "state_out.json", "{\"metrics\": {}}");
  auto snap = run::take_snapshot(fs, kRun, small_limits());
  if (snap.ok()) {
    const run::RunProgress p = run::read_progress(snap.value(), run::bundled_steps("3.0.17", "Classic"));
    check(!p.fraction || (*p.fraction >= 0.0 && *p.fraction <= 1.0));
    (void)run::classify(std::nullopt, snap.value(), false);
  }
}

void watcher_case(const std::string& text) {
  MemoryFileSystem fs;
  (void)fs.write_atomic(kRun / "07-checker-yosysunmappedcells" / "state_out.json", text);
  (void)fs.write_atomic(kRun / "flow.log", text);
  (void)fs.write_atomic(kRun / "warning.log", text);
  run::ManualPacer pacer;
  run::RunWatcher watcher{fs, pacer, kRun, run::bundled_steps("3.0.17", "Classic"), {}, small_limits()};
  const run::WatchUpdate u = watcher.poll();
  check(u.log_tail.size() <= small_limits().log_tail_bytes);
  check(u.metrics.size() <= small_limits().metrics);
}

void record_case(const std::string& text) {
  auto parsed = run::parse_record(text, small_limits());
  if (!parsed.ok()) {
    return;
  }
  const std::string written = run::record_json(parsed.value());
  auto again = run::parse_record(written);
  check(again.ok());
  check(run::record_json(again.value()) == written);
}

void design_data_case(const std::string& text) {
  auto parsed = run::DesignData::parse(text, small_limits());
  if (!parsed.ok()) {
    return;
  }
  const std::string written = parsed.value().text();
  auto again = run::DesignData::parse(written);
  check(again.ok());
  check(again.value().text() == written);
}

void process_case(const std::string& text) {
  auto parsed = run::parse_process(text, small_limits());
  if (!parsed.ok()) {
    return;
  }
  check(parsed.value().pid > 1 && parsed.value().pgid > 1);
  auto again = run::parse_process(run::process_json(parsed.value()));
  check(again.ok() && again.value() == parsed.value());
}

void inputs_case(const std::string& text) {
  MemoryFileSystem fs;
  for (const char* file : {"/d/src/a.v", "/d/src/b.v", "/d/src/sub/c.v", "/d/.hidden.v", "/out.v"}) {
    (void)fs.write_atomic(Path{file}, "x");
  }
  auto hashes = run::hash_inputs(text, Path{"/d"}, fs, small_limits());
  if (hashes.ok()) {
    check(hashes.value().files.size() <= small_limits().input_files);
    for (const auto& [path, sha] : hashes.value().files) {
      check(!path.starts_with("..") && !path.starts_with("/"));
      check(sha.size() == 64);
    }
  }
  (void)run::step_slug(text);
  (void)run::parse_step_dir(text);
  (void)run::glob_match(text, "spm.v");
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  if (size == 0) {
    return 0;
  }
  const std::string text{hefesto::fuzz::as_text(data + 1, size - 1)};
  switch (data[0] % 7) {
    case 0:
      snapshot_case(text, "resolved.json");
      break;
    case 1:
      watcher_case(text);
      break;
    case 2:
      snapshot_case(text, "final/metrics.json");
      break;
    case 3:
      record_case(text);
      break;
    case 4:
      design_data_case(text);
      break;
    case 5:
      process_case(text);
      break;
    default:
      inputs_case(text);
      break;
  }
  return 0;
}
