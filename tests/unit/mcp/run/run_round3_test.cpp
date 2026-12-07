// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The round-3 run tools (capability agent-mcp-server "Tool catalogue",
// "Tool results equal script results", "Resources"; design D9; tasks
// 13.1-13.4): lvs, simulate, route and place_block against their
// equivalent scripts, in both magic-compat settings (design D5). The
// simulation runs on the fake engine of the `sim` command tests.
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "../../sim/cmd/sim_fixture.hpp"
#include "../parity/mcp_fixture.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/resources/catalogue.hpp"
#include "hefesto/mcp/resources/results.hpp"
#include "hefesto/mcp/tools/descriptor.hpp"
#include "hefesto/mcp/tools/run/run_tools.hpp"
#include "hefesto/mcp/tools/tcl_result_text.hpp"

namespace {

using hefesto::mcp::Json;
using hefesto::mcp::test::has_code;
using hefesto::mcp::test::McpSession;
using hefesto::mcp::test::text_of;
namespace codes = hefesto::mcp::codes;
namespace mcp = hefesto::mcp;
namespace simtest = hefesto::test::simcmd;

constexpr const char* kNetlist = ".subckt t A\n.ends\n";

/// A layout cell `t` with a metal1 wire under the port label A, and the
/// netlist file t.spice.
void lvs_fixture(McpSession& s) {
  s.edit_new("t");
  s.ok("box values 0 0 100 20; paint metal1; label A c metal1; port make 1");
  REQUIRE(s.files().write_atomic("t.spice", kNetlist).ok());
}

/// Installs the fake simulation engine of the `sim` command tests.
void fake_engine(McpSession& s, simtest::EngineHost& host) {
  hefesto::sim::JobManagerOptions o;
  o.make_engine = [&host]() -> hefesto::diag::Outcome<std::unique_ptr<hefesto::sim::Engine>> {
    return std::unique_ptr<hefesto::sim::Engine>(std::make_unique<simtest::FakeEngine>(host));
  };
  o.pool = hefesto::sim::PoolInputs{16, 0, 0, 2};
  s.editor().sim.jobs = hefesto::sim::JobManager(std::move(o));
  s.editor().sim.engine = hefesto::sim::EngineStatus::available;
  REQUIRE(s.files().write_atomic("inv.spice", ".subckt inv A Y VPWR VGND\nR1 A Y 1k\nR2 Y VGND 1k\n.ends\n").ok());
}

const char* kSimArgs = R"({"netlist":"inv.spice","subckt":"inv","pdk":"sky130A",
  "bind":[["A","in"],["Y","out"],["VPWR","vdd"],["VGND","0"]],
  "sources":[["Vdd","vdd","0","dc","1.8","-supply"],["Vin","in","0","pulse","0","1.8","1n","100p","100p","5n","10n"]],
  "analysis":[["tran","10p","20n"]]})";

// simulate's equivalent script up to `sim run -wait` (design D9).
const std::vector<std::string> kSimScript = {
    "sim testbench delete mcp", "sim testbench new mcp", "sim dut netlist inv.spice inv", "sim pdk sky130A",
    "sim bind A in", "sim bind Y out", "sim bind VPWR vdd", "sim bind VGND 0",
    "sim source Vdd vdd 0 dc 1.8 -supply", "sim source Vin in 0 pulse 0 1.8 1n 100p 100p 5n 10n",
    "sim analysis add tran 10p 20n"};

}  // namespace

TEST_CASE("lvs equals its script and is recorded for hefesto://lvs", "[cap:agent-mcp-server][req:Tool catalogue]") {
  // The success path on a real PDK is MCP-RUN-01..03 (sky130A); here the
  // tool and its script must end the same way on the test technology.
  for (const bool compat : {true, false}) {
    McpSession tool{compat};
    McpSession script{compat};
    lvs_fixture(tool);
    lvs_fixture(script);
    mcp::resources::Catalogue catalogue{tool.editor(), {"/work", mcp::tools::Grant::all()}};
    auto r = tool.call("lvs", R"({"layout_cell":"t","netlist":"t.spice","netlist_cell":"t"})");
    REQUIRE(r.ok());
    const hefesto::cmd::CommandResult expected = script.run("lvs -layout t {t.spice t} -list");
    INFO(compat);
    REQUIRE(r.value().is_error == !expected.ok());
    auto read = catalogue.read("hefesto://lvs/t");
    REQUIRE(read.ok());
    const Json resource = Json::parse(read.value().front().text);
    if (!expected.ok()) {
      REQUIRE_FALSE(expected.diagnostics.empty());
      CHECK(has_code(r.value(), expected.diagnostics.front().code));
      CHECK(resource["result"].is_null());  // a failed run records nothing
      continue;
    }
    CHECK(text_of(r.value()) == hefesto::mcp::tools::tcl_result_text(expected.value));
    CHECK(resource["result"]["match"] == r.value().structured["match"]);
    CHECK(resource["result"]["layout_cell"] == "t");
  }
}

