// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Round 3 of m10-reliability (tasks 4.3, 5.5, 6.6, 8.7, 8.8): the network
// cache across an edit, `irdrop` and `emcheck` in the background (progress,
// cancellation, one run at a time), REL-IR-11 (byte-identical CSV files
// with 1, 4 and 8 executor threads), EM thread-count independence and the
// `cosim` reading of node voltages (task 9.2).
//
// Owner: IR (shared with EM).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/platform/task_executor.hpp"
#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/reliability/session.hpp"
#include "reliability/em/parallel.hpp"
#include "session_fixture.hpp"

namespace rel = hefesto::reliability;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;
using hefesto::test::relrun::Session;

#define EXTRACTION "[cap:reliability-ir-drop][req:Power-grid network extraction]"
#define SOLVER "[cap:reliability-ir-drop][req:Grid solver]"
#define IRDROP "[cap:reliability-ir-drop][req:The irdrop command]"
#define EMCHECK "[cap:reliability-em-check][req:The emcheck command]"
#define DETERMINISM "[cap:reliability-em-check][req:Determinism]"

namespace {

rel::IrOptions estimate_options() {
  rel::IrOptions o;
  o.project = "/w";
  o.app_storage = "/app";
  o.source = rel::LoadSource::estimate;
  o.nets = {{"VDD", 1.8, std::nullopt, std::nullopt, {}}};
  o.currents = {{"VDD", 2e-3}, {"VSS", 2e-3}};
  return o;
}

rel::IrRun analyse(Session& s) {
  diag::CollectingSink sink;
  auto run = rel::analyse_irdrop(estimate_options(), s.editor, s.files(), sink, {});
  if (!run.ok()) {
    FAIL(run.error().code + " " + run.error().text);
  }
  return run.value();
}

std::string rect(int x0, int y0, int x1, int y1) {
  return "rect " + std::to_string(x0) + " " + std::to_string(y0) + " " + std::to_string(x1) + " " +
         std::to_string(y1) + "\n";
}

/// An n x n ndiff mesh (VDD, `use power` port at the corner (0, 0)): strips
/// 2 wide on a pitch of 10. Above each column an nfet joins the mesh to the
/// VSS spine (`use ground`), so each column carries a load. n = 10 is the
/// layout analogue of MESH10 (RELIABILITY/CASES.md).
std::string mesh_mag(int n) {
  const int top = 10 * (n - 1) + 2;
  std::string diff;
  std::string fet;
  std::string poly;
  for (int k = 0; k < n; ++k) {
    diff += rect(0, 10 * k, top, 10 * k + 2);              // row k
    diff += rect(10 * k, 0, 10 * k + 2, top + 4);          // column k, up to its nfet
    diff += rect(10 * k, top + 6, 10 * k + 2, top + 10);   // its drain
    fet += rect(10 * k, top + 4, 10 * k + 2, top + 6);
    poly += rect(10 * k + 2, top + 4, 10 * k + 4, top + 6);
  }
  diff += rect(0, top + 10, top, top + 12);  // the VSS spine
  return "magic\ntech relrun\ntimestamp 0\n<< ndiff >>\n" + diff + "<< poly >>\n" + poly + "<< nfet >>\n" + fet +
         "<< labels >>\n"
         "flabel ndiff s 0 0 1 2 0 FreeSans 4 0 0 0 VDD\nport 1 nsew power bidirectional\n"
         "flabel ndiff s 0 " +
         std::to_string(top + 10) + " 1 " + std::to_string(top + 12) +
         " 0 FreeSans 4 0 0 0 VSS\nport 2 nsew ground bidirectional\n<< end >>\n";
}

/// A project rule file for the test technology: ndiff wires at `limit`
/// mA/µm.
void project_rules(Session& s, double limit) {
  s.write("reliability/em-rules.json",
          R"({"schema": 1, "pdk": "relrun", "status": "user", "source": {"document": "test"},)"
          R"( "basis": {"temperatureC": 105},)"
          R"( "rules": [{"id": "JND", "types": ["ndiff"], "kind": "wire", "metric": "avg", "direction": "any",)"
          R"( "limit": {"type": "perWidth", "values": [{"tC": 25, "value": )" +
              std::to_string(limit) + R"(}, {"tC": 125, "value": )" + std::to_string(limit) + "}]}}]}");
}

std::string run_id(const hefesto::cmd::CommandResult& r) {
  if (!r.ok()) {
    FAIL(r.diagnostics.front().code + " " + r.diagnostics.front().text);
  }
  return r.value.to_string();
}

/// A host that records what it is told; `cancel_at_start` cancels the run
/// as soon as it starts.
class RecordingHost final : public rel::RunHost {
 public:
  explicit RecordingHost(bool cancel_at_start = false) : cancel_at_start_(cancel_at_start) {}

