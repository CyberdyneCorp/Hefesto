// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R7 (openspec/changes/m9-lvs-simulation task 16.2): operating-point
// annotation (schem/sim/annotate.hpp, `schematic annotate`, `xschem
// annotate_op`), waveform cross-probing (`schematic probe`, the schematic
// side of sim::probe_vectors, trace to schematic), embedded graphs
// (schem/sim/graph.hpp) and results interchange with xschem (raw read and
// write). The simulations run on the fake engine of the `sim` command tests
// (an `.op` deck gives `out` = 1.2 V). Both modes of `xschem-compat` behave
// the same until the task 3.9 captures pin xschem's outputs (R5-4 (c)
// interim; proposed rows R7-SCHEMSIM-n).
//
// Owner: SCHEMSIM.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../sim/cmd/sim_fixture.hpp"
#include "../cmd/cmd_fixture.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/schem/sim/annotate.hpp"
#include "hefesto/schem/sim/crossprobe.hpp"
#include "hefesto/schem/sim/graph.hpp"
#include "hefesto/schem/sim/raw_data.hpp"
#include "hefesto/schem/tcl/permission.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "sim_support.hpp"

namespace schem = hefesto::schem;
namespace sim = hefesto::sim;
using hefesto::test::SchemSession;

#define ANNOTATION "[cap:schematic-simulation-integration][req:Operating-point annotation]"
#define CROSSPROBE "[cap:schematic-simulation-integration][req:Waveform cross-probing]"
#define GRAPHS "[cap:schematic-simulation-integration][req:Embedded graphs]"
#define INTERCHANGE "[cap:schematic-simulation-integration][req:Results interchange with xschem]"
#define LAUNCHERS "[cap:schematic-simulation-integration][req:Simulation launchers]"
#define TABLE "[cap:schematic-command][req:Subcommand table]"
#define XSCHEM "[cap:schematic-command][req:xschem compatibility command]"

namespace {

constexpr const char* kHeader = "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n";

sim::Vector vec(std::string name, std::vector<double> values) {
  return sim::Vector{std::move(name), "voltage", false, std::move(values), {}};
}

schem::OpValues op(std::vector<sim::Vector> vectors) {
  return schem::OpValues{schem::raw_results("tb.raw", sim::Plot{"Operating Point", std::move(vectors)}), 0};
}

std::string text(const schem::OpValues* values, std::string_view token, const schem::SpiceGetScope& scope = {}) {
  return schem::spice_get_text(values, token, scope).value_or("<none>");
}

// The process's working folder for one test (the `sim/` result store).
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

// A schematic session with a fake engine and an open testbench: R1 between
// `in` and `out`, R2 from `out` to GND, code block `code`.
struct Bench {
  SchemSession s;
  WorkingFolder cwd{s.folder().path()};
  hefesto::test::simcmd::EngineHost host;

  explicit Bench(const std::string& code = "V1 in 0 1\n.op", bool compat = true) {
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
                                     "C {lab_pin.sym} 0 30 0 0 {name=l2 lab=out}\n"
                                     "C {res.sym} 200 0 0 0 {name=R2 value=1k}\n"
                                     "N 0 30 200 -30 {}\n"
                                     "C {gnd.sym} 200 30 0 0 {name=l3 lab=GND}\n"
                                     "C {code.sym} 400 0 0 0 {name=s1 only_toplevel=false value=\"" +
                                     code + "\"}\n");
    REQUIRE(s.schematic({"open", s.folder().str("w/tb.sch")}).ok());
  }

  std::string tcl(const std::string& script) {
    const auto r = s.tcl(script);
    INFO(script << ": " << SchemSession::message(r));
    REQUIRE(r.ok());
    return r.value.to_string();
  }
  const schem::Document& document() { return s.schem().documents.back().document; }
  // The annotation text of `token` on instance `instance`, at the top.
  std::string annotated(std::size_t instance, std::string_view token) {
    const schem::SpiceGetScope scope = schem::spice_get_scope(s.schem(), {}, document(), instance);
    return text(s.schem().annotation.get(), token, scope);
  }
};

