// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Viewer state persistence (M9 R11, task 17.2; capability
// simulation-ui-and-crossprobe "Viewer state persistence"):
// `simulations/<testbench>/views.json` round trip, the placeholder of a
// trace whose job is gone, and the crafted-input limits (row R11-SHELL-1).

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/shell/waveform_commands.hpp"
#include "hefesto/shell/waveform_views.hpp"

using namespace hefesto;
using namespace hefesto::shell;

#define PERSIST_REQ "[cap:simulation-ui-and-crossprobe][req:Viewer state persistence]"

namespace {

std::vector<sim::Vector> tran() {
  return {sim::Vector{"time", "time", false, {0.0, 1e-9, 2e-9}, {}},
          sim::Vector{"out", "voltage", false, {0.0, 1.8, 0.0}, {}},
          sim::Vector{"in", "voltage", false, {1.8, 0.0, 1.8}, {}}};
}

ViewerJobs jobs_of(const std::map<std::string, std::vector<sim::Vector>>& plots) {
  ViewerJobs jobs;
  jobs.vectors = [&plots](const std::string& job) -> const std::vector<sim::Vector>* {
    const auto it = plots.find(job);
    return it == plots.end() ? nullptr : &it->second;
  };
  jobs.corner = [](const std::string&) { return std::string{}; };
  return jobs;
}

}  // namespace

TEST_CASE("A viewer's state is saved to views.json and restored", PERSIST_REQ) {
  const std::map<std::string, std::vector<sim::Vector>> plots{{"j1", tran()}, {"j2", tran()}};
  WaveformViewer viewer;
  REQUIRE(view_command(viewer, jobs_of(plots), {"panel", "add", "2"}).ok());
  REQUIRE(view_command(viewer, jobs_of(plots), {"trace", "add", "j1", "tran1", "out"}).ok());
  REQUIRE(view_command(viewer, jobs_of(plots), {"trace", "add", "j2", "tran1", "in", "-panel", "2"}).ok());
  REQUIRE(view_command(viewer, jobs_of(plots), {"axis", "y", "log"}).ok());
  viewer.set_cursor_a(0.5e-9);
  const ViewState state = capture_view_state(viewer);
  CHECK(state.panels == 2);
  REQUIRE(state.traces.size() == 2);
  CHECK(state.traces[1] == ViewTraceState{"j2", "tran1", "in", 1, "db"});

  platform::MemoryFileSystem files;
  REQUIRE(save_view_state(files, "tb_inv", state).ok());
  CHECK(files.exists("simulations/tb_inv/views.json"));
  const auto loaded = load_view_state(files, "tb_inv");
  REQUIRE(loaded.ok());
  REQUIRE(loaded.value());
  CHECK(*loaded.value() == state);

  WaveformViewer reopened;
  CHECK(restore_view_state(reopened, *loaded.value(), jobs_of(plots)) == 0);
  CHECK(reopened.panels() == 2);
  REQUIRE(reopened.size() == 2);
  CHECK(reopened.traces()[1].panel == 1);
  CHECK(reopened.y_log());
  CHECK(reopened.cursor_a() == 0.5e-9);
  CHECK(capture_view_state(reopened) == state);
  CHECK(load_view_state(files, "other").value() == std::nullopt);  // no views.json: nothing to restore
}

TEST_CASE("Deleted job", PERSIST_REQ) {
  // GIVEN a saved view with a trace from job j1, which has since been deleted
  ViewState saved;
  saved.traces.push_back(ViewTraceState{"j1", "tran1", "v(out)", 0, "db"});
  platform::MemoryFileSystem files;
  REQUIRE(save_view_state(files, "tb", saved).ok());
  // WHEN the testbench is reopened
  const auto loaded = load_view_state(files, "tb");
  REQUIRE(loaded.ok());
  REQUIRE(loaded.value());
  const std::map<std::string, std::vector<sim::Vector>> none;
  WaveformViewer viewer;
  CHECK(restore_view_state(viewer, *loaded.value(), jobs_of(none)) == 1);
  // THEN the panel shows the placeholder
  REQUIRE(viewer.size() == 1);
  CHECK(viewer.traces()[0].missing);
  CHECK(viewer.legend(0) == "missing: v(out) [j1]");
  // A vector no longer in its job is a placeholder too; the placeholder is
  // saved again as it was.
  const std::map<std::string, std::vector<sim::Vector>> plots{{"j1", tran()}};
  saved.traces[0].vector = "v(gone)";
  CHECK(restore_view_state(viewer, saved, jobs_of(plots)) == 1);
  CHECK(viewer.legend(0) == "missing: v(gone) [j1]");
  CHECK(capture_view_state(viewer).traces == saved.traces);
}

TEST_CASE("A crafted views.json is refused whole", PERSIST_REQ) {
  CHECK(parse_view_state("{\"panels\": 2, \"traces\": []}").ok());
  const auto refused = [](const std::string& text) {
    const auto state = parse_view_state(text);
    return !state.ok() && state.error().code == "SIM-CMD-014";
  };
  CHECK(refused("not json"));
  CHECK(refused("[]"));
  CHECK(refused("{\"panels\": 0}"));
  CHECK(refused("{\"panels\": 65}"));  // more than kMaxViewPanels
  CHECK(refused("{\"panels\": -1}"));
  CHECK(refused("{\"traces\": [{\"job\": \"j1\", \"plot\": \"tran1\"}]}"));  // no vector
  CHECK(refused("{\"traces\": [{\"job\": \"j1\", \"plot\": \"tran1\", \"vector\": \"x\", \"panel\": 1}]}"));
  CHECK(refused("{\"cursors\": {\"a\": \"left\"}}"));
  CHECK(refused("{\"axes\": {\"range\": [0]}}"));
  // Review fix: an axis scale of another type threw nlohmann's type_error
  // out of parse_view_state (the app aborted on selecting the testbench).
  CHECK(refused("{\"axes\": {\"x\": 1}}"));
  CHECK(refused("{\"axes\": {\"y\": []}}"));
  CHECK(refused("{\"axes\": {\"x\": null}}"));
  std::string many = "{\"traces\": [";
  for (std::size_t i = 0; i <= kMaxViewTraces; ++i) {
    many += std::string{i == 0 ? "" : ","} + "{\"job\":\"j\",\"plot\":\"tran1\",\"vector\":\"v\"}";
  }
  CHECK(refused(many + "]}"));
  CHECK(refused(std::string(kMaxViewsBytes + 1, ' ')));
}

TEST_CASE("Oversized views file", PERSIST_REQ) {
  // The file is read up to the limit; one byte more tells it is too large.
  WaveformViewer viewer;
  (void)viewer.add_missing("j1", "tran1", "v(out)", 0);
  platform::MemoryFileSystem files;
  REQUIRE(files.create_directories("simulations/tb").ok());
  REQUIRE(files.write_atomic("simulations/tb/views.json", "{}" + std::string(kMaxViewsBytes, ' ')).ok());
  const auto loaded = load_view_state(files, "tb");
  REQUIRE_FALSE(loaded.ok());
  CHECK(loaded.error().code == "SIM-CMD-014");
  CHECK(viewer.size() == 1);  // nothing restored: the viewer keeps its traces
  REQUIRE(files.write_atomic("simulations/tb/views.json", "{}" + std::string(kMaxViewsBytes - 2, ' ')).ok());
  CHECK(load_view_state(files, "tb").ok());  // exactly at the limit
}
