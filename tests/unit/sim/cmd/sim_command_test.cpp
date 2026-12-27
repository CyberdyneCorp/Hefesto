// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// simulation-command: option matching, the subcommand table, numbers,
// script returns and errors, headless use, the engine subcommand,
// testbench persistence and launcher calls, with a fake engine. The layout
// DUT of the spec's scenarios is replaced by a netlist DUT until task 13.4
// prepares layout sources.
//
// Owner: SIMCMD.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/cmd/testbench_state.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "sim_fixture.hpp"

namespace {

using hefesto::test::simcmd::Console;
namespace sim = hefesto::sim;
namespace codes = hefesto::sim::cmd_codes;

// --- Command and option matching ---

TEST_CASE("sim statu acts as sim status", "[cap:simulation-command][req:Command and option matching]") {
  Console c;
  c.inverter_testbench();
  const std::string ids = c.ok({"run", "-wait"});
  CHECK(c.ok({"statu", ids}) == "completed 1.0");
  CHECK(c.ok({"STATUS", ids}) == "completed 1.0");
}

TEST_CASE("sim corner selects corner, not an ambiguity with corners",
          "[cap:simulation-command][req:Command and option matching]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  c.ok({"pdk", "sky130A"});
  CHECK(c.ok({"corner"}).empty());
  c.ok({"corner", "ss"});
  CHECK(c.ok({"corner"}) == "ss");
}

TEST_CASE("sim stat is ambiguous between stats and status",
          "[cap:simulation-command][req:Command and option matching]") {
  Console c;
  CHECK(c.error({"stat"}) == "sim: ambiguous option \"stat\"");
  CHECK(c.code({"stat"}) == codes::kAmbiguous);
}

TEST_CASE("an unknown sim option and missing arguments fail without side effects",
          "[cap:simulation-command][req:Command and option matching]") {
  Console c;
  CHECK(c.error({"frobnicate"}) == "sim: unknown option \"frobnicate\". Use \"sim help\".");
  c.ok({"testbench", "new", "tb"});
  CHECK(c.error({"bind", "A", "b", "c"}) == "Usage: sim bind [<port> [<node>]]");
  CHECK(c.error({"extra", "add"}) == "Usage: sim extra add <line> | extra clear | extra list");
  CHECK(c.ok({"bind"}).empty());
}

TEST_CASE("exact option names win over longer ones", "[cap:simulation-command][req:Command and option matching]") {
  CHECK(sim::match_sim_option("run").value() == "run");
  CHECK(sim::match_sim_option("meas").value() == "meas");
  CHECK(sim::match_sim_option("vector").value() == "vector");
  CHECK(sim::match_sim_option("opt").value() == "opt");
  CHECK(sim::match_sim_option("runs").value() == "runset");
  CHECK_FALSE(sim::match_sim_option("magic::run").ok());
}

// --- Subcommand table ---

TEST_CASE("Build and run a testbench", "[cap:simulation-command][req:Subcommand table]") {
  Console c;
  c.inverter_testbench();
  auto r = c.sim({"run", "-wait"});
  REQUIRE(r.ok());
  const auto& ids = std::get<hefesto::cmd::Value::List>(r.value.data());
  REQUIRE(ids.size() == 1);
  CHECK(c.ok({"status", ids.front().to_string()}) == "completed 1.0");
  CHECK(c.ok({"jobs"}) == ids.front().to_string());
  CHECK(c.ok({"plots", ids.front().to_string()}) == "tran1");
  CHECK(c.ok({"vectors", ids.front().to_string(), "tran1"}) == "time v(out)");
  // The composed deck binds the DUT ports by name and holds the stimuli.
  const std::string deck = c.ok({"deck"});
  CHECK(deck.find("Xdut in out vdd 0 inv") != std::string::npos);
  CHECK(deck.find(".tran 1e-11 2e-08") != std::string::npos);
}

TEST_CASE("Help lists the advanced options", "[cap:simulation-command][req:Subcommand table]") {
  Console c;
  auto r = c.sim({"help"});
  REQUIRE(r.ok());
  std::vector<std::string> first;
  for (const auto& line : std::get<hefesto::cmd::Value::List>(r.value.data())) {
    const std::string text = line.to_string();
    first.push_back(text.substr(0, text.find(' ')));
  }
  REQUIRE(first.size() == sim::sim_option_names().size());
  std::vector<std::string> advanced;
  for (const auto& w : first) {
    for (const char* a : {"corners", "sweep", "doe", "runset", "mc", "meas", "spec", "stats", "opt"}) {
      if (w == a) {
        advanced.push_back(w);
      }
    }
  }
  CHECK(advanced == std::vector<std::string>{"corners", "sweep", "doe", "runset", "mc", "meas", "spec", "stats", "opt"});
  CHECK(c.sim({}).value == r.value);  // `sim` alone is `sim help`
}

TEST_CASE("Testbench management and the DUT source", "[cap:simulation-command][req:Subcommand table]") {
  Console c;
  CHECK(c.error({"bind"}) == "sim: no testbench; use \"sim testbench new <name>\"");
  c.ok({"testbench", "new", "a"});
  c.ok({"testbench", "new", "b"});
  CHECK(c.ok({"testbench"}) == "b");
  CHECK(c.ok({"testbench", "list"}) == "a b");
  c.ok({"testbench", "select", "a"});
  CHECK(c.ok({"testbench"}) == "a");
  CHECK(c.error({"testbench", "new", "a"}) == "sim testbench: testbench a exists");
  c.ok({"dut", "layout", "inv", "-parasitics", "c"});
  CHECK(c.ok({"dut"}) == "layout inv -parasitics c");
  c.ok({"testbench", "delete", "a"});
  CHECK(c.ok({"testbench", "list"}) == "b");
  CHECK(c.ok({"testbench"}) == "b");
}

TEST_CASE("Unsafe testbench names are refused in both compat modes",
          "[cap:simulation-command][req:Testbench persistence]") {
  // Regression: a testbench names the folder simulations/<name>/.
  for (const bool compat : {true, false}) {
    Console c;
    c.project.compat.magic_compat = compat;
    for (const char* name : {"../evil", "a/b", ".", "x:y"}) {
      CHECK(c.code({"testbench", "new", name}) == codes::kTestbench);
    }
    CHECK_FALSE(c.services.files().exists("evil/testbench.json"));
  }
}

// Regression (M9 R4 fix pass): `TB` and `tb` were two testbenches sharing
// simulations/tb/testbench.json on a case-insensitive file system (macOS,
// iPadOS), so saving one overwrote the other and deleting one removed the
// other's file.
TEST_CASE("A testbench name equal to another but for letter case is refused in both compat modes",
          "[cap:simulation-command][req:Testbench persistence]") {
  for (const bool compat : {true, false}) {
    Console c;
    c.project.compat.magic_compat = compat;
    c.ok({"testbench", "new", "tb"});
    CHECK(c.code({"testbench", "new", "TB"}) == codes::kTestbench);
    CHECK(c.error({"testbench", "new", "Tb"}) == "sim testbench: testbench tb exists");
    CHECK(c.ok({"testbench", "list"}) == "tb");
    c.ok({"testbench", "new", "tb2"});
    CHECK(c.ok({"testbench", "list"}) == "tb tb2");
  }
}

// --- Numeric argument syntax ---

TEST_CASE("SPICE suffixes", "[cap:simulation-command][req:Numeric argument syntax]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  c.ok({"analysis", "add", "tran", "10ps", "20NS"});
  CHECK(c.ok({"analysis", "list"}) == "{.tran 1e-11 2e-08}");
}

TEST_CASE("Meg versus milli", "[cap:simulation-command][req:Numeric argument syntax]") {
  CHECK(sim::parse_sim_number("1meg").value() == 1e6);
  CHECK(sim::parse_sim_number("1m").value() == 1e-3);
  CHECK(sim::parse_sim_number("1MEG").value() == 1e6);
  CHECK(sim::parse_sim_number("1.8V").value() == 1.8);
  CHECK(sim::parse_sim_number("10ns").value() == 10e-9);
  CHECK(sim::parse_sim_number("2\xC2\xB5").value() == 2e-6);
  CHECK(sim::parse_sim_number("-40").value() == -40.0);
  CHECK(sim::parse_sim_number("1e-9").value() == 1e-9);
}

TEST_CASE("Anything else is a bad number", "[cap:simulation-command][req:Numeric argument syntax]") {
  for (const char* w : {"abc", "1.8-3", "1k5", "", ".", "1e999", "--1"}) {
    auto v = sim::parse_sim_number(w);
    REQUIRE_FALSE(v.ok());
    CHECK(v.error().text == "sim: bad number \"" + std::string{w} + "\"");
  }
  Console c;
  c.ok({"testbench", "new", "tb"});
  CHECK(c.error({"source", "V1", "a", "0", "dc", "x1"}) == "sim: bad number \"x1\"");
  CHECK(c.ok({"source", "list"}).empty());
}

TEST_CASE("Numbers and lists above the input limits are refused in both compat modes",
          "[cap:simulation-command][req:Numeric argument syntax]") {
  // Crafted-input limits (standing rule of 2026-11-25): a numeric word of
  // more than 256 bytes, a list of more than 100 000 items.
  const std::string long_word = "1" + std::string(sim::kMaxNumberChars, '0');
  CHECK(sim::parse_sim_number(long_word).error().code == codes::kBadNumber);
  std::string list = "1";
  for (std::size_t i = 0; i < sim::kMaxListItems; ++i) {
    list += ",1";
  }
  CHECK(sim::parse_sim_list(list).error().code == codes::kListLimit);
  CHECK(sim::parse_sim_list("-40,27,125").value() == std::vector<double>{-40, 27, 125});
  CHECK(sim::parse_sim_list("-40 27 125").value() == std::vector<double>{-40, 27, 125});
  for (const bool compat : {true, false}) {
    Console c;
    c.project.compat.magic_compat = compat;
    c.ok({"testbench", "new", "tb"});
    c.ok({"pdk", "sky130A"});
    CHECK(c.code({"corner", "sweep", "tt", "-temp", list}) == codes::kListLimit);
  }
}

// Regression (M9 R4 fix pass): the item count before splitting counted
// every space, tab and newline as a separator, so a short list with long
// indentation hit the list limit.
TEST_CASE("Indentation in a space-separated list makes no items",
          "[cap:simulation-command][req:Numeric argument syntax]") {
  const std::string indent(sim::kMaxListItems + 10, ' ');
  CHECK(sim::parse_sim_list(indent + "-40\n" + indent + "27\t\t125" + indent).value() ==
        std::vector<double>{-40, 27, 125});
  std::string many = "1";
  for (std::size_t i = 0; i < sim::kMaxListItems; ++i) {
    many += "  1";
  }
  CHECK(sim::parse_sim_list(many).error().code == codes::kListLimit);
}

// --- Return values and errors in scripts ---

TEST_CASE("Vector values in a script", "[cap:simulation-command][req:Return values and errors in scripts]") {
  Console c;
  c.inverter_testbench();
  c.ok({"analysis", "clear"});
  c.ok({"analysis", "add", "op"});
  const std::string job = c.ok({"run", "-wait"});
  CHECK(c.ok({"plots", job}) == "op1");
  auto r = c.sim({"vector", job, "op1", "v(out)"});
  REQUIRE(r.ok());
  CHECK(r.value == hefesto::cmd::Value{hefesto::cmd::Value::List{hefesto::cmd::Value{1.2}}});
  CHECK(r.value.to_string() == "1.2");
  CHECK(c.ok({"vector", job, "OP1", "V(OUT)"}) == "1.2");  // vector names: any case
}

// M9 (SIM-UI-03, task 17.2): `sim vector -columns <n>` gives the spans the
// waveform viewer draws for the vector in an n-pixel-wide panel (decimate,
// shared with the desktop's WaveformPanel), so a script and the headless
// golden replay can check the rendering.
namespace {

// A tran raw file of `points` samples (time 0, 1 ps, ...) of `v(a)`, all 0
// but sample `glitch`, which is `peak`; imported with `sim import`.
std::string import_trace(Console& c, std::size_t points, std::size_t glitch, double peak) {
  sim::Vector time{"time", "time", false, std::vector<double>(points), {}};
  sim::Vector a{"v(a)", "voltage", false, std::vector<double>(points, 0.0), {}};
  for (std::size_t i = 0; i < points; ++i) {
    time.real[i] = static_cast<double>(i) * 1e-12;
  }
  a.real[glitch] = peak;
  sim::RawWriteOptions options;
  options.title = "glitch";
  options.date = "Thu Jan  1 00:00:00 1970";
  c.file("glitch.raw", sim::render_raw("tran1", {time, a}, options).value());
  return c.ok({"import", "glitch.raw"});
}

}  // namespace

TEST_CASE("Glitch remains visible in sim vector -columns",
          "[cap:simulation-ui-and-crossprobe][req:Waveform rendering performance]"
          "[cap:simulation-command][req:Return values and errors in scripts]") {
  Console c;
  constexpr std::size_t kPoints = 1'000'000;
  constexpr std::size_t kGlitch = 400'000;
  const std::string job = import_trace(c, kPoints, kGlitch, 1.8);
  auto r = c.sim({"vector", job, "tran1", "v(a)", "-columns", "800"});
  REQUIRE(r.ok());
  const auto& spans = std::get<hefesto::cmd::Value::List>(r.value.data());
  REQUIRE(spans.size() == 800);
  // x spans 0 .. 999 999 ps: sample 400 000 falls in column 320.
  const std::size_t glitch_column = 320;
  for (std::size_t k = 0; k < spans.size(); ++k) {
    const auto& span = std::get<hefesto::cmd::Value::List>(spans[k].data());
    REQUIRE(span.size() == 3);
    CHECK(span[0] == hefesto::cmd::Value{static_cast<std::int64_t>(k)});
    CHECK(span[1] == hefesto::cmd::Value{0.0});
    CHECK(span[2] == hefesto::cmd::Value{k == glitch_column ? 1.8 : 0.0});
  }
  CHECK(spans[glitch_column].to_string() == "320 0.0 1.8");
}

TEST_CASE("sim vector -columns with few samples gives each sample",
          "[cap:simulation-ui-and-crossprobe][req:Waveform rendering performance]") {
  Console c;
  const std::string job = import_trace(c, 4, 2, 0.5);
  // Four samples at 0..3 ps in 8 columns: not decimated, one triple per
  // sample in its column (x - x0) * 8 / 3 ps.
  CHECK(c.ok({"vector", job, "tran1", "v(a)", "-columns", "8"}) == "{0 0.0 0.0} {2 0.0 0.0} {5 0.5 0.5} {7 0.0 0.0}");
  // Two columns: decimated, the min and max of each.
  CHECK(c.ok({"vector", job, "tran1", "v(a)", "-columns", "2"}) == "{0 0.0 0.0} {1 0.0 0.5}");
  // Without -columns, the values as before.
  CHECK(c.ok({"vector", job, "tran1", "v(a)"}) == "0.0 0.0 0.5 0.0");
}

TEST_CASE("sim vector -columns refuses a width that is not a whole number in range",
          "[cap:simulation-command][req:Return values and errors in scripts]") {
  Console c;
  const std::string job = import_trace(c, 4, 2, 0.5);
  for (const std::string bad : {"0", "1.5", "100001", "-3"}) {
    INFO(bad);
    CHECK(c.error({"vector", job, "tran1", "v(a)", "-columns", bad}) ==
          "sim vector: -columns must be a whole number from 1 to 100000");
    CHECK(c.code({"vector", job, "tran1", "v(a)", "-columns", bad}) == codes::kBadNumber);
  }
  CHECK(c.code({"vector", job, "tran1", "v(a)", "-columns", "wide"}) == codes::kBadNumber);
}

TEST_CASE("Failed run with wait", "[cap:simulation-command][req:Return values and errors in scripts]") {
  Console c;
  c.inverter_testbench();
  c.ok({"extra", "add", "*", "fail-timestep"});
  auto r = c.sim({"run", "-wait"});
  REQUIRE_FALSE(r.ok());
  CHECK(r.raises);
  const std::string text = r.diagnostics.front().text;
  CHECK(text.starts_with("sim: job "));
  CHECK(text.ends_with(" failed: Error: Timestep too small"));
  CHECK(r.diagnostics.front().code == codes::kJobFailed);
}

TEST_CASE("run without -wait returns once queued", "[cap:simulation-command][req:Return values and errors in scripts]") {
  Console c;
  c.inverter_testbench();
  c.ok({"extra", "add", "*", "hold-run"});
  const std::string job = c.ok({"run"});
  CHECK(c.ok({"status"}).find(job) != std::string::npos);  // still running
  c.ok({"cancel", job});
  REQUIRE_FALSE(sim::wait_for_jobs(c.editor.sim));
  CHECK(c.ok({"status", job}).starts_with("cancelled"));
}

TEST_CASE("A failed edit leaves the testbench unchanged",
          "[cap:simulation-command][req:Return values and errors in scripts]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  const std::string before = c.read("simulations/tb/testbench.json");
  CHECK(c.code({"analysis", "add", "tran", "0", "20n"}) == "SIM-RESULT-010");
  CHECK(c.code({"source", "X1", "a", "0", "dc", "1"}) == "SIM-DECK-010");
  CHECK(c.read("simulations/tb/testbench.json") == before);
  CHECK(c.ok({"analysis", "list"}).empty());
}

// --- Headless and batch use ---

TEST_CASE("CI corner sweep", "[cap:simulation-command][req:Headless and batch use]") {
  Console c;
  c.inverter_testbench("tb");
  c.ok({"corner", "sweep", "tt,ss,ff", "-temp", "-40,27,125"});
  auto r = c.sim({"run", "-all", "-wait"});
  REQUIRE(r.ok());
  CHECK(std::get<hefesto::cmd::Value::List>(r.value.data()).size() == 9);
  auto jobs = c.sim({"jobs"});
  const auto& list = std::get<hefesto::cmd::Value::List>(jobs.value.data());
  REQUIRE(list.size() == 9);
  c.ok({"export", list.front().to_string(), "out.csv", "-format", "csv"});
  CHECK(c.read("out.csv").starts_with("time,v(out)"));
  CHECK_FALSE(sim::wait_for_jobs(c.editor.sim));  // exit status 0: every job completed
  CHECK(c.host.loads == 9);
}

TEST_CASE("A failed job makes the headless end report failure",
          "[cap:simulation-command][req:Headless and batch use]") {
  Console c;
  c.inverter_testbench();
  c.ok({"extra", "add", "*", "fail-timestep"});
  c.ok({"run"});
  CHECK(sim::wait_for_jobs(c.editor.sim));
}

TEST_CASE("Viewer-only options need a window headless", "[cap:simulation-command][req:Headless and batch use]") {
  Console c;
  for (const auto& args : std::vector<std::vector<std::string>>{
           {"probe", "-selection"}, {"view", "fit"}, {"cursor", "a"}, {"annotate", "off"}}) {
    CHECK(c.error(args) == "sim " + args.front() + ": requires a layout or waveform window");
  }
  CHECK(c.ok({"probe", "OUT"}) == "v(out)");
}

TEST_CASE("Without a worker host sim run reports the engine unavailable",
          "[cap:simulation-command][req:Headless and batch use]") {
  Console c;
  c.editor.sim.engine = sim::EngineStatus::unknown;  // the core default host cannot start workers
  c.inverter_testbench();
  CHECK(c.error({"run"}) == "simulation engine unavailable: this platform cannot start the simulation worker");
  CHECK(c.ok({"engine"}).find("state unavailable") != std::string::npos);
}

// --- Engine subcommand ---

TEST_CASE("sim engine returns its key-value pairs in order", "[cap:simulation-command][req:Engine subcommand]") {
  Console c;
  auto r = c.sim({"engine"});
  REQUIRE(r.ok());
  const auto& pairs = std::get<hefesto::cmd::Value::List>(r.value.data());
  REQUIRE(pairs.size() == 12);
  std::vector<std::string> keys;
  for (std::size_t i = 0; i < pairs.size(); i += 2) {
    keys.push_back(pairs[i].to_string());
  }
  CHECK(keys == std::vector<std::string>{"version", "mode", "workers", "state", "features", "osdi"});
  CHECK(pairs[3].to_string() == "worker");
  CHECK(pairs[5].to_string() == "2");
  CHECK(pairs[7].to_string() == "idle,idle");
  // R14-SIM-1: the modules this build compiles in (none without HEFESTO_NGSPICE_OSDI_DIR), not a constant.
  CHECK(pairs[11].to_string() == std::string{HEFESTO_ENGINE_OSDI});
}

TEST_CASE("sim engine workers and reset", "[cap:simulation-command][req:Engine subcommand]") {
  Console c;
  c.ok({"engine", "workers", "1"});
  CHECK(c.ok({"engine", "workers"}) == "1");
  CHECK(c.code({"engine", "workers", "0"}) == codes::kEngine);
  c.ok({"engine", "reset"});
  // Refused while a job runs.
  c.inverter_testbench();
  c.ok({"extra", "add", "*", "hold-run"});
  const std::string job = c.ok({"run"});
  c.editor.sim.jobs.poll_for(std::chrono::milliseconds(50));
  CHECK(c.code({"engine", "reset"}) == "SIM-ENGINE-040");
  CHECK(c.code({"engine", "workers", "1"}) == "SIM-ENGINE-040");
  c.ok({"cancel", "all"});
  REQUIRE_FALSE(sim::wait_for_jobs(c.editor.sim));
  c.ok({"engine", "reset"});
  (void)job;
}

TEST_CASE("R15-SIM-2: sim engine kill arms, returns and disarms the point", "[cap:simulation-command][req:Engine subcommand]") {
  Console c;
  CHECK(c.ok({"engine", "kill"}).empty());
  c.ok({"engine", "kill", "234"});
  CHECK(c.ok({"engine", "kill"}) == "234");
  CHECK(c.editor.sim.jobs.armed_worker_kill() == std::optional<std::size_t>{234});
  c.ok({"engine", "kill", "off"});
  CHECK(c.ok({"engine", "kill"}).empty());
  CHECK(c.error({"engine", "kill", "-1"}) == "sim engine kill: the point must be a whole number of at least 0");
  CHECK(c.code({"engine", "kill", "1.5"}) == codes::kEngine);
  CHECK_FALSE(c.sim({"engine", "kill", "1", "2"}).ok());  // usage
  CHECK_FALSE(c.editor.sim.jobs.armed_worker_kill().has_value());
}

// --- Testbench persistence ---

TEST_CASE("Undo a binding", "[cap:simulation-command][req:Testbench persistence]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  c.ok({"dut", "netlist", "inv.spice", "inv"});
  c.ok({"bind", "A", "in"});
  c.ok({"bind", "A", "clk"});
  CHECK(c.read("simulations/tb/testbench.json").find("\"A\": \"clk\"") != std::string::npos);
  REQUIRE(c.run("undo", {}).ok());
  CHECK(c.ok({"bind", "A"}) == "in");
  CHECK(c.read("simulations/tb/testbench.json").find("\"A\": \"in\"") != std::string::npos);
  REQUIRE(c.run("redo", {}).ok());
  CHECK(c.ok({"bind", "A"}) == "clk");
}

TEST_CASE("Undo a sim testbench edit", "[cap:simulation-command][req:Testbench persistence]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  c.ok({"analysis", "add", "tran", "10ps", "20ns"});
  CHECK(c.read("simulations/tb/testbench.json").find(".tran 1e-11 2e-08") != std::string::npos);
  REQUIRE(c.run("undo", {}).ok());
  CHECK(c.ok({"analysis", "list"}).empty());
  CHECK(c.read("simulations/tb/testbench.json").find(".tran") == std::string::npos);
}

TEST_CASE("testbench.json records the testbench", "[cap:simulation-command][req:Testbench persistence]") {
  Console c;
  c.inverter_testbench("tb");
  c.ok({"option", "reltol=1e-4"});
  c.ok({"save", "all"});
  c.ok({"sweep", "add", "temp", "list", "-40", "27"});
  const std::string json = c.read("simulations/tb/testbench.json");
  for (const char* key : {"\"kind\": \"netlist\"", "\"subckt\": \"inv\"", "\"VPWR\": \"vdd\"", "\"supply\": true",
                          "reltol=1e-4", "\"pdk\": \"sky130A\"", "\"mode\": \"all\"", "\"variable\": \"temp\""}) {
    CHECK(json.find(key) != std::string::npos);
  }
  // Deleting a testbench removes its file.
  c.ok({"testbench", "delete", "tb"});
  CHECK_FALSE(c.services.files().exists("simulations/tb/testbench.json"));
}

// --- Schematic launcher calls ---

TEST_CASE("A launcher's sim call returns what the console call returns",
          "[cap:simulation-command][req:Schematic launcher calls]") {
  for (const auto origin : {hefesto::cmd::Origin::gui, hefesto::cmd::Origin::plugin}) {
    Console console;
    Console launcher;
    console.inverter_testbench();
    launcher.inverter_testbench();
    const auto a = console.run("sim", {"deck"});
    const auto b = launcher.run("sim", {"deck"}, origin);
    REQUIRE(a.ok());
    CHECK(a.value.to_string().substr(a.value.to_string().find('\n') + 1) ==
          b.value.to_string().substr(b.value.to_string().find('\n') + 1));
    const auto e1 = console.run("sim", {"stat"});
    const auto e2 = launcher.run("sim", {"stat"}, origin);
    CHECK(e1.diagnostics.front().text == e2.diagnostics.front().text);
    // A schematic circuit source is accepted; its preparation is task 13.4's.
    launcher.ok({"dut", "schematic", "dc_lv_nmos.sch"});
    CHECK(launcher.ok({"dut"}) == "schematic dc_lv_nmos.sch");
  }
}

TEST_CASE("sim pdk selects the descriptor whose model lines the deck gets",
          "[cap:simulation-command][req:Subcommand table]") {
  Console c{2, {"/pdk"}};
  c.file("/pdk/sky130A/libs.tech/combined/sky130.lib.spice", ".lib tt\n.endl tt\n.lib ss\n.endl ss\n");
  c.file("tb.spice", "* beta tb\nV1 a 0 1\nR1 a 0 1k\n.op\n.end\n");
  c.ok({"testbench", "new", "tb"});
  c.ok({"dut", "none", "tb.spice"});
  CHECK(c.ok({"deck"}) == "{* beta tb} {V1 a 0 1} {R1 a 0 1k} .op .end");  // the deck as written
  c.ok({"pdk", "sky130A"});
  auto deck = c.sim({"deck"});
  REQUIRE(deck.ok());
  const auto& lines = std::get<hefesto::cmd::Value::List>(deck.value.data());
  REQUIRE(lines.size() == 6);
  CHECK(lines[1].to_string() == ".lib \"/pdk/sky130A/libs.tech/combined/sky130.lib.spice\" tt");
  c.ok({"corner", "ss"});
  CHECK(std::get<hefesto::cmd::Value::List>(c.sim({"deck"}).value.data())[1].to_string() ==
        ".lib \"/pdk/sky130A/libs.tech/combined/sky130.lib.spice\" ss");
  // A PDK whose model files are not installed gets no model line.
  c.ok({"pdk", "gf180mcuD"});
  CHECK(std::get<hefesto::cmd::Value::List>(c.sim({"deck"}).value.data()).size() == 5);
}

// M9 R11 (rows R11-SIM-1, R11-SIM-2): `sim export` writes the raw
// file ngspice's `write` gives: the deck's title line (ngspice's case folding
// with magic-compat ON, the spec's form OFF), ngspice's plot name and its
// vector order. Before, Title: held the job id and Plotname: `tran1`.
TEST_CASE("sim export writes the title and plot name ngspice writes, magic-compat ON",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  Console c;
  c.file("deck.cir", "* My \"Q\" Deck\nV1 in 0 1\nR1 in out 1k\n.tran 1n 3n\n.end\n");
  c.ok({"testbench", "new", "tb"});
  c.ok({"dut", "none", "deck.cir"});
  const std::string job = c.ok({"run", "-wait"});
  c.ok({"export", job, "out.raw", "-format", "rawascii"});
  const std::string raw = c.read("out.raw");
  CHECK(raw.starts_with("Title: * my  Q  deck\n"));
  CHECK(raw.find("Plotname: Transient Analysis\n") != std::string::npos);
}

TEST_CASE("sim export writes the title without its leading star, magic-compat OFF",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  Console c;
  c.project.compat.magic_compat = false;
  c.file("deck.cir", "* My \"Q\" Deck\nV1 in 0 1\nR1 in out 1k\n.op\n.end\n");
  c.ok({"testbench", "new", "tb"});
  c.ok({"dut", "none", "deck.cir"});
  const std::string job = c.ok({"run", "-wait"});
  c.ok({"export", job, "out.raw", "-format", "raw"});
  const std::string raw = c.read("out.raw");
  CHECK(raw.starts_with("Title: My \"Q\" Deck\n"));
  CHECK(raw.find("Plotname: Operating Point\n") != std::string::npos);
}


// M9 R13 ("Final vector retrieval"): a job keeps every plot its run
// created, named per job as a fresh ngspice session names them; `sim export`
// without `-plot` writes them all, as ngspice's `write` with `appendwrite`.
// Before, a job kept its last plot only (SIM-RES-01, SIM-RES-11, SIM-RUN-03).
TEST_CASE("A job of two plots lists, reads and exports both",
          "[cap:simulation-analyses-and-results][req:Final vector retrieval]") {
  Console c;
  c.file("deck.cir", "* two-plots\nV1 in 0 1\nR1 in out 1k\n.op\n.tran 1n 1n\n.end\n");
  c.ok({"testbench", "new", "tb"});
  c.ok({"dut", "none", "deck.cir"});
  const std::string job = c.ok({"run", "-wait"});
  CHECK(c.ok({"plots", job}) == "op1 tran1");
  CHECK(c.ok({"vector", job, "op1", "out"}) == "0.5");
  CHECK(c.ok({"vector", job, "tran1", "out"}) == "0.0 0.9");
  c.ok({"export", job, "all.raw", "-format", "rawascii"});
  const std::string all = c.read("all.raw");
  const std::size_t op = all.find("Plotname: Operating Point\n");
  const std::size_t tran = all.find("Plotname: Transient Analysis\n");
  REQUIRE(op != std::string::npos);
  REQUIRE(tran != std::string::npos);
  CHECK(op < tran);
  c.ok({"export", job, "tran.raw", "-format", "rawascii", "-plot", "tran1"});
  CHECK(c.read("tran.raw").find("Operating Point") == std::string::npos);
  // CSV of the last plot without -plot (the plot the run leaves current).
  c.ok({"export", job, "out.csv", "-format", "csv"});
  CHECK(c.read("out.csv").starts_with("time,"));
  // Stored: result.raw holds both plots, and a later session reads them.
  const std::string stored = c.read("sim/" + job + "/result.raw");
  CHECK(stored.find("Plotname: op1\n") != std::string::npos);
  CHECK(stored.find("Plotname: tran1\n") != std::string::npos);
  CHECK(c.read("sim/" + job + "/job.json").find("\"op1\"") != std::string::npos);
}

// M9 R13 (rows R13-SIM-2, R13-SIM-3): `sim export -unpadded` writes the
// `unpadded` flag ngspice writes with `set nopadding` (SIM-RES-11 acnopad),
// and the variable names as ngspice's `write` gives them: lower case, and a
// voltage vector whose name does not start with `v(` wrapped in `v(...)`
// (SIM-RES-01 tf). Both compat modes.
TEST_CASE("sim export -unpadded and ngspice's variable names", "[cap:simulation-analyses-and-results][req:Raw file format]") {
  for (const bool compat : {true, false}) {
    Console c;
    c.project.compat.magic_compat = compat;
    c.file("deck.cir", "* two-plots\nV1 in 0 1\nR1 in out 1k\n.op\n.tran 1n 1n\n.end\n");
    c.ok({"testbench", "new", "tb"});
    c.ok({"dut", "none", "deck.cir"});
    const std::string job = c.ok({"run", "-wait"});
    c.ok({"export", job, "u.raw", "-format", "rawascii", "-plot", "tran1", "-unpadded"});
    const std::string raw = c.read("u.raw");
    CHECK(raw.find("Flags: real unpadded\n") != std::string::npos);
    CHECK(raw.find("\tv(ab)\tvoltage\n") != std::string::npos);
    c.ok({"export", job, "p.raw", "-format", "rawascii", "-plot", "tran1"});
    CHECK(c.read("p.raw").find("Flags: real\n") != std::string::npos);
    // `sim vectors` keeps the display names.
    CHECK(c.ok({"vectors", job, "tran1"}) == "time v(out) V(Ab)");
  }
}

// M9 R13 (row R13-SIM-1, "Import of ngspice measure statements"): a run
// imports the deck's `.meas` statements as the testbench's measurements,
// so `sim meas eval` gives their values (SIMADV-MEAS-04); an unsupported
// form is reported once and left to ngspice.
TEST_CASE("A run imports the deck's .meas statements", "[cap:simulation-measurements-and-statistics][req:Import of ngspice measure statements]") {
  Console c;
  c.file("deck.cir", "* meas\nV1 in 0 1\nR1 in out 1k\n.tran 1n 3n\n"
                     ".meas tran vmax MAX out\n.meas tran e1 ERR v(in) v(out)\n.end\n");
  c.ok({"testbench", "new", "tb"});
  c.ok({"dut", "none", "deck.cir"});
  const auto run = c.sim({"run", "-wait"});
  REQUIRE(run.ok());
  REQUIRE(run.diagnostics.size() == 1);
  CHECK(run.diagnostics.front().code == "SIM-MEAS-005");
  const std::string job = run.value.to_string();
  const std::string eval = c.ok({"meas", "eval", job});
  CHECK(eval.starts_with("vmax "));
  CHECK(eval.find("novalue") == std::string::npos);
  CHECK(c.ok({"meas", "list"}).find("imported") != std::string::npos);
  // A user measurement of the same name wins over the imported one when the
  // next run imports the statements again.
  c.ok({"meas", "delete", "vmax"});
  c.ok({"meas", "add", "vmax", "tran", "min", "out"});
  const std::string again = c.ok({"run", "-wait"});
  CHECK(c.ok({"meas", "eval", again}).starts_with("vmax "));
  const std::string listed = c.ok({"meas", "list"});
  CHECK(listed.find("min") != std::string::npos);
  CHECK(listed.find("imported") == std::string::npos);
}

}  // namespace