// An ngspice ASCII raw file of an operating point, as an ngspice run started
// from xschem writes it.
constexpr const char* kXschemOpRaw =
    "Title: * tb.sch\n"
    "Date: Mon Nov 30 12:00:00  2026\n"
    "Plotname: Operating Point\n"
    "Flags: real\n"
    "No. Variables: 3\n"
    "No. Points: 1\n"
    "Variables:\n"
    "\t0\tv(in)\tvoltage\n"
    "\t1\tv(out)\tvoltage\n"
    "\t2\ti(v1)\tcurrent\n"
    "Values:\n"
    " 0\t1.000000000000000e+00\n"
    "\t4.000000000000000e-01\n"
    "\t-6.000000000000000e-04\n";

}  // namespace

// ---- Operating-point annotation --------------------------------------------

TEST_CASE("Node voltage label", ANNOTATION) {
  const schem::OpValues values = op({vec("v(out)", {1.2345678})});
  schem::SpiceGetScope scope;
  scope.pin_nets = {"out"};
  CHECK(text(&values, "spice_get_voltage", scope) == "1.235");
  CHECK(schem::spice_get_text(&values, "spice_get_voltage", scope, 6) == "1.23457");  // ev_precision 6
  CHECK(text(&values, "#0:spice_get_voltage", scope) == "1.235");
  // A vector not in the results shows `-`; GND and 0 show 0.0; nothing
  // loaded shows nothing.
  scope.pin_nets = {"nope"};
  CHECK(text(&values, "spice_get_voltage", scope) == "-");
  scope.pin_nets = {"gnd"};
  CHECK(text(&values, "spice_get_voltage", scope) == "0.0");
  CHECK(text(&values, "spice_get_voltage(0)", scope) == "0.0");
  CHECK(text(nullptr, "spice_get_voltage", scope).empty());
  CHECK(text(&values, "name", scope) == "<none>");  // not a spice_get token
}

TEST_CASE("Small current", ANNOTATION) {
  const schem::OpValues values = op({vec("@m1[id]", {2.5e-5}), vec("@m.x1.m2[id]", {-3e-3}),
                                     vec("@m1[gm]", {1.5e-4}), vec("v1#branch", {-6e-4})});
  schem::SpiceGetScope scope;
  scope.device = "m1";
  CHECK(text(&values, "spice_get_current", scope) == "25u");
  CHECK(text(&values, "spice_get_current_gm", scope) == "150u");
  CHECK(text(&values, "spice_get_current(v1)", scope) == "-600u");
  scope.device = "x1.m2";  // inside a subcircuit: ngspice's `@m.x1.m2[...]`
  CHECK(text(&values, "spice_get_current", scope) == "-3m");
  scope.device = "r9";
  CHECK(text(&values, "spice_get_current", scope) == "-");
  CHECK(text(&values, "spice_get_node i(\\@m1[id]) A", scope) == "25uA");
  CHECK(text(&values, "spice_get_node v(gnd)", scope) == "0");  // an expression's value
  // Arithmetic over vectors is pending (SCHEM-SIM-02): `-`.
  CHECK(text(&values, "spice_get_node v(a)-v(b)", scope) == "-");
}

TEST_CASE("Voltages in the instance's scope and between pins", ANNOTATION) {
  const schem::OpValues values = op({vec("v(x2.a)", {0.5}), vec("v(vdd)", {1.8}), vec("v(out)", {0.3})});
  schem::SpiceGetScope scope;
  scope.inside = "x2.";
  scope.pin_nets = {"vdd", "out"};
  CHECK(text(&values, "spice_get_voltage(a)", scope) == "0.5");  // kept above 0.0999999
  CHECK(text(&values, "spice_get_voltage(VDD)", scope) == "1.8");  // the global net
  CHECK(text(&values, "spice_get_diff_voltage", scope) == "1.5");
}

