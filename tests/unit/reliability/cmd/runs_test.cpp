// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IR and EM runs on a session (capabilities reliability-ir-drop,
// reliability-em-check, reliability-em-rules; openspec/changes/
// m10-reliability tasks 6.5, 6.6, 8.8, 3.2): run folders, ids,
// staleness, app storage, setup-file defaults, `irdrop` and `emcheck` on
// an extracted cell, REL-EMR-03.
//
// Owner: IR (`irdrop`, run storage), EM (`emcheck`).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/reliability/em/run.hpp"
#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "session_fixture.hpp"

namespace rel = hefesto::reliability;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;
using hefesto::test::relrun::has_code;
using hefesto::test::relrun::nfet_job;
using hefesto::test::relrun::Session;
using json = nlohmann::json;

#define STORAGE "[cap:reliability-ir-drop][req:Reliability run storage]"
#define IRDROP "[cap:reliability-ir-drop][req:The irdrop command]"
#define EMCHECK "[cap:reliability-em-check][req:The emcheck command]"
#define SOURCES "[cap:reliability-em-check][req:Branch current sources]"
#define REPORT "[cap:reliability-em-check][req:EM report file]"
#define LIMITATIONS "[cap:reliability-em-check][req:Modelling limitations]"
#define PRECEDENCE "[cap:reliability-em-rules][req:Rule source precedence]"

namespace {

std::chrono::system_clock::time_point at_utc(int y, unsigned mo, unsigned d, int h, int mi, int s) {
  const std::chrono::sys_days day = std::chrono::year{y} / std::chrono::month{mo} / std::chrono::day{d};
  return std::chrono::system_clock::time_point{day} + std::chrono::hours{h} + std::chrono::minutes{mi} +
         std::chrono::seconds{s};
}

rel::IrOptions estimate_options() {
  rel::IrOptions o;
  o.project = "/w";
  o.app_storage = "/app";
  o.source = rel::LoadSource::estimate;
  o.nets = {{"VDD", 1.8, std::nullopt, std::nullopt, {}}};
  o.currents = {{"VDD", 2e-3}, {"VSS", 2e-3}};
  o.start = at_utc(2026, 11, 6, 14, 30, 0);
  return o;
}

rel::IrRun run_ir(Session& s, const rel::IrOptions& o) {
  diag::CollectingSink sink;
  auto run = rel::run_irdrop(o, s.editor, s.files(), sink, {});
  if (!run.ok()) {
    FAIL(run.error().code + " " + run.error().text);
  }
  return run.value();
}

std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> out;
  std::size_t from = 0;
  for (std::size_t nl = text.find('\n'); nl != std::string::npos; nl = text.find('\n', from)) {
    out.push_back(text.substr(from, nl - from));
    from = nl + 1;
  }
  return out;
}

/// A delegating file system that refuses writes under `/w/reliability`.
class ReadOnlyProject final : public platform::FileSystem {
 public:
  explicit ReadOnlyProject(platform::FileSystem& inner) : inner_(inner) {}
  diag::Outcome<std::string> read(const platform::Path& p) override { return inner_.read(p); }
  diag::Status write_atomic(const platform::Path& p, std::string_view d) override {
    return blocked(p) ? diag::Status{diag::make("PLATFORM-IO-001", "read-only")} : inner_.write_atomic(p, d);
  }
  diag::Status append(const platform::Path& p, std::string_view d) override { return inner_.append(p, d); }
  bool exists(const platform::Path& p) override { return inner_.exists(p); }
  diag::Outcome<std::uint64_t> size(const platform::Path& p) override { return inner_.size(p); }
  diag::Outcome<std::vector<platform::Path>> list(const platform::Path& p) override { return inner_.list(p); }
  diag::Status create_directories(const platform::Path& p) override {
    return blocked(p) ? diag::Status{diag::make("PLATFORM-IO-001", "read-only")} : inner_.create_directories(p);
  }
  diag::Status rename(const platform::Path& a, const platform::Path& b) override { return inner_.rename(a, b); }
  diag::Status remove(const platform::Path& p) override { return inner_.remove(p); }

 private:
  static bool blocked(const platform::Path& p) { return p.generic_string().starts_with("/w/reliability"); }
  platform::FileSystem& inner_;
};

}  // namespace

