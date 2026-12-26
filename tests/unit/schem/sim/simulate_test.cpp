// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R5 (openspec/changes/m9-lvs-simulation task 16.1): `schematic simulate`
// runs the active testbench as a `schematic <file>` source through
// sim::prepare and the editor's job manager (a fake engine here: an `.op`
// deck gives `out` = 1.2 V); the launchers' `simulate` runs; `xschem
// simulate`, `xschem raw_read`, `xschem raw` and `xschem raw_clear` over the
// loaded results. Since M9 R10 `xschem-compat` ON copies the SCHEM-SIM-01,
// -08 and -09 captures (R7-GOLDEN-1..3, approved 2026-12-02); OFF keeps the
// formats of M9 R5/R7.
//
// Owner: SCHEMSIM.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../sim/cmd/sim_fixture.hpp"
#include "../cmd/cmd_fixture.hpp"
#include "../devlib/netlist_support.hpp"
#include "hefesto/schem/file/save.hpp"
#include "hefesto/schem/sim/deck.hpp"
#include "hefesto/schem/sim/raw_data.hpp"
#include "hefesto/schem/tcl/permission.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "reference_data.hpp"
#include "sim/deck/schematic_source.hpp"
#include "sim_support.hpp"

namespace schem = hefesto::schem;
namespace sim = hefesto::sim;
using hefesto::test::SchemSession;

#define SOURCE "[cap:schematic-simulation-integration][req:Schematic circuit source]"
#define LAUNCHERS "[cap:schematic-simulation-integration][req:Simulation launchers]"
#define TABLE "[cap:schematic-command][req:Subcommand table]"
#define XSCHEM "[cap:schematic-command][req:xschem compatibility command]"

namespace {

constexpr const char* kHeader = "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n";

// The process's working folder for one test: the `sim/` result store lies
// in the test's temporary folder.
class WorkingFolder {
 public:
  explicit WorkingFolder(const std::filesystem::path& folder) : old_(std::filesystem::current_path()) {
    std::filesystem::current_path(folder);
  }
  ~WorkingFolder() { std::filesystem::current_path(old_); }
  WorkingFolder(const WorkingFolder&) = delete;
  WorkingFolder& operator=(const WorkingFolder&) = delete;

 private:
  std::filesystem::path old_;
};

// A schematic session with a fake engine pool and an open testbench whose
// code block is `code`.
struct Bench {
  SchemSession s;
  WorkingFolder cwd{s.folder().path()};
  hefesto::test::simcmd::EngineHost host;

  explicit Bench(const std::string& code, bool compat = true) {
    s.project().compat.xschem_compat = compat;
    sim::JobManagerOptions o;
    o.make_engine = [this]() -> hefesto::diag::Outcome<std::unique_ptr<sim::Engine>> {
      return std::unique_ptr<sim::Engine>(std::make_unique<hefesto::test::simcmd::FakeEngine>(host));
    };
    o.pool = sim::PoolInputs{16, 0, 0, 2};
    s.editor().sim.jobs = sim::JobManager(std::move(o));
    s.editor().sim.engine = sim::EngineStatus::available;
    hefesto::test::sim::copy_devices(s.folder().path() / "w", {"res.sym", "lab_pin.sym", "gnd.sym", "code.sym"});
    s.folder().write("w/tb.sch", std::string{kHeader} +
                                     "C {res.sym} 0 0 0 0 {name=R1 value=1k}\n"
                                     "C {lab_pin.sym} 0 -30 0 0 {name=l1 lab=in}\n"
                                     "C {gnd.sym} 0 30 0 0 {name=l2 lab=GND}\n"
                                     "C {code.sym} 100 0 0 0 {name=s1 only_toplevel=false value=\"" +
                                     code + "\"}\n");
    REQUIRE(s.schematic({"open", s.folder().str("w/tb.sch")}).ok());
  }