TEST_CASE("Annotation at cursor B of a DC plot", ANNOTATION) {
  const sim::Plot dc{"DC transfer characteristic", {vec("v-sweep", {0, 0.5, 1}), vec("v(out)", {0, 0.25, 0.5})}};
  const auto none = schem::op_values(schem::raw_results("dc.raw", dc));
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "SCHEM-SIM-006");
  const auto at = schem::op_values(schem::raw_results("dc.raw", dc), 0.6);
  REQUIRE(at.ok());
  CHECK(at.value().point == 1);
  schem::SpiceGetScope scope;
  scope.pin_nets = {"out"};
  CHECK(text(&at.value(), "spice_get_voltage", scope) == "0.25");
}

TEST_CASE("the scope of an instance names its device and pin nets", ANNOTATION) {
  Bench b;
  const schem::SpiceGetScope r1 = schem::spice_get_scope(b.s.schem(), {}, b.document(), 0);
  CHECK(r1.device == "r1");
  CHECK(r1.inside == "xr1.");
  CHECK(r1.pin_nets == std::vector<std::string>{"in", "out"});
  const schem::SpiceGetScope r2 = schem::spice_get_scope(b.s.schem(), {}, b.document(), 3);
  CHECK(r2.pin_nets == std::vector<std::string>{"out", "gnd"});
  schem::HierPath below;
  below.elements = {"x1"};
  CHECK(schem::spice_get_scope(b.s.schem(), below, b.document(), 0).device == "x1.r1");
}

// `schematic annotate on [<job>]|off` (Subcommand table row `annotate`).
TEST_CASE("schematic annotate shows a job's operating point", TABLE ANNOTATION) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Bench b("V1 in 0 1\n.op", compat);
    const std::string id = b.tcl("schematic simulate -wait");
    CHECK(b.tcl("schematic annotate on") == id);
    REQUIRE(b.s.schem().annotation != nullptr);
    CHECK(b.annotated(1, "spice_get_voltage") == "-");     // `in` was not saved
    CHECK(b.annotated(2, "spice_get_voltage") == "1.2");   // the label on `out`
    CHECK(b.annotated(3, "spice_get_voltage") == "1.2");   // R2's first pin
    CHECK(b.tcl("schematic annotate on " + id) == id);
    CHECK(b.tcl("schematic annotate off").empty());
    CHECK(b.s.schem().annotation == nullptr);
    CHECK(b.annotated(2, "spice_get_voltage").empty());
    CHECK_FALSE(b.document().modified);  // annotations are never saved
    const auto missing = b.s.schematic({"annotate", "on", "no-such-job"});
    CHECK_FALSE(missing.ok());
    CHECK(missing.diagnostics.back().code == "SCHEM-SIM-006");
    CHECK_FALSE(b.s.schematic({"annotate"}).ok());
  }
}

// A transient result has no operating point without cursor B.
TEST_CASE("schematic annotate refuses a transient result", TABLE ANNOTATION) {
  Bench b("V1 in 0 1\n.tran 1n 4n");
  (void)b.tcl("schematic simulate -wait");
  const auto result = b.s.schematic({"annotate", "on"});
  CHECK_FALSE(result.ok());
  CHECK(result.diagnostics.back().code == "SCHEM-SIM-006");
  CHECK(b.s.schem().annotation == nullptr);
}

// Scenario "IHP OP annotate launcher": after a simulation the launcher
// `xschem annotate_op` turns annotation on with the latest job's op plot.
TEST_CASE("IHP OP annotate launcher", LAUNCHERS ANNOTATION) {
  Bench b;
  (void)b.tcl("schematic simulate -wait");
  schem::LauncherPermission permission;
  const auto result = schem::run_launcher(*b.s.editor().script.interp, permission, 1, "xschem annotate_op",
                                          [](std::string_view) { return true; });
  INFO(SchemSession::message(result));
  REQUIRE(result.ok());
  for (const auto& d : result.diagnostics) CHECK(d.code != "SCHEM-SIM-003");
  REQUIRE(b.s.schem().annotation != nullptr);
  CHECK(b.annotated(2, "spice_get_voltage") == "1.2");
}