TEST_CASE("Stored IR run", STORAGE) {
  Session s;
  const rel::IrRun run = run_ir(s, estimate_options());
  CHECK(run.id == "20261106-143000-core-irdrop");
  const std::string folder = "/w/reliability/20261106-143000-core-irdrop/";
  CHECK(run.folder.generic_string() + "/" == folder);
  for (const char* file : {"run.json", "irdrop-nodes.csv", "irdrop-devices.csv", "geometry.csv"}) {
    INFO(file);
    CHECK(s.files().exists(folder + file));
  }
  const json doc = json::parse(s.read(folder + "run.json"));
  CHECK(doc["id"] == run.id);
  CHECK(doc["kind"] == "irdrop");
  CHECK(doc["cell"] == "core");
  CHECK(doc["source"] == "estimate");
  CHECK(doc["estimated"] == true);
  CHECK(doc["stale"] == false);
  CHECK(doc["started"] == "2026-11-06T14:30:00Z");
  CHECK(doc["supplies"].size() == 2);
  CHECK(doc["staleness"]["cells"][0]["cell"] == "core");
  CHECK(doc["staleness"]["cells"][0]["sha256"].get<std::string>().size() == 64);
  const std::vector<std::string> nodes = lines_of(s.read(folder + "irdrop-nodes.csv"));
  REQUIRE(nodes.size() > 2);
  CHECK(nodes[0] == "net,node,x_um,y_um,layer,drop_V,time_s");
  const std::vector<std::string> devices = lines_of(s.read(folder + "irdrop-devices.csv"));
  CHECK(devices[0] == "net,device,node,drop_V,budget_V,violation");
  CHECK(devices.size() == 3);  // M1000 on one supply, M1001 on the other
  const std::vector<std::string> geometry = lines_of(s.read(folder + "geometry.csv"));
  CHECK(geometry[0] == "net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,node_a,node_b");
  CHECK(geometry.size() > 2);
  // The stored run reads back for views.
  auto stored = rel::read_run(s.files(), run.folder);
  REQUIRE(stored.ok());
  CHECK(stored.value().kind == rel::RunKind::irdrop);
  CHECK(stored.value().estimated);
}

TEST_CASE("Two runs in the same second", STORAGE) {
  Session s;
  const rel::IrRun first = run_ir(s, estimate_options());
  const rel::IrRun second = run_ir(s, estimate_options());
  const rel::IrRun third = run_ir(s, estimate_options());
  CHECK(first.id == "20261106-143000-core-irdrop");
  CHECK(second.id == "20261106-143000-core-irdrop-2");
  CHECK(third.id == "20261106-143000-core-irdrop-3");
  CHECK(s.files().exists("/w/reliability/20261106-143000-core-irdrop-2/run.json"));
  CHECK(rel::list_runs(s.files(), "/w/reliability", "core", rel::RunKind::irdrop) ==
        std::vector<std::string>{third.id, second.id, first.id});
}

TEST_CASE("run ids escape the cell name", STORAGE) {
  CHECK(rel::escape_cell("core") == "core");
  CHECK(rel::escape_cell("a b/c%") == "a%20b%2Fc%25");
  CHECK(rel::make_run_id(at_utc(2026, 1, 2, 3, 4, 5), "x y", rel::RunKind::em, [](const std::string&) {
          return false;
        }) == "20260102-030405-x%20y-em");
}

TEST_CASE("Stale after an edit and a save", STORAGE) {
  rel::IrRun run;
  {
    Session s;
    run = run_ir(s, estimate_options());
    auto stored = rel::read_run(s.files(), run.folder);
    REQUIRE(stored.ok());
    CHECK_FALSE(rel::run_is_stale(stored.value(), s.editor, s.files(), "/w"));
    s.edit();
    CHECK(rel::run_is_stale(stored.value(), s.editor, s.files(), "/w"));  // unsaved edits
    REQUIRE(s.run("save core").ok());
    CHECK(rel::run_is_stale(stored.value(), s.editor, s.files(), "/w"));  // the saved file changed
    // "Also after Hefesto restarts": a fresh session that loads the saved
    // cell and reads the run folder from disk.
    Session restarted("relrun", false, s.read("core.mag"));
    restarted.write(run.folder.generic_string() + "/run.json", s.read(run.folder.generic_string() + "/run.json"));
    auto again = rel::read_run(restarted.files(), run.folder);
    REQUIRE(again.ok());
    CHECK(rel::run_is_stale(again.value(), restarted.editor, restarted.files(), "/w"));
    // The control: a restarted session on the unchanged files finds it current.
    Session unchanged("relrun", false);
    unchanged.write(run.folder.generic_string() + "/run.json", s.read(run.folder.generic_string() + "/run.json"));
    CHECK_FALSE(rel::run_is_stale(rel::read_run(unchanged.files(), run.folder).value(), unchanged.editor,
                                  unchanged.files(), "/w"));
  }
}