  void run_started(std::string_view command, std::shared_ptr<std::atomic<bool>> cancel) override {
    started.emplace_back(command);
    if (cancel_at_start_) {
      cancel->store(true);
    }
  }
  void run_progress(const std::string& text) override {
    const std::lock_guard lock(mutex_);
    progress.push_back(text);
  }
  void run_waiting() override { waited = true; }
  [[nodiscard]] std::chrono::milliseconds wait_interval() const override { return std::chrono::milliseconds{1}; }
  void run_ended(std::string_view command, bool ok) override { ended.emplace_back(std::string{command}, ok); }

  [[nodiscard]] bool progressed(std::string_view prefix) {
    const std::lock_guard lock(mutex_);
    for (const std::string& p : progress) {
      if (p.starts_with(prefix)) {
        return true;
      }
    }
    return false;
  }

  std::vector<std::string> started;
  std::vector<std::pair<std::string, bool>> ended;
  bool waited = false;

 private:
  bool cancel_at_start_ = false;
  std::mutex mutex_;
  std::vector<std::string> progress;
};

}  // namespace

TEST_CASE("the network cache is reused by later runs and dropped across an edit", EXTRACTION) {
  Session s;
  rel::NetworkCache& cache = *s.editor.reliability.networks;
  const rel::IrRun first = analyse(s);
  CHECK(cache.size() == 2);  // VDD and VSS
  CHECK(cache.hits() == 0);
  const rel::IrRun again = analyse(s);
  CHECK(cache.hits() == 2);
  CHECK(again.networks[0].resistors.size() == first.networks[0].resistors.size());

  // An edit that grows VDD's diffusion: the cached networks are dropped and
  // the run sees the edited layout.
  hefesto::db::CellDef* core = s.editor.cells.find("core");
  const auto ndiff = s.editor.technology->find_type("ndiff");
  REQUIRE(hefesto::db::paint(*core, *s.editor.technology, hefesto::db::Rect{0, 4, 4, 12}, *ndiff.id).ok());
  hefesto::db::mark_modified(*core);
  const rel::IrRun edited = analyse(s);
  CHECK(cache.hits() == 2);
  CHECK(cache.size() == 0);
  REQUIRE(edited.networks[0].net == "VDD");
  CHECK(edited.networks[0].resistors.size() > first.networks[0].resistors.size());

  // Saved and re-extracted: the networks are cached under the new state.
  // (`extract path` keeps the .ext beside the original on the test file system.)
  REQUIRE(s.run("save core").ok());
  REQUIRE(s.run("extract path /w").ok());
  REQUIRE(s.run("extract all").ok());
  const rel::IrRun saved = analyse(s);
  CHECK(cache.hits() == 2);
  CHECK(cache.size() == 2);
  CHECK(saved.networks[0].resistors.size() == edited.networks[0].resistors.size());
  (void)analyse(s);
  CHECK(cache.hits() == 4);
  CHECK(cache.size() == 2);  // one network per (cell, net, style)
}

TEST_CASE("irdrop runs on the task executor with progress, and the host is told", IRDROP) {
  platform::ThreadPoolExecutor pool{2};
  Session s("relrun", true, {}, &pool);
  RecordingHost host;
  s.editor.reliability.host = &host;
  const std::string id =
      run_id(s.run("irdrop -net VDD=1.8 -net VSS -source estimate -current VDD=0.002 -current VSS=0.002"));
  CHECK(s.files().exists("reliability/" + id + "/run.json"));
  CHECK(host.started == std::vector<std::string>{"irdrop"});
  REQUIRE(host.ended.size() == 1);
  CHECK(host.ended[0] == std::pair<std::string, bool>{"irdrop", true});
  CHECK(host.progressed("building network VDD (1/2)"));
  CHECK(host.progressed("building network VSS (2/2)"));
  CHECK(host.progressed("solving (static)"));
  CHECK(host.progressed("storing the run"));
  CHECK_FALSE(s.editor.reliability.running.has_value());

  project_rules(s, 100.0);
  const std::string em = run_id(s.run("emcheck -supplies"));
  CHECK(s.files().exists("reliability/" + em + "/em-items.csv"));
  CHECK(host.started.back() == "emcheck");
  CHECK(host.ended.back() == std::pair<std::string, bool>{"emcheck", true});
  CHECK(host.progressed("computing the metrics of "));
}