// `xschem annotate_op` takes the loaded results when they are an op plot.
TEST_CASE("xschem annotate_op annotates the loaded op results", XSCHEM ANNOTATION) {
  Bench b;
  b.s.folder().write("w/tb.raw", kXschemOpRaw);
  CHECK(b.tcl("xschem raw_read tb.raw") == "1");  // xschem-compat ON (R7-GOLDEN-1)
  CHECK(b.tcl("xschem annotate_op").empty());
  REQUIRE(b.s.schem().annotation != nullptr);
  CHECK(b.annotated(1, "spice_get_voltage") == "1");
  CHECK(b.annotated(2, "spice_get_voltage") == "0.4");
  CHECK(b.annotated(0, "spice_get_diff_voltage") == "0.6");
  CHECK_FALSE(b.s.tcl("xschem annotate_op extra").ok());
}

// ---- Waveform cross-probing ------------------------------------------------

// Scenario "Probe from schematic": the selected wire of net `out` gives the
// trace `v(out)`; a device gives its current.
TEST_CASE("Probe from schematic", CROSSPROBE TABLE) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Bench b("V1 in 0 1\n.tran 1n 4n", compat);
    CHECK(b.tcl("schematic probe out") == "v(out)");
    CHECK(b.tcl("schematic probe OUT") == "v(out)");
    REQUIRE(b.s.schematic({"select", "wire", "0"}).ok());
    CHECK(b.tcl("schematic probe -selection") == "v(out)");
    REQUIRE(b.s.schematic({"select", "instance", "R2"}).ok());
    CHECK(b.tcl("schematic probe") == "v(out) i(r2)");
    CHECK_FALSE(b.s.schematic({"probe", "a", "b"}).ok());
  }
}

TEST_CASE("the vectors of a schematic net or device in a plot", CROSSPROBE) {
  const std::vector<sim::Vector> vectors{vec("time", {0}), vec("v(out)", {1}), vec("x1.mid", {2}),
                                         vec("@m.x1.m2[id]", {3}), vec("v1#branch", {4})};
  CHECK(schem::schematic_net_vectors(vectors, "OUT") == std::vector<std::string>{"v(out)"});
  CHECK(schem::schematic_net_vectors(vectors, "x1.mid") == std::vector<std::string>{"x1.mid"});
  CHECK(schem::schematic_net_vectors(vectors, "nope").empty());
  CHECK(schem::device_current_vectors(vectors, "x1.m2") == std::vector<std::string>{"@m.x1.m2[id]"});
  CHECK(schem::device_current_vectors(vectors, "v1") == std::vector<std::string>{"v1#branch"});
  CHECK(schem::device_current_vectors(vectors, "r1").empty());
}

// Selecting a trace highlights its schematic net: the level and the net as
// that level names it.
TEST_CASE("a trace names its schematic net", CROSSPROBE) {
  const schem::LevelNamesAt levels = [](const schem::HierPath& path) -> std::optional<schem::LevelNames> {
    if (path.elements.empty()) return schem::LevelNames{{"X1", "inv2", "R1"}, {"IN", "OUT"}};
    if (path.elements == std::vector<std::string>{"X1"}) return schem::LevelNames{{"M1"}, {"MID", "net1"}};
    if (path.elements == std::vector<std::string>{"inv2"}) return schem::LevelNames{{}, {"a"}};
    return std::nullopt;
  };
  CHECK(schem::vector_net("v(out)", levels) == schem::VectorNet{{}, "OUT"});
  CHECK(schem::vector_net("x1.mid", levels) == schem::VectorNet{{{"X1"}}, "MID"});
  CHECK(schem::vector_net("v(xinv2.a)", levels) == schem::VectorNet{{{"inv2"}}, "a"});
  CHECK(schem::vector_net("v(x1.net1)", levels) == schem::VectorNet{{{"X1"}}, "net1"});
  CHECK(schem::vector_net("v(x1.other)", levels) == schem::VectorNet{{{"X1"}}, "other"});
  CHECK_FALSE(schem::vector_net("v(x9.a)", levels));
  CHECK_FALSE(schem::vector_net("i(v1)", levels));
  CHECK_FALSE(schem::vector_net("@m1[id]", levels));
  CHECK_FALSE(schem::vector_net("v1#branch", levels));
}