  const sim::JobRecord* record(const std::string& id) { return s.editor().sim.jobs.record(id); }
  std::string tcl(const std::string& script) {
    const auto r = s.tcl(script);
    INFO(script << ": " << SchemSession::message(r));
    REQUIRE(r.ok());
    return r.value.to_string();
  }
  std::string caught(const std::string& script) { return tcl("list [catch {" + script + "} msg] $msg"); }
};

const char* const kOp = "V1 in 0 1\n.op";

// An engine whose runs complete with no vectors.
class NoVectorsEngine final : public sim::Engine {
 public:
  void set_callbacks(sim::EngineCallbacks callbacks) override { callbacks_ = std::move(callbacks); }
  hefesto::diag::Status load(const std::vector<std::string>& /*deck*/, const sim::LoadOptions& /*options*/) override {
    return hefesto::diag::Done{};
  }
  hefesto::diag::Status run() override {
    callbacks_.on_state(sim::EngineState::running);
    callbacks_.on_state(sim::EngineState::loaded);
    return hefesto::diag::Done{};
  }
  hefesto::diag::Status pause() override { return hefesto::diag::make("SIM-ENGINE-010", "no analysis is running"); }
  hefesto::diag::Status resume() override { return hefesto::diag::make("SIM-ENGINE-011", "engine busy"); }
  hefesto::diag::Status cancel() override { return hefesto::diag::Done{}; }
  hefesto::diag::Outcome<std::vector<sim::Vector>> vectors() const override { return std::vector<sim::Vector>{}; }

 private:
  sim::EngineCallbacks callbacks_;
};

}  // namespace

TEST_CASE("schematic simulate runs the active testbench as a job", TABLE SOURCE) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Bench b(kOp, compat);
    const auto run = b.s.schematic({"simulate", "-wait"});
    INFO(SchemSession::message(run));
    REQUIRE(run.ok());
    const std::string id = run.value.to_string();
    CHECK(id.find("-tb-default") != std::string::npos);
    const sim::JobRecord* rec = b.record(id);
    REQUIRE(rec != nullptr);
    CHECK(rec->job.state == sim::JobState::completed);
    REQUIRE(sim::result_vectors(*rec).size() == 1);
    CHECK(sim::result_vectors(*rec)[0].real == std::vector<double>{1.2});
    CHECK(b.host.loads == 1);
    // The deck is the schematic's netlist, stored like `sim run -wait`'s.
    const std::string deck = b.s.folder().read("sim/" + id + "/deck.spice");
    CHECK(deck.starts_with("** sch_path: "));
    CHECK(deck.find("\nR1 in GND 1k\n") != std::string::npos);
    CHECK(deck.find("\n.op\n") != std::string::npos);
    CHECK(deck.ends_with(".end\n"));
    CHECK(std::filesystem::exists(b.s.folder().path() / "sim" / id / "result.raw"));
    // M9 R7: stored through sim::store_job, so job.json is written too.
    const std::string json = b.s.folder().read("sim/" + id + "/job.json");
    CHECK(json.find("\"" + id + "\"") != std::string::npos);
    CHECK(b.s.editor().sim.stored_jobs == std::vector<std::string>{id});
    CHECK_FALSE(b.s.schem().documents.back().document.modified);
  }
}

TEST_CASE("schematic simulate without -wait queues the job and takes a corner", TABLE) {
  Bench b(kOp);
  const auto run = b.s.schematic({"simulate", "-corner", "ss"});
  REQUIRE(run.ok());
  const std::string id = run.value.to_string();
  CHECK(id.find("-tb-ss") != std::string::npos);
  REQUIRE(b.record(id) != nullptr);
  CHECK(b.record(id)->options.corner == "ss");
  CHECK(SchemSession::message(b.s.schematic({"simulate", "extra"})) ==
        "Usage: schematic simulate [-wait] [-corner <name>]");
}

TEST_CASE("schematic simulate -wait fails when the job does not complete", TABLE) {
  Bench b("V1 in 0 1\n.op\n* fail-timestep");
  const auto run = b.s.schematic({"simulate", "-wait"});
  REQUIRE_FALSE(run.ok());
  CHECK(run.raises);
  CHECK(run.diagnostics.back().code == "SCHEM-SIM-005");
  CHECK(SchemSession::message(run).find(" failed") != std::string::npos);
}

// "Deck handed to validation": a refusal of simulation-netlist-preparation
// fails the command with its diagnostic and submits nothing.
TEST_CASE("a deck the preparation refuses starts no job", TABLE SOURCE) {
  Bench b("V1 in 0 1");
  const auto run = b.s.schematic({"simulate", "-wait"});
  REQUIRE_FALSE(run.ok());
  CHECK(run.diagnostics.back().code == "SIM-DECK-008");
  CHECK(b.s.editor().sim.jobs.ids().empty());
  CHECK(b.host.loads == 0);
}

