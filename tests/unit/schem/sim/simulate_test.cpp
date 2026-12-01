// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R5 (openspec/changes/m9-lvs-simulation task 16.1): `schematic simulate`
// runs the active testbench as a `schematic <file>` source through
// sim::prepare and the editor's job manager (a fake engine here: an `.op`
// deck gives `out` = 1.2 V); the launchers' `simulate` runs; `xschem
// simulate`, `xschem raw_read`, `xschem raw` and `xschem raw_clear` over the
// loaded results. Both modes of `xschem-compat` behave the same (proposed
// row of M9 R5: the result formats are Hefesto's until the task 3.9
// captures pin xschem's).
//
// Owner: SCHEMSIM.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "../../sim/cmd/sim_fixture.hpp"
#include "../cmd/cmd_fixture.hpp"
#include "../devlib/netlist_support.hpp"
#include "hefesto/schem/file/save.hpp"
#include "hefesto/schem/sim/deck.hpp"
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
    REQUIRE(rec->vectors.size() == 1);
    CHECK(rec->vectors[0].real == std::vector<double>{1.2});
    CHECK(b.host.loads == 1);
    // The deck is the schematic's netlist, stored like `sim run -wait`'s.
    const std::string deck = b.s.folder().read("sim/" + id + "/deck.spice");
    CHECK(deck.starts_with("** sch_path: "));
    CHECK(deck.find("\nR1 in GND 1k\n") != std::string::npos);
    CHECK(deck.find("\n.op\n") != std::string::npos);
    CHECK(deck.ends_with(".end\n"));
    CHECK(std::filesystem::exists(b.s.folder().path() / "sim" / id / "result.raw"));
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

TEST_CASE("xschem simulate loads the job's results and runs its callback", XSCHEM LAUNCHERS) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Bench b(kOp, compat);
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

TEST_CASE("xschem raw_read loads a plot of a raw file by analysis", XSCHEM) {
  Bench b(kOp);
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
  Bench b(kOp);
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
  CHECK(b.tcl("xschem raw loaded") == "0");
}

// "Simulate an IHP testbench", with the fake engine: IHP dc_lv_nmos.sch's
// deck (built as for golden case SCHEM-NL-07) through sim::prepare's raw
// path, then a job. Skipped when the ihp-sg13g2 xschem data set is not
// fetched, and while simulation-netlist-preparation refuses this deck (open
// items of M9 R5 for SIMDECK: its analyses are only inside `.control`,
// SIM-DECK-008; its `.include dc_lv_nmos.save` and relative `.lib
// cornerMOSlv.lib mos_tt` name no file, SIM-DECK-001 and SIM-DECK-016).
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
    const std::string code = prepared.error().code;
    if (code == "SIM-DECK-008" || code == "SIM-DECK-001" || code == "SIM-DECK-016") {
      SKIP("deck refused by the raw path (" + code + ": " + prepared.error().text + "); SIMDECK open item of M9 R5");
    }
    FAIL(code + " " + prepared.error().text);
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
  CHECK_FALSE(jobs.record(id.value())->vectors.empty());
}
