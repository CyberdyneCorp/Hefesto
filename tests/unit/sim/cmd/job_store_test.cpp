// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The job store of the `sim` command (M9 R7, tasks 13.3 and 14.1):
// sim::job_manager, sim::result_store and sim::store_job, job.json
// (simulation-analyses-and-results "Result storage"), and the descriptor's
// model lines and project folder in the `sim` command's deck preparation.
//
// Owner: SIMCMD.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/pdk/sha256.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/result/job_json.hpp"
#include "sim_fixture.hpp"

using hefesto::test::simcmd::Console;
namespace sim = hefesto::sim;

namespace {

/// The command context of `c`'s session, as a handler gets it.
struct Context {
  explicit Context(Console& c)
      : ctx(c.services.view(), c.project, c.script, c.sink, c.registry, &c.editor) {}
  hefesto::cmd::CommandContext ctx;
};

}  // namespace

TEST_CASE("Stored job files", "[cap:simulation-analyses-and-results][req:Result storage]") {
  Console c;
  c.inverter_testbench();
  const std::string id = c.ok({"run", "-wait"});
  for (const char* file : {"deck.spice", "result.raw", "log.txt", "job.json"}) {
    INFO(file);
    CHECK(c.services.files().exists("sim/" + id + "/" + file));
  }
  const std::string deck = c.read("sim/" + id + "/deck.spice");
  CHECK(deck.starts_with("* hefesto testbench inv_tran"));
  CHECK(deck.ends_with(".end\n"));
  const auto json = nlohmann::json::parse(c.read("sim/" + id + "/job.json"));
  CHECK(json["id"] == id);
  CHECK(json["testbench"] == "inv_tran");
  CHECK(json["corner"] == "default");
  CHECK(json["state"] == "completed");
  CHECK(json["partial"] == false);
  CHECK(json["deckSha256"].get<std::string>().size() == 64);
  CHECK(json["pdk"]["name"] == "sky130A");
  CHECK(json["pdk"]["version"] == "hefesto-bundled-1");
  CHECK(json["engineVersion"] == "47-hefesto2");
  CHECK_FALSE(json["hefestoVersion"].get<std::string>().empty());
  CHECK(json["platform"] == std::string{sim::host_platform()});
  CHECK(json["started"].is_string());
  CHECK(json["finished"].is_string());
  REQUIRE(json["plots"].size() == 1);
  CHECK(json["plots"][0]["name"] == "tran1");
  CHECK(json["plots"][0]["type"] == "tran");
  CHECK(json["plots"][0]["title"].get<std::string>().starts_with("hefesto testbench inv_tran"));
  CHECK(json["plots"][0]["scale"] == "time");
  CHECK(json["plots"][0]["vectors"][1]["displayName"] == "v(out)");
  CHECK(json["plots"][0]["vectors"][1]["complex"] == false);
  CHECK(json["netMap"].is_null());
}

TEST_CASE("job.json of a failed job",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  Console c;
  c.inverter_testbench();
  c.ok({"extra", "add", "*", "fail-timestep"});
  auto r = c.sim({"run", "-wait"});
  REQUIRE_FALSE(r.ok());
  const std::vector<sim::JobId> ids = c.editor.sim.jobs.ids();
  REQUIRE(ids.size() == 1);
  const auto json = nlohmann::json::parse(c.read("sim/" + ids.front() + "/job.json"));
  CHECK(json["state"] == "failed");
  CHECK(json["partial"] == true);  // it kept the vectors computed before the error
  hefesto::pdk::Sha256 hash;
  hash.update(c.read("sim/" + ids.front() + "/deck.spice"));
  CHECK(json["deckSha256"] == hash.finish_hex());
  CHECK(json["pdk"]["name"] == "sky130A");
}

TEST_CASE("job.json times carry the UTC offset", "[cap:simulation-analyses-and-results][req:Result storage]") {
  const std::string text = sim::iso8601_local(std::chrono::system_clock::time_point{});
  REQUIRE(text.size() == 25);  // 1970-01-01T00:00:00+00:00 in any zone
  CHECK(text[10] == 'T');
  CHECK((text[19] == '+' || text[19] == '-'));
  CHECK(text[22] == ':');
}