TEST_CASE("the names of a level", CROSSPROBE) {
  Bench b;
  const schem::LevelNames names = schem::level_names(b.s.schem(), b.document());
  CHECK(names.instances == std::vector<std::string>{"R1", "l1", "l2", "R2", "l3", "s1"});
  CHECK(names.nets == std::vector<std::string>{"GND", "in", "out"});
}

// ---- Embedded graphs --------------------------------------------------------

// Scenario "IHP DC graph": the graph shows the drain current against the
// swept voltage.
TEST_CASE("IHP DC graph", GRAPHS) {
  const std::string props = "flags=graph x1=0 x2=1.2 y1=0 y2=1e-4 node=i(vd) color=4 sim_type=dc autoload=1 "
                            "dataset=-1 unitx=1 unity=u";
  CHECK(schem::is_graph_box(2, props));
  CHECK_FALSE(schem::is_graph_box(4, props));
  CHECK_FALSE(schem::is_graph_box(2, "fill=true"));
  const sim::Plot dc{"DC transfer characteristic",
                     {vec("v-sweep", {0, 0.6, 1.2}), vec("i(vd)", {0, 2e-5, 6e-5})}};
  const schem::RawResults loaded = schem::raw_results("dc_lv_nmos.raw", dc);
  const schem::GraphModel graph = schem::graph_model(props, &loaded);
  CHECK(graph.shows_results);
  CHECK(graph.autoload);
  CHECK(graph.x1 == 0.0);
  CHECK(graph.x2 == 1.2);
  CHECK(graph.unity == "u");
  REQUIRE(graph.traces.size() == 1);
  CHECK(graph.traces[0].found);
  CHECK(graph.traces[0].label == "i(vd)");
  CHECK(graph.traces[0].x == std::vector<double>{0, 0.6, 1.2});
  CHECK(graph.traces[0].y == std::vector<double>{0, 2e-5, 6e-5});
  // Before any results, and for results of another analysis: no data.
  CHECK_FALSE(schem::graph_model(props, nullptr).shows_results);
  const schem::RawResults op_loaded = schem::raw_results("op.raw", sim::Plot{"op1", {vec("i(vd)", {1})}});
  const schem::GraphModel other = schem::graph_model(props, &op_loaded);
  CHECK_FALSE(other.shows_results);
  CHECK(other.traces[0].x.empty());
}

TEST_CASE("graph nodes, labels, colours, datasets and rawfile", GRAPHS) {
  CHECK(schem::graph_nodes("a\nb  \"Out;v(out)\"\n") == std::vector<std::string>{"a", "b", "Out;v(out)"});
  // Two datasets: the scale goes back to 0.
  const sim::Plot dc{"dc1", {vec("v-sweep", {0, 1, 0, 1}), vec("v(out)", {0, 1, 10, 11}), vec("v(in)", {5, 5, 5, 5})}};
  const schem::RawResults loaded = schem::raw_results("/tmp/w/tb.raw", dc);
  const schem::GraphModel graph =
      schem::graph_model("flags=graph node=\"\\\"Out;v(out)\\\"\nin\nnope\" color=\"7 8\" dataset=1 rawfile=tb.raw",
                         &loaded);
  REQUIRE(graph.shows_results);
  REQUIRE(graph.traces.size() == 3);
  CHECK(graph.traces[0].label == "Out");
  CHECK(graph.traces[0].expr == "v(out)");
  CHECK(graph.traces[0].color == 7);
  CHECK(graph.traces[0].y == std::vector<double>{10, 11});
  CHECK(graph.traces[1].color == 8);
  CHECK(graph.traces[1].y == std::vector<double>{5, 5});
  CHECK(graph.traces[2].color == 8);  // a missing colour repeats the previous one
  CHECK_FALSE(graph.traces[2].found);
  CHECK_FALSE(schem::graph_model("flags=graph node=v(out) rawfile=other.raw", &loaded).shows_results);
  CHECK(schem::graph_model("flags=graph node=v(out) dataset=5", &loaded).traces[0].y.empty());
}

