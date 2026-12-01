// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `layout <cell>` source through the `sim` command (M9 R5 fix pass,
// review of PR #155; simulation-netlist-preparation "Layout DUT netlist
// generation", "Parasitic modes", "Net name map"; simulation-ui-and-
// crossprobe "Data feed to 3D overlays"): the command's deck preparation
// extracts with the command's subtree loader (an unread subcell is read),
// passes the session's magic-compat to the node naming, does not re-run
// `extresist` for cells it never writes a `.res.ext` for, and tags run-set
// points with the DUT of the deck they run. The session is the `extract`
// tests' (exttest technology, in memory) with a fake engine.
//
// Owner: SIMDECK.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../extract/command/run_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/sim/engine/job_manager.hpp"
#include "hefesto/sim/session.hpp"

namespace sim = hefesto::sim;
namespace diag = hefesto::diag;

using extcmd_test::mag;
using extcmd_test::Session;
using extcmd_test::use;

namespace {

/// Runs every deck at once to a one-point plot; a deck holding the line
/// `fail-run` (an extra comment line) fails.
class QuickEngine final : public sim::Engine {
 public:
  void set_callbacks(sim::EngineCallbacks callbacks) override { callbacks_ = std::move(callbacks); }
  diag::Status load(const std::vector<std::string>& deck, const sim::LoadOptions& /*options*/) override {
    fail_ = std::any_of(deck.begin(), deck.end(),
                        [](const std::string& l) { return l.find("fail-run") != std::string::npos; });
    callbacks_.on_state(sim::EngineState::loaded);
    return diag::Done{};
  }
  diag::Status run() override {
    callbacks_.on_state(sim::EngineState::running);
    if (fail_) {
      callbacks_.on_error("Error: Timestep too small");
    }
    callbacks_.on_state(sim::EngineState::loaded);
    return diag::Done{};
  }
  diag::Status pause() override { return diag::make("SIM-ENGINE-010", "no analysis is running"); }
  diag::Status resume() override { return diag::make("SIM-ENGINE-011", "engine busy"); }
  diag::Status cancel() override { return diag::Done{}; }
  diag::Outcome<std::vector<sim::Vector>> vectors() const override {
    return std::vector<sim::Vector>{sim::Vector{"v(x)", "voltage", false, {1.0}, {}}};
  }