TEST_CASE("a cancelled irdrop or emcheck stores nothing and answers REL-CMD-004", IRDROP EMCHECK) {
  platform::ThreadPoolExecutor pool{1};
  Session s("relrun", true, {}, &pool);
  REQUIRE(s.run("irdrop -net VDD=1.8 -net VSS -source estimate -current VDD=0.002 -current VSS=0.002").ok());
  project_rules(s, 100.0);  // no REL-EMR-020 warning ahead of the cancellation
  auto before = s.files().list("reliability");
  REQUIRE(before.ok());
  RecordingHost host{true};
  s.editor.reliability.host = &host;
  for (const char* line : {"irdrop -net VDD=1.8 -source estimate -current VDD=0.002", "emcheck -supplies"}) {
    INFO(line);
    s.script.exit_status = 0;
    const auto r = s.run(std::string{line} + " --fail-on-violation");
    REQUIRE_FALSE(r.ok());
    CHECK(r.diagnostics.front().code == "REL-CMD-004");
    CHECK(s.script.exit_status == 2);
    CHECK_FALSE(s.editor.reliability.running.has_value());
  }
  CHECK(host.ended == std::vector<std::pair<std::string, bool>>{{"irdrop", false}, {"emcheck", false}});
  CHECK(s.files().list("reliability").value().size() == before.value().size());
  // The flag is cleared by the next run.
  s.editor.reliability.host = nullptr;
  CHECK(s.run("irdrop -net VDD=1.8 -source estimate -current VDD=0.002").ok());
}

TEST_CASE("a second reliability run while one is in progress is refused with REL-CMD-005", IRDROP) {
  Session s;
  CHECK_FALSE(rel::cancel_run(s.editor.reliability));  // nothing runs
  s.editor.reliability.running = "emcheck";
  const auto r = s.run("irdrop -net VDD=1.8 -source estimate -current VDD=0.002");
  REQUIRE_FALSE(r.ok());
  CHECK(r.diagnostics.front().code == "REL-CMD-005");
  CHECK(r.diagnostics.front().text.find("emcheck") != std::string::npos);
  CHECK(rel::cancel_run(s.editor.reliability));
  CHECK(s.editor.reliability.cancel->load());
  CHECK_FALSE(s.files().exists("reliability"));
}

TEST_CASE("REL-IR-11: MESH10 run with 1, 4 and 8 threads gives byte-identical CSV files", SOLVER) {
  std::vector<std::vector<std::string>> outputs;
  for (std::size_t threads : {1U, 4U, 8U}) {
    INFO(threads << " threads");
    platform::ThreadPoolExecutor pool{threads};
    Session s("relrun", true, mesh_mag(10), &pool);
    const std::string id = run_id(s.run("irdrop -net VDD=1.2:power -source estimate -current VDD=0.01"));
    std::vector<std::string> files;
    for (const char* name : {"irdrop-nodes.csv", "irdrop-devices.csv", "geometry.csv"}) {
      files.push_back(s.read("reliability/" + id + "/" + name));
    }
    CHECK(files[1].find("VDD,M1009,") != std::string::npos);  // ten loaded columns
    outputs.push_back(std::move(files));
  }
  CHECK(outputs[0][0].size() > 1000);
  CHECK(outputs[1] == outputs[0]);
  CHECK(outputs[2] == outputs[0]);
}

TEST_CASE("Thread count independence: em-items.csv with 1 worker thread and with 8", DETERMINISM) {
  std::vector<std::string> csv;
  std::vector<std::vector<std::string>> printed;
  for (std::size_t threads : {1U, 8U}) {
    INFO(threads << " threads");
    platform::ThreadPoolExecutor pool{threads};
    Session s("relrun", true, mesh_mag(24), &pool);
    project_rules(s, 0.05);
    REQUIRE(s.run("irdrop -net VDD=1.2:power -net VSS -source estimate -current VDD=0.05 -current VSS=0.05").ok());
    (void)s.take();
    const std::string id = run_id(s.run("emcheck -supplies"));
    csv.push_back(s.read("reliability/" + id + "/em-items.csv"));
    std::vector<std::string> lines;
    for (const diag::Diagnostic& d : s.take()) {
      if (d.code != "REL-CMD-003") {  // the run id differs
        lines.push_back(d.code + " " + d.text);
      }
    }
    printed.push_back(std::move(lines));
  }
  CHECK(std::count(csv[0].begin(), csv[0].end(), '\n') > 512);  // more than two ranges of items
  CHECK(csv[1] == csv[0]);
  CHECK(printed[1] == printed[0]);
}