TEST_CASE("an unwritable project stores the run in app storage", STORAGE) {
  Session s;
  ReadOnlyProject files(s.files());
  diag::CollectingSink sink;
  auto run = rel::run_irdrop(estimate_options(), s.editor, files, sink, {});
  REQUIRE(run.ok());
  CHECK(run.value().folder.generic_string() == "/app/reliability/20261106-143000-core-irdrop");
  CHECK(s.files().exists("/app/reliability/20261106-143000-core-irdrop/run.json"));
  const auto ds = sink.take();
  REQUIRE(has_code(ds, "REL-STORE-002"));
}

TEST_CASE("the setup file supplies IR defaults and command options override it", STORAGE) {
  Session s;
  s.write("/w/reliability/setup/core.json",
          R"({"supplies": [{"net": "VDD", "volts": 1.2, "budgetV": 0.5}, {"net": "VSS", "polarity": "ground"}]})");
  rel::IrOptions o = estimate_options();
  o.nets.clear();
  const rel::IrRun from_setup = run_ir(s, o);
  REQUIRE(from_setup.result.supplies.size() == 2);
  CHECK(from_setup.result.supplies[0].volts == 1.2);
  CHECK(from_setup.result.supplies[0].budget_v == 0.5);
  o.nets = {{"VDD", 1.8, std::nullopt, std::nullopt, {}}};
  CHECK(run_ir(s, o).result.supplies[0].volts == 1.8);
  rel::SetupFile setup;
  setup.em_temp_c = 85.0;
  setup.method = "trap";
  setup.supplies.push_back(rel::SetupSupply{"VDD", "power", 1.8, std::nullopt, {{1.0, 2.0, "ndiff", 0.5}}});
  const std::string text = rel::render_setup(setup);
  CHECK(text.find("\n  \"emTemperatureC\": 85.0,\n") != std::string::npos);
  CHECK(text.back() == '\n');
  auto round = rel::parse_setup(text);
  REQUIRE(round.ok());
  CHECK(round.value() == setup);
  CHECK(rel::parse_setup(R"({"supplies": [{"net": "VDD", "colour": 1}]})").error().code == "REL-STORE-001");
  CHECK(rel::parse_setup(std::string((1 << 20) + 1, ' ')).error().code == "REL-LIMIT-004");
}

TEST_CASE("Headless static run", IRDROP) {
  Session s;
  s.device_map();
  s.job("j7", nfet_job(1.0));
  const auto r = s.run("irdrop -net VDD=1.2:power -net VSS:ground -job j7");
  if (!r.ok()) {
    FAIL(r.diagnostics.front().code + " " + r.diagnostics.front().text);
  }
  const std::string id = r.value.to_string();
  CHECK(id.ends_with("-core-irdrop"));
  CHECK(s.files().exists("reliability/" + id + "/run.json"));
  bool printed = false;
  for (const auto& d : s.take()) {
    printed = printed || (d.code == "REL-CMD-003" && d.text.find(id) != std::string::npos);
  }
  CHECK(printed);
  CHECK(s.script.exit_status == 0);
  const json doc = json::parse(s.read("reliability/" + id + "/run.json"));
  CHECK(doc["job"] == "j7");
  CHECK(doc["source"] == "sim");
  CHECK(doc["estimated"] == false);
  CHECK(doc["staleness"]["job"] == "j7");
  CHECK(doc["staleness"]["jobDigest"].get<std::string>().size() == 64);
}