// xschem-compat OFF (R7-GOLDEN-2 keeps it): the job's result is loaded
// before the callback and the result is the job id.
TEST_CASE("xschem simulate loads the job's results and runs its callback", XSCHEM LAUNCHERS) {
  {
    Bench b(kOp, false);
    CHECK(b.tcl("xschem raw loaded") == "-1");
    const std::string id = b.tcl("xschem simulate {set ::called [xschem raw sim_type]}");
    REQUIRE(b.record(id) != nullptr);
    CHECK(b.tcl("set ::called") == "op");
    CHECK(b.tcl("xschem raw loaded") == "0");
    CHECK(b.tcl("xschem raw rawfile").ends_with(id + "/result.raw"));
    CHECK(b.tcl("xschem raw vars") == "1");
    CHECK(b.tcl("xschem raw list") == "v(out)");  // as the stored raw file names it
    CHECK(b.tcl("xschem raw index OUT") == "0");
    CHECK(b.tcl("xschem raw index nope") == "-1");
    CHECK(b.tcl("xschem raw points") == "1");
    CHECK(b.tcl("xschem raw datasets") == "1");
    CHECK(b.tcl("xschem raw value out 0") == "1.2");
    CHECK(b.tcl("xschem raw values out 0") == "1.2");
    CHECK(b.tcl("xschem raw_clear").empty());
    CHECK(b.tcl("xschem raw loaded") == "-1");
    CHECK(b.tcl("xschem raw rawfile").empty());
  }
}

// Fix pass (review of PR #155): the stored result is read where the result
// store wrote it; the path was hard-coded to `sim/<id>/result.raw`, so a
// store rooted elsewhere left the callback on the results loaded before.
TEST_CASE("xschem simulate reads the result under the session's result root", XSCHEM LAUNCHERS) {
  {
    Bench b(kOp, false);
    b.s.editor().sim.results.root = b.s.folder().path() / "elsewhere";
    const std::string id = b.tcl("xschem simulate {set ::called [xschem raw loaded]}");
    CHECK(std::filesystem::exists(b.s.folder().path() / "elsewhere" / id / "result.raw"));
    CHECK(b.tcl("set ::called") == "0");
    CHECK(b.tcl("xschem raw rawfile").ends_with("elsewhere/" + id + "/result.raw"));
    CHECK(b.tcl("xschem raw value out 0") == "1.2");
  }
}

// Fix pass (review of PR #155): when the job's result could not be stored
// (SIM-CMD-015), the callback sees nothing loaded, never the results of an
// earlier run (they were kept silently). A job whose run gives no plot
// fails (`the run produced no plot`), so `xschem simulate` raises before
// the callback.
TEST_CASE("xschem simulate without a stored result leaves nothing loaded", XSCHEM LAUNCHERS) {
  {
    Bench b(kOp, false);
    (void)b.tcl("xschem simulate");
    REQUIRE(b.tcl("xschem raw loaded") == "0");
    b.s.folder().write("blocker", "a file, so no result folder can be made under it\n");
    b.s.editor().sim.results.root = b.s.folder().path() / "blocker";
    const std::string id = b.tcl("xschem simulate {set ::called [xschem raw loaded]}");
    REQUIRE(b.record(id) != nullptr);
    CHECK(b.record(id)->job.state == sim::JobState::completed);
    CHECK(b.tcl("set ::called") == "-1");
    CHECK(b.tcl("xschem raw loaded") == "-1");

    sim::JobManagerOptions o;
    o.make_engine = []() -> hefesto::diag::Outcome<std::unique_ptr<sim::Engine>> {
      return std::unique_ptr<sim::Engine>(std::make_unique<NoVectorsEngine>());
    };
    o.pool = sim::PoolInputs{16, 0, 0, 2};
    b.s.editor().sim.jobs = sim::JobManager(std::move(o));
    b.s.editor().sim.results.root.clear();
    CHECK(b.caught("xschem simulate {set ::after 1}").find("the run produced no plot") != std::string::npos);
    CHECK(b.caught("set ::after").starts_with("1 "));  // the callback did not run
  }
}