TEST_CASE("lvs pair match flag from the -list keys", "[cap:agent-mcp-server][req:Tool catalogue]") {
  using hefesto::cmd::Value;
  const Value good{Value::List{"name", Value::List{"a", "b"}, "devices", Value::List{"{}", "{}"}, "nets",
                               Value::List{3, 3}, "badnets", Value::List{}, "badelements", Value::List{}}};
  CHECK(mcp::run::lvs_pair_matches(good));
  const Value bad_nets{Value::List{"nets", Value::List{3, 4}, "badnets", Value::List{}, "badelements", Value::List{}}};
  CHECK_FALSE(mcp::run::lvs_pair_matches(bad_nets));
  const Value props{Value::List{"badnets", Value::List{}, "badelements", Value::List{}, "properties", "x"}};
  CHECK_FALSE(mcp::run::lvs_pair_matches(props));
  const Value badnet{Value::List{"badnets", Value::List{"{n1 {}}"}, "badelements", Value::List{}}};
  CHECK_FALSE(mcp::run::lvs_pair_matches(badnet));
}

TEST_CASE("lvs of an unknown layout cell runs nothing", "[cap:agent-mcp-server][req:Tool catalogue]") {
  McpSession s;
  auto r = s.call("lvs", R"({"layout_cell":"nosuch","netlist":"t.spice"})");
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kNoSuchCell));
}

TEST_CASE("simulate equals its script", "[cap:agent-mcp-server][req:Tool results equal script results]") {
  for (const bool compat : {true, false}) {
    McpSession s{compat};
    simtest::EngineHost host;
    fake_engine(s, host);
    auto r = s.call("simulate", kSimArgs);
    REQUIRE(r.ok());
    INFO(compat);
    for (const auto& d : r.value().diagnostics) {
      UNSCOPED_INFO(d.code << ": " << d.text);
    }
    REQUIRE_FALSE(r.value().is_error);
    const Json& out = r.value().structured;
    CHECK(out["status"].get<std::string>().starts_with("completed"));
    CHECK(out["csv_path"] == "mcp.csv");
    CHECK_FALSE(out["truncated"].get<bool>());
    for (const std::string& line : kSimScript) {
      s.ok(line);
    }
    const auto jobs = s.run("sim run -wait");
    REQUIRE(jobs.ok());
    const auto* ids = std::get_if<hefesto::cmd::Value::List>(&jobs.value.data());
    REQUIRE(ids != nullptr);
    REQUIRE_FALSE(ids->empty());
    s.ok("sim export " + ids->front().to_string() + " script.csv -format csv");
    auto csv = s.files().read("script.csv");
    REQUIRE(csv.ok());
    CHECK(text_of(r.value()) == csv.value());
  }
}

TEST_CASE("simulate measures and its DUT rule", "[cap:agent-mcp-server][req:Tool catalogue]") {
  McpSession s;
  simtest::EngineHost host;
  fake_engine(s, host);
  std::string args = kSimArgs;
  args.insert(args.size() - 1, R"(,"measures":[{"plot":"tran1","kind":"max","vector":"out"}])");
  auto r = s.call("simulate", args);
  REQUIRE(r.ok());
  if (!r.value().is_error) {
    REQUIRE(r.value().structured["measures"].size() == 1);
    CHECK(r.value().structured["measures"][0]["vector"] == "out");
  } else {
    CHECK(has_code(r.value(), codes::kCommandFailed));  // the measure's own error, as the script's
  }
  // Both DUT kinds, or neither: refused before any command runs.
  auto both = s.call("simulate", R"({"netlist":"inv.spice","layout_cell":"t","analysis":[["op"]]})");
  REQUIRE(both.ok());
  CHECK(both.value().is_error);
  CHECK(has_code(both.value(), codes::kSchemaMismatch));
  auto none = s.call("simulate", R"({"analysis":[["op"]]})");
  REQUIRE(none.ok());
  CHECK(none.value().is_error);
}