TEST_CASE("irdrop --fail-on-violation sets exit status 1 on violations, and 2 when the run fails", IRDROP) {
  Session s;
  s.device_map();
  s.job("j7", nfet_job(50.0));
  REQUIRE(s.run("irdrop -net VDD=1.2 -net VSS:ground -job j7 -budget VDD=0 -budget VSS=0").ok());
  CHECK(s.script.exit_status == 0);  // without the flag the status is left alone
  REQUIRE(s.run("irdrop -net VDD=1.2 -net VSS:ground -job j7 -budget VDD=0 -budget VSS=0 --fail-on-violation").ok());
  CHECK(s.script.exit_status == 1);
  s.script.exit_status = 0;
  CHECK_FALSE(s.run("irdrop -net VDD=1.2 -job nosuchjob --fail-on-violation").ok());
  CHECK(s.script.exit_status == 2);
  const auto usage = s.run("irdrop -frobnicate");
  REQUIRE_FALSE(usage.ok());
  CHECK(usage.diagnostics.front().code == "REL-CMD-001");
}

TEST_CASE("No rules", EMCHECK) {
  Session s("sky130A");
  REQUIRE(s.run("irdrop -net VDD=1.8 -net VSS -source estimate -current VDD=0.002 -current VSS=0.002").ok());
  (void)s.take();
  const auto r = s.run("emcheck -supplies");
  REQUIRE(r.ok());
  CHECK(has_code(s.take(), "REL-EMR-020"));
  const std::string csv = s.read("reliability/" + r.value.to_string() + "/em-items.csv");
  const std::vector<std::string> rows = lines_of(csv);
  REQUIRE(rows.size() > 1);
  for (std::size_t k = 1; k < rows.size(); ++k) {
    INFO(rows[k]);
    CHECK(rows[k].find(",unchecked,") != std::string::npos);
  }
  const json doc = json::parse(s.read("reliability/" + r.value.to_string() + "/run.json"));
  for (const json& net : doc["nets"]) {
    CHECK(net["counts"]["pass"] == 0);
    CHECK(net["counts"]["fail"] == 0);
  }
}

TEST_CASE("REL-EMR-03: sky130A with no project file and no adapter", PRECEDENCE) {
  Session s("sky130A");
  REQUIRE(s.run("irdrop -net VDD=1.8 -net VSS -source estimate -current VDD=0.002 -current VSS=0.002").ok());
  (void)s.take();
  const auto r = s.run("emcheck -supplies");
  REQUIRE(r.ok());
  bool named = false;
  for (const auto& d : s.take()) {
    named = named || (d.code == "REL-EMR-020" && d.text.find("sky130A") != std::string::npos);
  }
  CHECK(named);
  CHECK(s.read("reliability/" + r.value.to_string() + "/em-items.csv").find(",pass,") == std::string::npos);
}

namespace {

/// A project rule file for the test technology: ndiff wires at 0.01 mA/µm.
void project_rules(Session& s, double limit) {
  s.write("reliability/em-rules.json",
          R"({"schema": 1, "pdk": "relrun", "status": "user", "source": {"document": "test"},)"
          R"( "basis": {"temperatureC": 105},)"
          R"( "rules": [{"id": "JND", "types": ["ndiff"], "kind": "wire", "metric": "avg", "direction": "any",)"
          R"( "limit": {"type": "perWidth", "values": [{"tC": 25, "value": )" +
              std::to_string(limit) + R"(}, {"tC": 125, "value": )" + std::to_string(limit) + "}]}}]}");
}

}  // namespace

TEST_CASE("Setup file supplies the temperature", EMCHECK) {
  Session s;
  project_rules(s, 100.0);
  s.write("reliability/setup/core.json", R"({"emTemperatureC": 85})");
  REQUIRE(s.run("irdrop -net VDD=1.8 -net VSS -source estimate -current VDD=0.002 -current VSS=0.002").ok());
  const auto r = s.run("emcheck -supplies");
  REQUIRE(r.ok());
  const std::string folder = "reliability/" + r.value.to_string();
  const json doc = json::parse(s.read(folder + "/run.json"));
  CHECK(doc["temperatureC"] == 85.0);
  CHECK(s.read(folder + "/em-items.csv").find(",JND,8.500000e+01,irdrop;estimated\n") != std::string::npos);
  const auto hot = s.run("emcheck -supplies -temp 100");
  REQUIRE(hot.ok());
  CHECK(json::parse(s.read("reliability/" + hot.value.to_string() + "/run.json"))["temperatureC"] == 100.0);
}