TEST_CASE("xschem raw_read loads a plot of a raw file by analysis", XSCHEM) {
  Bench b(kOp, false);  // xschem-compat OFF; ON: "xschem raw formats with xschem-compat ON"
  const sim::Plot op{"Operating Point", {sim::Vector{"v(out)", "voltage", false, {1.5}, {}}}};
  // A nested DC sweep: the scale goes back to 0 for the second outer step.
  const sim::Plot dc{"DC transfer characteristic",
                     {sim::Vector{"v-sweep", "voltage", false, {0, 0.5, 1, 0, 0.5, 1}, {}},
                      sim::Vector{"v(out)", "voltage", false, {0, 1, 2, 10, 11, 12}, {}}}};
  sim::RawWriteOptions options;
  options.binary = false;
  options.date = "Mon Nov 30 12:00:00 2026";
  const auto text = sim::render_raw({op, dc}, options);
  REQUIRE(text.ok());
  b.s.folder().write("w/tb.raw", text.value());
  CHECK(b.tcl("xschem raw_read tb.raw dc").empty());  // found in the document's folder
  CHECK(b.tcl("xschem raw sim_type") == "dc");
  CHECK(b.tcl("xschem raw datasets") == "2");
  CHECK(b.tcl("xschem raw points") == "6");
  CHECK(b.tcl("xschem raw points 1") == "3");
  CHECK(b.tcl("xschem raw values v(out) 1") == "10.0 11.0 12.0");
  CHECK(b.tcl("xschem raw value v(out) 2 1") == "12.0");
  CHECK(b.tcl("xschem raw value v(out) 4") == "11.0");
  CHECK(b.caught("xschem raw value v(out) 3 1") ==
        "1 {xschem raw value: no point 3 in the loaded results}");
  CHECK(b.caught("xschem raw values v(out) 2") == "1 {xschem raw: no dataset 2 in the loaded results}");
  CHECK(b.caught("xschem raw value nope 0") == "1 {xschem raw: no vector nope in the loaded results}");
  // Without a type, the first plot.
  CHECK(b.tcl("xschem raw_read " + b.s.folder().str("w/tb.raw")).empty());
  CHECK(b.tcl("xschem raw sim_type") == "op");
  CHECK(b.tcl("xschem raw value v(out) 0") == "1.5");
  // A failed read keeps the results loaded before.
  CHECK(b.caught("xschem raw_read tb.raw tran").find("1 {xschem raw_read: no tran plot in ") == 0);
  CHECK(b.caught("xschem raw_read missing.raw").find("1 {xschem raw_read: cannot read missing.raw") == 0);
  CHECK(b.tcl("xschem raw sim_type") == "op");
}

TEST_CASE("xschem raw rejects wrong arguments", XSCHEM) {
  Bench b(kOp, false);
  CHECK(b.caught("xschem raw") == "1 {xschem raw: a query is required}");
  CHECK(b.caught("xschem raw nope") == "1 {xschem raw: unknown query \"nope\"}");
  CHECK(b.caught("xschem raw loaded 1") == "1 {xschem raw loaded: wrong number of arguments}");
  CHECK(b.caught("xschem raw value out") == "1 {xschem raw value: wrong number of arguments}");
  CHECK(b.caught("xschem raw_clear x") == "1 {xschem raw_clear: wrong number of arguments}");
  CHECK(b.caught("xschem raw_read") == "1 {xschem raw_read: wrong number of arguments}");
  CHECK(b.caught("xschem simulate a b") == "1 {xschem simulate: wrong number of arguments}");
  CHECK(b.tcl("xschem raw points") == "0");
  CHECK(b.tcl("xschem raw list").empty());
}

// "Simulation launchers": `simulate` is `schematic simulate`, which now runs
// (no SCHEM-SIM-003); `xschem simulate` too.
TEST_CASE("a launcher's simulate starts a job", LAUNCHERS) {
  Bench b(kOp);
  schem::LauncherPermission permission;
  const schem::ConfirmLauncher ask = [](std::string_view) { return true; };
  const auto result =
      schem::run_launcher(*b.s.editor().script.interp, permission, 1, "simulate; xschem simulate; set ::after 1", ask);
  INFO(SchemSession::message(result));
  REQUIRE(result.ok());
  for (const auto& d : result.diagnostics) CHECK(d.code != "SCHEM-SIM-003");
  CHECK(b.s.editor().sim.jobs.ids().size() == 2);
  CHECK(b.tcl("set ::after") == "1");
  CHECK(b.tcl("xschem raw loaded") == "-1");  // xschem-compat ON: `xschem simulate` loads nothing (R7-GOLDEN-2)
}