TEST_CASE("The job manager and the job store are shared with other commands",
          "[cap:simulation-command][req:Schematic launcher calls]") {
  Console c;
  Context context{c};
  // Console set the session's job manager up: it is returned as it is.
  CHECK(&sim::job_manager(context.ctx, c.editor.sim) == &c.editor.sim.jobs);
  sim::ResultStore& store = sim::result_store(context.ctx, c.editor.sim);
  CHECK(store.root == "sim");
  c.inverter_testbench();
  const std::string id = c.ok({"run"});
  CHECK_FALSE(sim::wait_for_jobs(c.editor.sim));
  hefesto::sim::PreparedDeck deck;
  deck.lines = {"* stored by another command", ".end"};
  const auto raw = sim::store_job(context.ctx, c.editor.sim, id, deck);
  CHECK(raw == std::filesystem::path{"sim"} / id / "result.raw");
  CHECK(c.read("sim/" + id + "/deck.spice") == "* stored by another command\n.end\n");
  CHECK(sim::store_job(context.ctx, c.editor.sim, "nope", deck).empty());
  // A session without a worker host: the engine is unavailable.
  Console fresh;
  fresh.editor.sim.engine = sim::EngineStatus::unknown;
  Context other{fresh};
  (void)sim::job_manager(other.ctx, fresh.editor.sim);
  CHECK(fresh.editor.sim.engine == sim::EngineStatus::unavailable);
}

// M9 R7 fix pass: store_job was called only on the -wait paths, so a job
// run without -wait never got its folder ("each job that reaches a final
// state SHALL be stored").
TEST_CASE("A job run without -wait is stored by the next sim call after it ends",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  Console c;
  c.inverter_testbench();
  const std::string id = c.ok({"run"});
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (!c.ok({"status", id}).starts_with("completed") && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  // The `status` call that saw it completed stored it.
  for (const char* file : {"deck.spice", "result.raw", "log.txt", "job.json"}) {
    INFO(file);
    CHECK(c.services.files().exists("sim/" + id + "/" + file));
  }
  CHECK(nlohmann::json::parse(c.read("sim/" + id + "/job.json"))["state"] == "completed");
  CHECK(c.editor.sim.unstored.empty());
}

TEST_CASE("wait_for_jobs stores the jobs that end while it waits",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  Console c;
  c.inverter_testbench();
  c.ok({"extra", "add", "*", "hold-run"});
  const std::string id = c.ok({"run"});
  CHECK_FALSE(c.services.files().exists("sim/" + id + "/job.json"));  // still running
  c.ok({"cancel", id});
  REQUIRE_FALSE(sim::wait_for_jobs(c.editor.sim));
  REQUIRE(c.services.files().exists("sim/" + id + "/job.json"));
  CHECK(nlohmann::json::parse(c.read("sim/" + id + "/job.json"))["state"] == "cancelled");
  CHECK(c.read("sim/" + id + "/deck.spice").starts_with("* hefesto testbench inv_tran"));
}

// Task 13.2: the `sim` command takes its model lines from the bundled
// descriptor, at the testbench's corner.
TEST_CASE("The sim command writes the descriptor's model lines at the corner",
          "[cap:simulation-netlist-preparation][req:Simulation model descriptor in the PDK store]") {
  Console c{2, {"/pdk"}};
  c.file("/pdk/gf180mcuD/libs.tech/ngspice/design.ngspice", "* design\n");
  c.file("/pdk/gf180mcuD/libs.tech/ngspice/sm141064.ngspice", ".lib typical\n.endl\n.lib ss\n.endl\n");
  c.inverter_testbench();
  c.ok({"pdk", "gf180mcuD"});
  c.ok({"corner", "ss"});
  const std::string deck = c.ok({"deck"});
  INFO(deck);
  CHECK(deck.find(".include \"/pdk/gf180mcuD/libs.tech/ngspice/design.ngspice\"") != std::string::npos);
  CHECK(deck.find(".lib \"/pdk/gf180mcuD/libs.tech/ngspice/sm141064.ngspice\" ss") != std::string::npos);
}