TEST_CASE("route equals its script", "[cap:agent-mcp-server][req:Tool results equal script results]") {
  for (const bool compat : {true, false}) {
    McpSession tool{compat};
    McpSession script{compat};
    for (McpSession* s : {&tool, &script}) {
      s->edit_new("r");
      s->ok("box values 0 0 20 20; paint metal1; label A c metal1");
      s->ok("box values 200 0 220 20; paint metal1; label B c metal1");
    }
    auto r = tool.call("route", R"({"cell":"r","from":{"label":"A"},"to":{"label":"B"}})");
    REQUIRE(r.ok());
    const hefesto::cmd::CommandResult expected = script.run("iroute route -sLabel A -dLabel B");
    INFO(compat);
    CHECK(r.value().is_error == !expected.ok());
    if (expected.ok()) {
      CHECK(text_of(r.value()) == expected.value.to_string());
    }
    CHECK(tool.layout() == script.layout());
  }
}

TEST_CASE("route by point and rectangle in microns", "[cap:agent-mcp-server][req:Argument units and coordinates]") {
  McpSession tool;
  McpSession script;
  for (McpSession* s : {&tool, &script}) {
    s->edit_new("r");
    s->ok("box values 0 0 20 20; paint metal1");
    s->ok("box values 200 0 220 20; paint metal1");
  }
  auto r = tool.call("route", R"({"from":{"point":[0.1,0.1]},"to":{"rect":[2,0,2.2,0.2]},
                                  "start_layers":["metal1"],"dest_layers":["metal1"]})");
  REQUIRE(r.ok());
  const auto expected =
      script.run("iroute route -sPoint 10i 10i -dRect 200i 0i 220i 20i -sLayers metal1 -dLayers metal1");
  CHECK(r.value().is_error == !expected.ok());
  CHECK(tool.layout() == script.layout());
  auto bad = tool.call("route", R"({"from":{"point":[0,0],"label":"A"},"to":{"label":"B"}})");
  REQUIRE(bad.ok());
  CHECK(has_code(bad.value(), codes::kSchemaMismatch));
}

TEST_CASE("place_block equals its script", "[cap:agent-mcp-server][req:Tool results equal script results]") {
  for (const bool compat : {true, false}) {
    McpSession tool{compat};
    McpSession script{compat};
    tool.edit_new("top");
    script.edit_new("top");
    auto r = tool.call("place_block", R"({"cell":"top","block":"nosuch","at":[1,2],"orientation":"FN","name":"u1"})");
    REQUIRE(r.ok());
    const auto expected = script.run("block place nosuch 1 2 FN -name u1");
    INFO(compat);
    CHECK(r.value().is_error == !expected.ok());
    if (!expected.ok()) {
      REQUIRE_FALSE(expected.diagnostics.empty());
      CHECK(has_code(r.value(), expected.diagnostics.front().code));
    } else {
      CHECK(text_of(r.value()) == expected.value.to_string());
    }
    CHECK(tool.layout() == script.layout());
  }
}

TEST_CASE("place_block is listed only with the block command", "[cap:agent-mcp-server][req:Tool catalogue]") {
  McpSession s;
  const auto names = [](const std::vector<const mcp::tools::ToolDescriptor*>& listed) {
    std::vector<std::string> out;
    for (const auto* d : listed) {
      out.push_back(d->name);
    }
    return out;
  };
  const auto with = names(s.tools().listed(s.commands(), mcp::tools::Grant::all()));
  CHECK(std::ranges::find(with, "place_block") != with.end());
  hefesto::cmd::CommandRegistry bare;  // no digital flow: no `block`
  const auto without = names(s.tools().listed(bare, mcp::tools::Grant::all()));
  CHECK(std::ranges::find(without, "place_block") == without.end());
  const mcp::tools::ToolDescriptor* d = s.tools().find("place_block");
  REQUIRE(d != nullptr);
  CHECK(d->cls == mcp::tools::ToolClass::edit);
  CHECK(d->commands == std::vector<std::string>{"block"});
}

TEST_CASE("Every round-3 schema passes the self-check", "[cap:agent-mcp-server][req:Tool catalogue]") {
  McpSession s;
  CHECK(s.tools().self_check().ok());
  for (const char* name : {"lvs", "simulate", "route", "place_block", "view_image", "plot_image", "view3d_image"}) {
    INFO(name);
    CHECK(s.tools().find(name) != nullptr);
  }
}