TEST_CASE("for_ranges covers every index once, also from a task on a one-thread pool", DETERMINISM) {
  for (std::size_t threads : {1U, 3U, 8U}) {
    INFO(threads << " threads");
    platform::ThreadPoolExecutor pool{threads};
    std::vector<int> seen(10007, 0);
    rel::for_ranges(&pool, seen.size(), 7, [&](std::size_t begin, std::size_t end) {
      for (std::size_t k = begin; k < end; ++k) {
        ++seen[k];
      }
    });
    CHECK(std::count(seen.begin(), seen.end(), 1) == static_cast<std::ptrdiff_t>(seen.size()));
    // From inside a task of the same pool (a background emcheck): the caller
    // claims what no helper takes, so a one-thread pool does not deadlock.
    std::vector<int> nested(1000, 0);
    std::atomic<bool> finished{false};
    pool.submit([&] {
      rel::for_ranges(&pool, nested.size(), 10, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
          ++nested[k];
        }
      });
      finished = true;
    });
    pool.wait_idle();
    CHECK(finished);
    CHECK(std::count(nested.begin(), nested.end(), 1) == 1000);
  }
  std::vector<int> serial(5, 0);
  rel::for_ranges(nullptr, serial.size(), 2, [&](std::size_t begin, std::size_t end) {
    for (std::size_t k = begin; k < end; ++k) {
      serial[k] = static_cast<int>(begin);
    }
  });
  CHECK(serial == std::vector<int>{0, 0, 2, 2, 4});
}

namespace {

/// A job holding co-simulated node voltages `<net>.g<k>` = v0 + dv * k for
/// k < 64 (more than either network has nodes) at two time points.
std::vector<hefesto::sim::Vector> cosim_job(bool with_vss) {
  std::vector<hefesto::sim::Vector> v{{"time", "time", false, {0.0, 1e-9}, {}, {}}};
  for (int k = 0; k < 64; ++k) {
    const double vdd = 1.8 - 0.001 * k;
    v.push_back({"v(xdut.vdd.g" + std::to_string(k) + ")", "voltage", false, {vdd, vdd}, {}, {}});
    if (with_vss) {
      const double vss = 0.0005 * k;
      v.push_back({"xdut.VSS.g" + std::to_string(k), "voltage", false, {vss, vss}, {}, {}});
    }
  }
  return v;
}

}  // namespace

TEST_CASE("irdrop -source cosim reads the job's node voltages without a grid solve",
          "[cap:reliability-ir-drop][req:Load current sources]") {
  Session s;
  s.job("jc", cosim_job(true));
  rel::IrOptions o = estimate_options();
  o.project.clear();  // Session::job writes under the working folder, as the commands read it
  o.source = rel::LoadSource::cosim;
  o.job = "jc";
  o.nets = {{"VDD", 1.8, std::nullopt, std::nullopt, {}}, {"VSS", 0.0, rel::Polarity::ground, std::nullopt, {}}};
  diag::CollectingSink sink;
  auto run = rel::run_irdrop(o, s.editor, s.files(), sink, {});
  if (!run.ok()) {
    FAIL(run.error().code + " " + run.error().text);
  }
  REQUIRE(run.value().result.supplies.size() == 2);
  const rel::SupplyResult& vdd = run.value().result.supplies[0];
  const std::size_t nodes = run.value().networks[0].nodes.size();
  REQUIRE(nodes > 1);
  CHECK_FALSE(vdd.solved);
  CHECK(std::abs(vdd.max_drop_v - 0.001 * static_cast<double>(nodes - 1)) < 1e-12);  // node k drops k mV
  const rel::SupplyResult& vss = run.value().result.supplies[1];
  CHECK(std::abs(vss.max_drop_v - 0.0005 * static_cast<double>(run.value().networks[1].nodes.size() - 1)) < 1e-12);
  CHECK_FALSE(run.value().result.estimated);
  const auto doc = nlohmann::json::parse(s.read(run.value().folder.generic_string() + "/run.json"));
  CHECK(doc["source"] == "cosim");
  CHECK(doc["job"] == "jc");
  CHECK(doc["supplies"][0]["solver"] == "none");

  // A job without the VSS network cannot serve a cosim run.
  s.job("jv", cosim_job(false));
  o.job = "jv";
  auto missing = rel::run_irdrop(o, s.editor, s.files(), sink, {});
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.error().text.find("net VSS") != std::string::npos);

  // Preparing a co-simulation is not implemented yet.
  const auto prepare = s.run("irdrop -source cosim -prepare -job jc");
  REQUIRE_FALSE(prepare.ok());
  CHECK(prepare.diagnostics.front().code == "CORE-NOTIMPL-017");
}
