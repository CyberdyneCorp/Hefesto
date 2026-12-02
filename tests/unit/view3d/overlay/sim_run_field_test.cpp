// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Current density from a real M9 job (task 15.4, verification on a
// simulation result of a small cell): NL-RES-01's inverter-and-wire cell
// `wire` (port `in` added) as the layout DUT of a testbench in parasitic
// mode `rc`, prepared by the `sim` command (extraction, `extresist`, the
// netlister and the net-name map), submitted to sim::JobManager, and read
// back through sim::OverlayFeed and SimFieldSource over the `.res.ext` /
// `.ext` the preparation wrote. No synthetic feed.
//
// The engine replays a stored ngspice result: tests/data/view3d/overlay/
// wire_op.spice is the deck the job loads (checked line by line, so the
// result belongs to it) and wire_op.raw the ASCII raw file ngspice-45.2
// wrote for it (`SPICE_ASCIIRAWFILE=1 ngspice -b -r wire_op.raw
// wire_op.spice`). If the deck preparation changes, regenerate both.
//
// Operating point with `in` at 0.9 V: both transistors conduct, so the
// crowbar current runs through R2 (out.t0 -> out.t1, the pfet drain to
// the nfet drain); R1 and R0 lead to gates only.
//
// M9 R7 (SIMLAYOUT) closed the three M9 gaps this run first showed: the
// rnodes `out.t0`..`out.t3` are rnode entries of net `out` (extresist
// killed `out`), named on the conductor rather than the n-well under
// `out.t0`, and every extresist resistor has its segment width (2 units of
// metal1, 0.2 µm) and thickness (0.05 µm) from the layout, so the feed
// gives a linear current density.
//
// Owner: OVERLAY (M10 3D task 15.4).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/sim/engine/job_manager.hpp"
#include "hefesto/sim/probe/overlay_feed.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "hefesto/sim/session.hpp"
#include "hefesto/view3d/overlay/capacitance.hpp"
#include "hefesto/view3d/overlay/field.hpp"
#include "hefesto/view3d/overlay/resistance.hpp"
#include "hefesto/view3d/overlay/sim_field.hpp"
#include "overlay_fixture.hpp"

namespace ov = hefesto::view3d::overlay;
namespace sim = hefesto::sim;
namespace diag = hefesto::diag;
using ov::test::OverlaySession;

namespace {

constexpr const char* kTags = "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]";

std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> out;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    out.push_back(line);
  }
  return out;
}

/// What the replay engine was given.
struct Replay {
  std::vector<std::string> deck;
};

/// An engine that runs any deck to the stored ngspice result.
class ReplayEngine final : public sim::Engine {
 public:
  ReplayEngine(std::shared_ptr<Replay> seen, std::vector<sim::Vector> vectors)
      : seen_(std::move(seen)), vectors_(std::move(vectors)) {}
  void set_callbacks(sim::EngineCallbacks callbacks) override { callbacks_ = std::move(callbacks); }
  diag::Status load(const std::vector<std::string>& deck, const sim::LoadOptions& /*options*/) override {
    seen_->deck = deck;
    callbacks_.on_state(sim::EngineState::loaded);
    return diag::Done{};
  }
  diag::Status run() override {
    callbacks_.on_state(sim::EngineState::running);
    callbacks_.on_state(sim::EngineState::loaded);
    return diag::Done{};
  }
  diag::Status pause() override { return diag::make("SIM-ENGINE-010", "no analysis is running"); }
  diag::Status resume() override { return diag::make("SIM-ENGINE-011", "engine busy"); }
  diag::Status cancel() override { return diag::Done{}; }
  diag::Outcome<std::vector<sim::Vector>> vectors() const override { return vectors_; }

 private:
  std::shared_ptr<Replay> seen_;
  std::vector<sim::Vector> vectors_;
  sim::EngineCallbacks callbacks_;
};