 private:
  sim::EngineCallbacks callbacks_;
  bool fail_ = false;
};

void install_engine(Session& s) {
  sim::JobManagerOptions o;
  o.make_engine = []() -> diag::Outcome<std::unique_ptr<sim::Engine>> {
    return std::unique_ptr<sim::Engine>(std::make_unique<QuickEngine>());
  };
  o.pool = sim::PoolInputs{16, 0, 0, 2};
  s.editor.sim.jobs = sim::JobManager(std::move(o));
  s.editor.sim.engine = sim::EngineStatus::available;
}

std::string ok(Session& s, const std::string& line) {
  const auto r = s.run(line);
  INFO(line << ": " << (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
  REQUIRE(r.ok());
  return r.value.to_string();
}

void layout_testbench(Session& s, const std::string& cell, const std::string& mode) {
  ok(s, "sim testbench new tb");
  ok(s, "sim dut layout " + cell + " -parasitics " + mode);
  ok(s, "sim analysis add op");
}

const sim::Job& job_of(Session& s, const std::string& id) {
  const sim::JobRecord* rec = s.editor.sim.jobs.record(id);
  REQUIRE(rec != nullptr);
  return rec->job;
}

}  // namespace

// The `extract` command's subtree loader reads the unread subcell of a
// hierarchical DUT before extraction; the command's preparation passed a
// bare request ("nothing is read"), so the subcell was never extracted.
TEST_CASE("A layout DUT's unread subcell is read and extracted",
          "[cap:simulation-netlist-preparation][req:Layout DUT netlist generation]") {
  for (const bool compat : {true, false}) {
    Session s(compat);
    s.file("leaf.mag", mag("<< metal1 >>\nrect 0 0 10 4\n<< labels >>\nrlabel metal1 2 2 2 2 0 a\n"));
    s.load("top", mag("<< metal1 >>\nrect 0 10 4 14\n" + use("leaf", "l0") + use("leaf", "l1", 20, 0)));
    const hefesto::db::CellDef* leaf = s.editor.cells.find("leaf");
    REQUIRE((leaf == nullptr || !leaf->flags().available));
    layout_testbench(s, "top", "none");
    (void)ok(s, "sim deck");
    CHECK(s.exists("top.ext"));
    CHECK(s.exists("leaf.ext"));
    leaf = s.editor.cells.find("leaf");
    REQUIRE(leaf != nullptr);
    CHECK(leaf->flags().available);
  }
}

// Review of PR #155, finding 4: the label order of a net (Q-EXTRACT-4
// differs by magic-compat) does not change the map's layout name, because
// sim::node_name keeps the preferred of all of the node's name labels
// (SimGetNodeName's loop; equal shapes: the greater string), so a gate
// labelled `x@`, `a`, `b` is `b` in both modes; and a `sim run` of a layout
// source tags its job with the DUT cell.
TEST_CASE("The map's layout name does not depend on the label order",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    for (const char* labels : {"rlabel poly 1 5 1 5 0 x@\nrlabel poly 1 5 1 5 0 a\nrlabel poly 1 -1 1 -1 0 b\n",
                               "rlabel poly 1 -1 1 -1 0 b\nrlabel poly 1 5 1 5 0 a\nrlabel poly 1 5 1 5 0 x@\n"}) {
      Session s(compat);
      s.load("lab", mag(std::string{"<< nfet >>\nrect 0 0 2 4\n<< ndiff >>\nrect -3 0 0 4\nrect 2 0 5 4\n"
                                    "<< poly >>\nrect 0 -2 2 0\nrect 0 4 2 6\n<< labels >>\n"
                                    "rlabel ndiff -2 2 -2 2 0 s\nrlabel ndiff 3 2 3 2 0 d\n"} +
                        labels));
      install_engine(s);
      layout_testbench(s, "lab", "none");
      const std::string id = ok(s, "sim run");
      const sim::Job& job = job_of(s, id);
      CHECK(job.dut == "lab");
      REQUIRE(job.names != nullptr);
      std::vector<std::string> names;
      for (const sim::NetNameEntry& e : job.names->entries()) {
        names.push_back(e.layout_name);
      }
      std::sort(names.begin(), names.end());
      CHECK(names == std::vector<std::string>{"b", "d", "s"});
    }
  }
}

// Mode rc: `extresist` writes `.res.ext` files only for the DUT cell and its
// subcells with ports, so a portless subcell never has one; it no longer
// makes every preparation run `extresist` again.
TEST_CASE("Mode rc does not re-run extresist for a subcell without ports",
          "[cap:simulation-netlist-preparation][req:Parasitic modes]") {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Session s(compat);
    s.file("leaf.mag", mag("<< metal1 >>\nrect 0 0 10 4\n"));
    s.load("top", mag("<< metal1 >>\nrect 0 10 4 14\n<< labels >>\nrlabel metal1 1 11 1 11 0 p\nport 1 nsew\n" +
                      use("leaf", "l0")));
    layout_testbench(s, "top", "rc");
    (void)ok(s, "sim deck");
    REQUIRE(s.exists("leaf.ext"));
    // `extresist` writes in the current directory (no `extract path`).
    hefesto::platform::FileSystem& fs = s.files();
    const hefesto::platform::Path res{"top.res.ext"};
    REQUIRE(fs.exists(res));
    CHECK_FALSE(fs.exists(hefesto::platform::Path{"leaf.res.ext"}));
    auto text = fs.read(res);
    REQUIRE(text.ok());
    REQUIRE(fs.write_atomic(res, text.value() + "* marker\n").ok());
    (void)ok(s, "sim deck");
    text = fs.read(res);
    REQUIRE(text.ok());
    CHECK(text.value().ends_with("* marker\n"));  // not rewritten
  }
}

// Run-set points take the DUT of the deck they run: a re-run after the
// testbench's DUT changed still names the cell of the run set's deck.
TEST_CASE("Run-set points of a layout DUT carry the cell of their deck",
          "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]") {
  Session s;
  s.load("inv", mag("<< metal1 >>\nrect 0 0 10 4\n<< labels >>\nrlabel metal1 2 2 2 2 0 A\nport 1 nsew\n"));
  s.file("buf.mag", mag("<< metal1 >>\nrect 0 0 10 4\n<< labels >>\nrlabel metal1 2 2 2 2 0 Z\nport 1 nsew\n"));
  install_engine(s);
  layout_testbench(s, "inv", "none");
  ok(s, "sim extra add * fail-run");  // the points fail, so one can run again
  ok(s, "sim sweep add temp list 0 1");
  (void)s.run("sim runset run -wait");
  REQUIRE(s.editor.sim.run_sets.size() == 1);
  const sim::RunSet& set = s.editor.sim.run_sets.front();
  REQUIRE(set.records.size() == 2);
  for (const auto& record : set.records) {
    CHECK(job_of(s, record.job).dut == "inv");
  }
  ok(s, "sim dut layout buf");
  const std::string rerun = ok(s, "sim runset rerun " + set.spec.id + " 0");
  CHECK(job_of(s, rerun).dut == "inv");
}