// "Simulate an IHP testbench", with the fake engine: IHP dc_lv_nmos.sch's
// deck (built as for golden case SCHEM-NL-07) through sim::prepare's raw
// path, then a job. Skipped when the ihp-sg13g2 xschem data set is not
// fetched. Since M9 R7 the raw path accepts the deck: its analyses inside
// `.control` count (R7-SIMCORE-1) and its unresolved `.include
// dc_lv_nmos.save` and relative `.lib cornerMOSlv.lib mos_tt` are commented
// out with SIM-DECK-024 (R7-SIMCORE-2); without the IHP ngspice models in
// the store the models' subcircuits are then undefined and the test skips.
TEST_CASE("Simulate an IHP testbench", SOURCE) {
  using hefesto::test::kIhpSg13g2;
  namespace dl = hefesto::test::devlib;
  const auto tree = hefesto::test::pinned_xschem(kIhpSg13g2);
  if (!tree) SKIP("ihp-sg13g2 xschem data set not fetched (scripts/fetch_pdk.py)");
  const hefesto::platform::Path root = tree->parent_path().parent_path().parent_path();
  const hefesto::platform::Path top = *tree / "sg13g2_tests" / "dc_lv_nmos.sch";
  const auto input =
      schem::pdk_xschemrc_input(root, "ihp-sg13g2", dl::kSharedir, top.parent_path() / ".xschem", top.parent_path());
  dl::NetlistBench bench(input, {root});
  auto document = schem::load_document(bench.files, top, schem::ReadOptions{});
  REQUIRE(document.ok());
  schem::SymbolCache symbols;
  const schem::TclBridge bridge = bench.tcl.bridge();
  const schem::NetlistEnvironment environment{symbols, bench.rc.search_path, bench.files, &bridge, root, 4};
  const auto deck = schem::build_deck(environment, document.value(), schem::DeckOptions{}, {});
  REQUIRE(deck.ok());
  sim::Testbench tb;
  tb.name = "dc_lv_nmos";
  tb.dut = sim::CircuitSource{sim::CircuitSource::Kind::schematic, top.generic_string(), sim::ParasiticMode::none};
  hefesto::editor::EditorState editor;
  sim::DeckContext context;
  context.files = &bench.files;
  context.editor = &editor;
  context.pdk_store = root.generic_string();
  context.base_dir = top.parent_path().generic_string();
  auto prepared = sim::prepare_schematic_deck(tb, deck.value(), context);
  if (!prepared.ok()) {
    // The xschem data set has no ngspice models: its relative `.lib
    // cornerMOSlv.lib mos_tt` is commented out (R7-SIMCORE-2), so the
    // models' subcircuits are undefined (SIM-DECK-007), as ngspice would
    // report them. With the ihp-ngspice models in the store the deck runs.
    if (prepared.error().code == "SIM-DECK-007") SKIP("IHP ngspice models not in the store: " + prepared.error().text);
    FAIL(prepared.error().code + " " + prepared.error().text);
  }
  hefesto::test::simcmd::EngineHost host;
  sim::JobManagerOptions o;
  o.make_engine = [&host]() -> hefesto::diag::Outcome<std::unique_ptr<sim::Engine>> {
    return std::unique_ptr<sim::Engine>(std::make_unique<hefesto::test::simcmd::FakeEngine>(host));
  };
  sim::JobManager jobs(std::move(o));
  const auto id = jobs.submit(std::move(prepared).value(), sim::JobOptions{tb.name, "default", std::nullopt, 1});
  REQUIRE(id.ok());
  for (auto state = jobs.state(id.value()); state == sim::JobState::queued || state == sim::JobState::loading ||
                                             state == sim::JobState::running;
       state = jobs.state(id.value())) {
    (void)jobs.poll_for(std::chrono::milliseconds(5));
  }
  CHECK(jobs.state(id.value()) == sim::JobState::completed);
  CHECK_FALSE(sim::result_vectors(*jobs.record(id.value())).empty());
}