std::string ok(OverlaySession& o, const std::string& line) {
  const auto r = o.s.run(line);
  INFO(line << ": " << (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
  REQUIRE(r.ok());
  return r.value.to_string();
}

/// The stored result's vectors (one operating-point plot).
std::vector<sim::Vector> stored_vectors() {
  const auto plots = sim::parse_raw(ov::test::data_file("wire_op.raw"), "wire_op.raw");
  REQUIRE(plots.ok());
  REQUIRE(plots.value().size() == 1);
  return plots.value().front().vectors;
}

/// The stored result's voltage of `node` (`v(<node>)`).
double volts(const std::vector<sim::Vector>& vectors, const std::string& node) {
  for (const sim::Vector& v : vectors) {
    if (v.name == node || v.name == "v(" + node + ")") {
      REQUIRE(v.real.size() == 1);
      return v.real.front();
    }
  }
  FAIL("no vector of " << node);
  return 0.0;
}

/// Runs the testbench of the file comment and returns the completed job.
sim::Job run_wire(OverlaySession& o, const std::shared_ptr<Replay>& seen) {
  std::string mag = ov::test::nl_res01("input/wire.mag");
  const std::string label = "rlabel metal1 0 -8 0 -8 0 in\n";
  mag.replace(mag.find(label), label.size(), label + "port 1 nsew\n");
  o.s.load("wire", mag);
  const std::vector<sim::Vector> vectors = stored_vectors();
  sim::JobManagerOptions options;
  options.make_engine = [seen, vectors]() -> diag::Outcome<std::unique_ptr<sim::Engine>> {
    return std::unique_ptr<sim::Engine>(std::make_unique<ReplayEngine>(seen, vectors));
  };
  options.pool = sim::PoolInputs{16, 0, 0, 1};
  o.s.editor.sim.jobs = sim::JobManager(std::move(options));
  o.s.editor.sim.engine = sim::EngineStatus::available;
  ok(o, "sim testbench new tb");
  ok(o, "sim dut layout wire -parasitics rc");
  ok(o, "sim bind in in");
  ok(o, "sim source Vdd VDD 0 dc 1.8 -supply");
  ok(o, "sim source Vin in 0 dc 0.9");
  ok(o, "sim extra add .model nfet nmos level=1 vto=0.5 kp=1e-3");
  ok(o, "sim extra add .model pfet pmos level=1 vto=-0.5 kp=1e-3");
  ok(o, "sim analysis add op");
  const std::string id = ok(o, "sim run -wait");
  const sim::JobRecord* record = o.s.editor.sim.jobs.record(id);
  REQUIRE(record != nullptr);
  REQUIRE(record->job.state == sim::JobState::completed);
  return record->job;
}

ov::GeometryOptions geometry(bool compat) {
  ov::GeometryOptions geo;
  geo.magic_compat = compat;
  return geo;
}

}  // namespace

TEST_CASE("Current density from a simulation result: a real M9 job of a small cell", kTags) {
  const std::vector<sim::Vector> result = stored_vectors();
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    const auto seen = std::make_shared<Replay>();
    const sim::Job job = run_wire(o, seen);
    // The stored result is ngspice's run of exactly this deck.
    CHECK(seen->deck == lines_of(ov::test::data_file("wire_op.spice")));

    // M9 tags the job with its layout DUT, so the 3D tab binds it to `wire`.
    CHECK(job.dut == "wire");
    REQUIRE(job.names != nullptr);
    REQUIRE(job.resistors != nullptr);
    REQUIRE(job.resistors->size() == 3);

    // The feed: one edge per extresist resistor of the deck, in its order,
    // I = (V(node1) - V(node2)) / R from the stored vectors and the deck's
    // resistor values, as given.
    const auto currents = sim::OverlayFeed{}.currents(job, 0.0);
    REQUIRE(currents.ok());
    REQUIRE(currents.value().size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
      const sim::ResistorEdge& r = (*job.resistors)[i];
      CAPTURE(r.name);
      CHECK(currents.value()[i].amps ==
            (volts(result, "xdut." + r.node1) - volts(result, "xdut." + r.node2)) / r.ohms);
    }
    const sim::ResistorEdge& r2 = (*job.resistors)[2];
    CHECK(r2.name == "R2");
    CHECK(r2.node1 == "out.t0");
    CHECK(r2.node2 == "out.t1");
    CHECK(std::fabs(currents.value()[2].amps - 1.6e-4) < 1e-7);  // the supply's 160 uA

    // The rnodes are entries of net `out`, by their rnode names; no entry
    // but the well's own is named after the n-well.
    std::size_t rnodes = 0;
    for (const sim::NetNameEntry& e : job.names->entries()) {
      CAPTURE(e.spice_name);
      if (!e.rnode.empty()) {
        ++rnodes;
        CHECK(e.layout_name == "out");
        CHECK(e.rnode == e.spice_name);
      } else if (e.spice_name != "well_n8_8#") {
        CHECK(e.layout_name != "well_n8_8#");
      }
    }
    CHECK(rnodes == 4);
    const sim::NetNameEntry* vdd = job.names->find_spice_name("VDD");
    REQUIRE(vdd != nullptr);
    CHECK(vdd->layout_name == "VDD");
    const sim::EdgeCurrent& e2 = currents.value()[2];
    CHECK(e2.net == "out");
    CHECK(e2.node1 == "out.t0");
    CHECK(e2.node2 == "out.t1");
    // Each segment is metal1, 2 units (0.2 µm) wide and 0.05 µm thick.
    for (std::size_t i = 0; i < 3; ++i) {
      const sim::ResistorEdge& r = (*job.resistors)[i];
      CAPTURE(r.name);
      REQUIRE(r.width_um.has_value());
      CHECK(std::fabs(*r.width_um - 0.2) < 1e-9);
      REQUIRE(r.thickness_um.has_value());
      CHECK(std::fabs(*r.thickness_um - 0.05) < 1e-9);
      const sim::EdgeCurrent& e = currents.value()[i];
      REQUIRE(e.linear_density.has_value());
      CHECK(*e.linear_density == std::fabs(e.amps) * 1e3 / *r.width_um);
      REQUIRE(e.volumetric_density.has_value());
    }
    CHECK(std::fabs(*e2.linear_density - 0.8) < 1e-3);  // 0.16 mA over 0.2 µm

    // The overlay over the network and nodes the preparation wrote.
    ov::ResistanceOptions res_options;
    res_options.magic_compat = compat;
    const auto network = ov::read_resistance(o.ctx, "wire", res_options);
    REQUIRE(network.ok());
    ov::CapacitanceOptions cap_options;
    cap_options.magic_compat = compat;
    const auto nodes = ov::read_capacitance(o.ctx, "wire", cap_options);
    REQUIRE(nodes.ok());
    ov::SimFieldOptions options;
    options.run_id = job.id;  // an op run: no time point
    const ov::SimFieldSource source(ov::overlay_feed_currents(sim::OverlayFeed{}, job), network.value(),
                                    o.s.editor.technology.get(), options, &nodes.value());
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    const ov::FieldSet& fs = set.value();
    CHECK(fs.run_id == job.id);
    CHECK_FALSE(fs.time.has_value());
    // Every edge is placed and has M9's linear density as its value.
    CHECK(fs.no_position == 0);
    REQUIRE(fs.samples.size() == 3);
    CHECK(fs.samples[2].key == "out:out.t0-out.t1");
    CHECK(fs.no_value == 0);
    for (std::size_t i = 0; i < 3; ++i) {
      CHECK(fs.samples[i].value == *currents.value()[i].linear_density);
    }

    const ov::OverlayScene scene =
        ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"), fs, geometry(compat));
    CHECK(scene.kind == ov::OverlayKind::current_density);
    CHECK(scene.legend.title == "current.density");
    CHECK(scene.legend.unit == "mA/µm");
    CHECK(scene.dataset.run_id == job.id);
    CHECK(scene.legend.notice.find("Run " + job.id) != std::string::npos);
    CHECK(scene.notice.find("have no current.density value") == std::string::npos);
    REQUIRE_FALSE(scene.prisms.empty());
    CHECK(std::any_of(scene.prisms.begin(), scene.prisms.end(),
                      [](const ov::ColoredPrism& p) { return p.rgb != ov::kNoDataColor; }));
  }
}