TEST_CASE("Limitations in the report: run.json lists the five limitations and the per-net counts", LIMITATIONS) {
  Session s;
  project_rules(s, 100.0);
  REQUIRE(s.run("irdrop -net VDD=1.8 -net VSS -source estimate -current VDD=0.002 -current VSS=0.002").ok());
  const auto r = s.run("emcheck");
  REQUIRE(r.ok());
  const json doc = json::parse(s.read("reliability/" + r.value.to_string() + "/run.json"));
  CHECK(doc["kind"] == "em");
  CHECK(doc["limitations"].size() == 5);
  CHECK(doc["nets"].size() == 2);
  CHECK(doc["nets"][0]["source"] == "irdrop");
  CHECK(doc["nets"][0]["estimated"] == true);
  CHECK(doc["nets"][0]["counts"]["pass"].get<int>() > 0);
  CHECK(doc["irRun"].get<std::string>().ends_with("-core-irdrop"));
  CHECK(s.files().exists("reliability/" + r.value.to_string() + "/geometry.csv"));
}

TEST_CASE("emcheck --fail-on-violation exits 1 on a failing design and reports grouped violations", EMCHECK) {
  Session s;
  project_rules(s, 0.0001);
  REQUIRE(s.run("irdrop -net VDD=1.8 -net VSS -source estimate -current VDD=0.002 -current VSS=0.002").ok());
  (void)s.take();
  const auto r = s.run("emcheck -supplies --fail-on-violation");
  REQUIRE(r.ok());
  CHECK(s.script.exit_status == 1);
  CHECK(has_code(s.take(), "REL-EM-010"));
  CHECK(s.read("reliability/" + r.value.to_string() + "/em-items.csv").find(",fail,JND,") != std::string::npos);
}

TEST_CASE("emcheck needs a non-stale IR run for supply nets", EMCHECK) {
  Session s;
  const auto none = s.run("emcheck -supplies");
  REQUIRE_FALSE(none.ok());
  bool told = false;
  for (const auto& d : none.diagnostics) {
    told = told || d.text.find("run irdrop first") != std::string::npos;
  }
  CHECK(told);
  REQUIRE(s.run("irdrop -net VDD=1.8 -net VSS -source estimate -current VDD=0.002 -current VSS=0.002").ok());
  s.edit();
  CHECK_FALSE(s.run("emcheck -supplies").ok());  // the only IR run is stale now
}

TEST_CASE("a signal net without a co-simulation job is redistributed and marked approximate", SOURCES) {
  Session s;
  s.device_map();
  s.job("j7", nfet_job(1.0));
  const auto r = s.run("emcheck -net x -job j7");
  REQUIRE(r.ok());
  const json doc = json::parse(s.read("reliability/" + r.value.to_string() + "/run.json"));
  REQUIRE(doc["nets"].size() == 1);
  CHECK(doc["nets"][0]["net"] == "x");
  CHECK(doc["nets"][0]["source"] == "redistribute");
  CHECK(doc["approximate"] == true);
  CHECK(s.read("reliability/" + r.value.to_string() + "/em-items.csv").find(",redistribute;approximate\n") !=
        std::string::npos);
}

TEST_CASE("Co-simulation preferred for a signal net: a job holding the net's network is used", SOURCES) {
  Session s;
  std::vector<hefesto::sim::Vector> v{{"time", "time", false, {0.0, 1e-9}, {}, {}}};
  for (int k = 0; k < 64; ++k) {
    const double volts = 1.0 - 0.001 * k;
    v.push_back({"xdut.x.g" + std::to_string(k), "voltage", false, {volts, volts}, {}, {}});
  }
  s.job("jc", v);
  const auto r = s.run("emcheck -net x -job jc");
  REQUIRE(r.ok());
  const json doc = json::parse(s.read("reliability/" + r.value.to_string() + "/run.json"));
  CHECK(doc["nets"][0]["source"] == "cosim");
  CHECK(doc["nets"][0]["approximate"] == false);
  CHECK(s.read("reliability/" + r.value.to_string() + "/em-items.csv").find("approximate") == std::string::npos);
}

namespace {

/// A job that holds the co-simulated network of `net` (up to 64 nodes).
void add_grid(std::vector<hefesto::sim::Vector>& v, const std::string& net, double volts, double step) {
  for (int k = 0; k < 64; ++k) {
    const double at = volts - step * k;
    v.push_back({"xdut." + net + ".g" + std::to_string(k), "voltage", false, {at, at}, {}, {}});
  }
}

}  // namespace