// R5-4 (c) interim, kept for xschem-compat OFF: Hefesto's formats (a
// nested sweep's outer steps are datasets, values as numbers, errors coded).
TEST_CASE("xschem raw formats with xschem-compat OFF", XSCHEM) {
  CHECK_FALSE(schem::raw_formats(false).xschem_texts);
  Bench b(kOp, false);
  CHECK(b.tcl("xschem raw loaded") == "-1");
  CHECK(b.tcl("xschem raw sim_type").empty());
  CHECK(b.tcl("xschem raw datasets") == "0");
  const sim::Plot dc{"DC transfer characteristic",
                     {sim::Vector{"v-sweep", "voltage", false, {0, 1, 0, 1}, {}},
                      sim::Vector{"v(out)", "voltage", false, {0, 1, 2, 3}, {}}}};
  sim::RawWriteOptions options;
  options.binary = false;
  options.date = "Mon Nov 30 12:00:00 2026";
  b.s.folder().write("w/dc.raw", sim::render_raw({dc}, options).value());
  CHECK(b.tcl("xschem raw_read dc.raw").empty());
  CHECK(b.tcl("xschem raw loaded") == "0");
  CHECK(b.tcl("xschem raw datasets") == "2");
  CHECK(b.tcl("xschem raw values OUT 1") == "2.0 3.0");
  CHECK(b.tcl("xschem raw index v(OUT)") == "1");
  CHECK(b.caught("xschem raw frob") == "1 {xschem raw: unknown query \"frob\"}");
}

namespace {

// Golden case SCHEM-SIM-08's raw file (captured from the image's ngspice):
// an op plot, then a nested dc sweep of 9 points.
void stage_sim08(Bench& b) {
  const std::filesystem::path raw = hefesto::test::sim::kGolden / "SCHEM-SIM-08/expected/sim08.raw";
  if (!std::filesystem::exists(raw)) SKIP("SCHEM-SIM-08 capture not present");
  std::filesystem::copy_file(raw, b.s.folder().path() / "w/sim08.raw");
}

}  // namespace

// R7-GOLDEN-3 (approved 2026-12-02; M9 R10): xschem-compat ON copies the
// `xschem raw` results of SCHEM-SIM-08's stdout.txt (and SCHEM-SIM-01's
// `raw values` of one point).
TEST_CASE("xschem raw formats with xschem-compat ON", XSCHEM) {
  CHECK(schem::raw_formats(true).xschem_texts);
  Bench b(kOp, true);
  stage_sim08(b);
  CHECK(b.caught("xschem raw loaded") == "0 -1");
  CHECK(b.caught("xschem raw rawfile") == "1 {No raw file loaded}");
  CHECK(b.caught("xschem raw vars") == "1 {No raw file loaded}");
  CHECK(b.caught("xschem raw value v(out) 0") == "1 {No raw file loaded}");
  CHECK(b.caught("xschem raw_read sim08.raw dc") == "0 1");
  CHECK(b.caught("xschem raw loaded") == "0 0");
  CHECK(b.caught("xschem raw sim_type") == "0 dc");
  CHECK(b.caught("xschem raw vars") == "0 6");
  CHECK(b.caught("xschem raw datasets") == "0 1");  // the nested sweep is one dataset
  CHECK(b.caught("xschem raw points") == "0 9");
  CHECK(b.caught("xschem raw points 0") == "0 9");
  // M9 R13 regression: one name per line as captured, not a Tcl list.
  CHECK(b.caught("xschem raw list") == "0 {v(v-sweep)\nv(b)\nv(in)\nv(out)\ni(v1)\ni(v2)}");
  CHECK(b.caught("xschem raw index v(out)") == "0 3");
  CHECK(b.caught("xschem raw index out") == "0 3");
  CHECK(b.caught("xschem raw index nosuch") == "0 -1");
  CHECK(b.caught("xschem raw points 1") == "0 {}");
  const std::string all = "{0 0.2857142857142858 0.5714285714285715 0.07142857142857144 0.3571428571428572 "
                          "0.6428571428571429 0.1428571428571429 0.4285714285714286 0.7142857142857143 }";
  CHECK(b.caught("xschem raw values v(out)") == "0 " + all);
  CHECK(b.caught("xschem raw values v(out) 1") == "0 {}");
  CHECK(b.caught("xschem raw values v(out) -1") == "0 " + all);
  CHECK(b.caught("xschem raw value v(out) 2") == "0 0.57142857");
  CHECK(b.caught("xschem raw value v(out) 2 1") == "0 0");
  CHECK(b.caught("xschem raw value V(OUT) 4") == "0 0.35714286");
  CHECK(b.caught("xschem raw value v(out) 99") == "0 0");
  CHECK(b.caught("xschem raw value nosuch 0") == "0 {}");
  CHECK(b.caught("xschem raw frob") == "1 {Wrong command}");
  CHECK(b.caught("xschem raw_read sim08.raw op") == "0 1");
  CHECK(b.caught("xschem raw sim_type") == "0 op");
  CHECK(b.caught("xschem raw points") == "0 1");
  CHECK(b.caught("xschem raw value v(out) 0") == "0 1.0285714");
}