// M9 R7 fix pass: `dataset=1e300`, `inf` or `nan` in a crafted .sch was an
// out-of-range float-to-int conversion (undefined behaviour, UBSan's
// float-cast-overflow); such a value now takes the default, -1 (all).
TEST_CASE("A graph's dataset outside the int range takes the default", GRAPHS) {
  for (const char* value : {"1e300", "-1e300", "inf", "-inf", "nan", "3e9"}) {
    CAPTURE(value);
    CHECK(schem::graph_model(std::string{"flags=graph node=v(out) dataset="} + value, nullptr).dataset == -1);
  }
  CHECK(schem::graph_model("flags=graph node=v(out) dataset=2", nullptr).dataset == 2);
  CHECK(schem::graph_model("flags=graph node=v(out) dataset=-2147483648", nullptr).dataset == -2147483647 - 1);
}

// ---- Results interchange with xschem ----------------------------------------

// Scenario "Import xschem raw file": a raw file written by ngspice for
// xschem is imported; graphs and `@spice_get_voltage` show its values.
TEST_CASE("Import xschem raw file", INTERCHANGE) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Bench b("V1 in 0 1\n.op", compat);
    b.s.folder().write("w/tb.raw", kXschemOpRaw);
    CHECK(b.tcl("xschem raw_read tb.raw op") == (compat ? "1" : ""));  // R7-GOLDEN-1
    CHECK(b.tcl("xschem annotate_op").empty());
    CHECK(b.annotated(2, "spice_get_voltage") == "0.4");
    hefesto::platform::LocalFileSystem files;
    const auto loaded = schem::read_raw_results(files, b.s.folder().path() / "w/tb.raw", "");
    REQUIRE(loaded.ok());
    const schem::GraphModel graph =
        schem::graph_model("flags=graph node=\"v(in) v(out)\" sim_type=op", &loaded.value());
    REQUIRE(graph.traces.size() == 2);
    CHECK(graph.traces[1].y == std::vector<double>{0.4});
  }
}

// Results written for xschem read back with the same names and values, in
// the binary and the ASCII raw formats.
TEST_CASE("Export results as an ngspice raw file", INTERCHANGE) {
  Bench b;
  const std::string id = b.tcl("schematic simulate -wait");
  hefesto::platform::LocalFileSystem files;
  const auto stored = schem::read_raw_results(files, b.s.schem().last_simulation_result, "");
  REQUIRE(stored.ok());
  for (const bool ascii : {false, true}) {
    CAPTURE(ascii);
    const auto path = b.s.folder().path() / (ascii ? "w/out_ascii.raw" : "w/out.raw");
    REQUIRE(schem::write_raw_results(files, path, stored.value(), ascii).ok());
    const auto back = schem::read_raw_results(files, path, "op");
    REQUIRE(back.ok());
    REQUIRE(back.value().plot.vectors.size() == stored.value().plot.vectors.size());
    CHECK(back.value().plot.vectors[0].name == stored.value().plot.vectors[0].name);
    CHECK(back.value().plot.vectors[0].real == stored.value().plot.vectors[0].real);
  }
  CHECK_FALSE(schem::write_raw_results(files, b.s.folder().path() / "no/such/dir/x.raw", stored.value()).ok());
  CHECK_FALSE(id.empty());
}