TEST_CASE("emcheck replays a cosim IR run from the job's node voltages", SOURCES) {
  Session s;
  std::vector<hefesto::sim::Vector> v{{"time", "time", false, {0.0, 1e-9}, {}, {}}};
  add_grid(v, "vdd", 1.8, 0.001);
  add_grid(v, "vss", 0.0, -0.001);
  s.job("jg", v);
  REQUIRE(s.run("irdrop -net VDD=1.8 -net VSS -source cosim -job jg").ok());
  // The job has no device currents: replaying the run as `sim` would fail.
  const auto r = s.run("emcheck -supplies");
  REQUIRE(r.ok());
  const json doc = json::parse(s.read("reliability/" + r.value.to_string() + "/run.json"));
  CHECK(doc["job"] == "jg");
  CHECK(doc["nets"][0]["source"] == "irdrop");
}

TEST_CASE("an EM run of a signal net records its job, and is stale when the job's result changes", STORAGE) {
  Session s;
  s.device_map();
  s.job("j7", nfet_job(1.0));
  const auto r = s.run("emcheck -net x -job j7");
  REQUIRE(r.ok());
  const std::string folder = "reliability/" + r.value.to_string();
  const json doc = json::parse(s.read(folder + "/run.json"));
  CHECK(doc["job"] == "j7");
  CHECK(doc["staleness"]["job"] == "j7");
  CHECK_FALSE(doc["staleness"].contains("signalJob"));
  const auto stored = rel::read_run(s.files(), folder);
  REQUIRE(stored.ok());
  CHECK_FALSE(rel::run_is_stale(stored.value(), s.editor, s.files(), ""));
  s.job("j7", nfet_job(2.0));
  CHECK(rel::run_is_stale(stored.value(), s.editor, s.files(), ""));
}

TEST_CASE("an EM run whose signal nets use another job than its IR run records both", STORAGE) {
  Session s;
  s.device_map();
  s.job("j7", nfet_job(1.0));
  s.job("j8", nfet_job(1.0));
  REQUIRE(s.run("irdrop -net VDD=1.2 -net VSS:ground -job j7").ok());
  const auto r = s.run("emcheck -supplies -net x -job j8");
  REQUIRE(r.ok());
  const std::string folder = "reliability/" + r.value.to_string();
  const json record = json::parse(s.read(folder + "/run.json"))["staleness"];
  CHECK(record["job"] == "j7");
  CHECK(record["signalJob"] == "j8");
  const auto stored = rel::read_run(s.files(), folder);
  REQUIRE(stored.ok());
  CHECK_FALSE(rel::run_is_stale(stored.value(), s.editor, s.files(), ""));
  s.job("j8", nfet_job(2.0));
  CHECK(rel::run_is_stale(stored.value(), s.editor, s.files(), ""));
}

TEST_CASE("Currents of a wrapped PDK device", "[cap:reliability-ir-drop][req:Load current sources]") {
  // The transistors are the PDK's wrapper subcircuit; the project has no
  // device-currents.json, so the bundled sky130A map names the vectors.
  Session s("sky130A", true, {}, nullptr, "msubcircuit sky130_fd_pr__nfet_01v8 nfet ndiff ndiff None GND");
  std::vector<hefesto::sim::Vector> v{{"time", "time", false, {0.0, 1e-9}, {}, {}}};
  for (const char* inst : {"x0", "x1"}) {
    v.push_back({std::string{"@m.xdut."} + inst + ".msky130_fd_pr__nfet_01v8[id]", "current", false, {2e-3, 2e-3}, {}, {}});
  }
  s.job("jw", v);
  const auto r = s.run("irdrop -net VDD=1.8 -net VSS:ground -job jw");
  REQUIRE(r.ok());
  const json doc = json::parse(s.read("reliability/" + r.value.to_string() + "/run.json"));
  REQUIRE(doc["supplies"].size() == 2);
  CHECK(std::abs(std::abs(doc["supplies"][0]["totalCurrentA"].get<double>()) - 2e-3) < 1e-12);
  // What enters on one supply leaves on the other.
  CHECK(std::abs(doc["supplies"][0]["totalCurrentA"].get<double>() + doc["supplies"][1]["totalCurrentA"].get<double>()) <
        1e-12);
}