// M9 R13 (row R13-SCHEM-2): xschem frees loaded results when it exits and
// prints `free_rawfile(): clearing data` (SCHEM-SIM-01, -09 stderr); the
// headless session's end does the same with xschem-compat ON, and prints
// nothing with it OFF or with nothing loaded.
TEST_CASE("The session's end unloads the xschem results", XSCHEM) {
  for (const bool compat : {true, false}) {
    Bench b(kOp, compat);
    stage_sim08(b);
    std::string err;
    b.s.script().write_stderr = [&](std::string_view text) { err += text; };
    (void)b.caught("xschem raw_read sim08.raw dc");
    err.clear();
    REQUIRE(b.s.editor().schem.at_session_end);
    b.s.editor().schem.at_session_end();
    CHECK(err == (compat ? "free_rawfile(): clearing data\n" : ""));
    CHECK(b.tcl("xschem raw loaded") == "-1");
    err.clear();
    b.s.editor().schem.at_session_end();  // nothing loaded now
    CHECK(err.empty());
    b.s.script().write_stderr = nullptr;
  }
}

// M9 R13 (row R13-SCHEM-1; SCHEM-SIM-09): with xschem-compat ON, `xschem
// simulate` also writes the job's result where xschem's simulator leaves
// its raw file, `<netlist folder>/<schematic name>.raw`, so the callback's
// `xschem raw_read` of that file loads it. OFF writes nothing there.
TEST_CASE("xschem simulate leaves the raw file in the netlist folder with xschem-compat ON", XSCHEM LAUNCHERS) {
  for (const bool compat : {true, false}) {
    Bench b(kOp, compat);
    const std::string raw = b.s.folder().str("w/tb.raw");
    (void)b.caught("xschem simulate {set ::read [xschem raw_read " + raw + " op]}");
    CHECK(std::filesystem::exists(raw) == compat);
    if (compat) {
      CHECK(b.tcl("set ::read") == "1");
      CHECK(b.tcl("xschem raw value v(out) 0") == "1.2");
    }
  }
}

// R7-GOLDEN-1 (approved 2026-12-02; M9 R10): with xschem-compat ON,
// `xschem raw_read` unloads first and returns 1 or 0 without an error; the
// load and unload lines go to stderr (SCHEM-SIM-08's stderr.txt). OFF keeps
// the error and the results loaded before.
TEST_CASE("xschem raw_read with xschem-compat ON", XSCHEM) {
  Bench b(kOp, true);
  stage_sim08(b);
  std::string err;
  b.s.script().write_stderr = [&](std::string_view text) { err += text; };
  const std::string raw = b.s.folder().str("w/sim08.raw");
  CHECK(b.caught("xschem raw_read sim08.raw dc") == "0 1");
  CHECK(b.caught("xschem raw_read") == "0 0");  // no file: unloads
  CHECK(b.caught("xschem raw loaded") == "0 -1");
  CHECK(b.caught("xschem raw_read sim08.raw op") == "0 1");
  CHECK(b.caught("xschem raw_read sim08.raw") == "0 1");
  CHECK(b.caught("xschem raw_read missing.raw") == "0 0");
  CHECK(b.caught("xschem raw loaded") == "0 -1");
  CHECK(b.caught("xschem raw_clear") == "0 {}");
  CHECK(err == "Raw file data read: " + raw + "\npoints=9, vars=6, datasets=1 sim_type=dc\n"
               "free_rawfile(): clearing data\n"
               "Raw file data read: " + raw + "\npoints=1, vars=5, datasets=1 sim_type=op\n"
               "free_rawfile(): clearing data\n"
               "Raw file data read: " + raw + "\npoints=1, vars=5, datasets=1 sim_type=op\n"
               "free_rawfile(): clearing data\n"
               "raw_read(): failed to open file missing.raw for reading\n");
}

TEST_CASE("xschem raw_read with xschem-compat OFF keeps the results on failure", XSCHEM) {
  Bench b(kOp, false);
  stage_sim08(b);
  std::string err;
  b.s.script().write_stderr = [&](std::string_view text) { err += text; };
  CHECK(b.caught("xschem raw_read sim08.raw dc") == "0 {}");
  CHECK(b.caught("xschem raw_read missing.raw").starts_with("1 {xschem raw_read: cannot read missing.raw"));
  CHECK(b.caught("xschem raw sim_type") == "0 dc");
  CHECK(err.empty());
}

// R7-GOLDEN-2 (approved 2026-12-02; M9 R10): with xschem-compat ON,
// `xschem simulate <callback>` loads nothing before the callback (which
// loads the results itself) and returns empty (SCHEM-SIM-09).
TEST_CASE("xschem simulate with xschem-compat ON loads nothing before the callback", XSCHEM LAUNCHERS) {
  Bench b(kOp, true);
  std::string out;
  b.s.script().write_stdout = [&](std::string_view text) { out += text; };
  CHECK(b.caught("xschem simulate {set ::called [xschem raw loaded]}") == "0 {}");
  CHECK(b.tcl("set ::called") == "-1");
  CHECK(b.tcl("xschem raw loaded") == "-1");
  CHECK(b.s.editor().sim.jobs.ids().size() == 1);
  CHECK(out == "Simulation started: execution ID: 0\n");
  const std::string stored = b.s.schem().last_simulation_result.generic_string();
  CHECK(b.caught("xschem simulate {set ::read [xschem raw_read " + stored + "]}") == "0 {}");
  CHECK(b.tcl("set ::read") == "1");
  CHECK(b.tcl("xschem raw value out 0") == "1.2");
  CHECK(out.ends_with("Simulation started: execution ID: 1\n"));
}

// R5-4 (d), approved 2026-12-01: `-corner` only labels the job; the deck
// (with the schematic's own corner lines) is the same.
TEST_CASE("Simulate with a corner label", TABLE) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Bench b("V1 in 0 1\n.param corner=tt\n.op", compat);
    const std::string plain = b.tcl("schematic simulate -wait");
    const std::string labelled = b.tcl("schematic simulate -wait -corner ss");
    REQUIRE(b.record(labelled) != nullptr);
    CHECK(b.record(labelled)->options.corner == "ss");
    CHECK(b.record(plain)->options.corner == "default");
    const auto deck = [&](const std::string& id) { return b.s.folder().read("sim/" + id + "/deck.spice"); };
    CHECK(deck(plain) == deck(labelled));
    CHECK(deck(labelled).find(".param corner=tt") != std::string::npos);
  }
}

// R5-4 (e), approved 2026-12-01: a launcher's `xschem raw_read` of a missing
// file stops the launcher (a Tcl error, SCHEM-SIM-006), not a skipped
// command.
TEST_CASE("Unreadable raw file stops the launcher", LAUNCHERS) {
  {
    Bench b(kOp, false);  // xschem-compat ON: raw_read returns 0 (R7-GOLDEN-1, "xschem raw_read with xschem-compat ON")
    schem::LauncherPermission permission;
    const schem::ConfirmLauncher ask = [](std::string_view) { return true; };
    const auto result = schem::run_launcher(*b.s.editor().script.interp, permission, 1,
                                            "xschem raw_read missing.raw; set ::after 1", ask);
    CHECK_FALSE(result.ok());
    CHECK(SchemSession::message(result).starts_with("xschem raw_read: cannot read missing.raw"));
    for (const auto& d : result.diagnostics) CHECK(d.code != "SCHEM-SIM-003");
    CHECK(b.tcl("info exists ::after") == "0");
  }
}
