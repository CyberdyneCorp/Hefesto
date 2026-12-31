// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sign-off item "Electromigration and IR drop" (capability
// reliability-em-check, "Sign-off checklist item"; openspec/changes/
// m10-reliability task 11.1; REL-EM-12).
//
// Owner: SIGNOFF.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include <nlohmann/json.hpp>

#include "../cmd/session_fixture.hpp"
#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/reliability/signoff/signoff.hpp"
#include "hefesto/tapeout/signoff/run/order.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"

namespace rel = hefesto::reliability;
namespace so = hefesto::tapeout::signoff;
using hefesto::test::relrun::nfet_job;
using hefesto::test::relrun::Session;

#define ITEM "[cap:reliability-em-check][req:Sign-off checklist item]"

namespace {

so::ItemSpec spec() {
  const auto entry = so::default_item("em-ir");
  REQUIRE(entry);
  so::ItemSpec out;
  out.id = entry->id;
  out.severity = entry->severity;
  return out;
}

so::ItemOutcome evaluate(Session& s) {
  return rel::ReliabilityItemProvider(s.editor).evaluate(s.files(), "core", spec());
}

bool says(const so::ItemOutcome& o, std::string_view text) {
  return std::any_of(o.messages.begin(), o.messages.end(),
                     [&](const so::Message& m) { return m.text.find(text) != std::string::npos; });
}

constexpr const char* kIr = "irdrop -net VDD=1.2 -net VSS:ground -job j7";

/// The project's rule file: ndiff limited to `limit` mA/µm.
void project_rules(Session& s, double limit) {
  const std::string value = std::to_string(limit);
  s.write("reliability/em-rules.json",
          R"({"schema": 1, "pdk": "relrun", "status": "user", "source": {"document": "test"},)"
          R"( "basis": {"temperatureC": 105},)"
          R"( "rules": [{"id": "JND", "types": ["ndiff"], "kind": "wire", "metric": "avg", "direction": "any",)"
          R"( "limit": {"type": "perWidth", "values": [{"tC": 25, "value": )" +
              value + R"(}, {"tC": 125, "value": )" + value + "}]}}]}");
}

/// An IR and an EM run of `core` with job j7.
void run_both(Session& s) {
  REQUIRE(s.run(kIr).ok());
  REQUIRE(s.run("emcheck -supplies -source irdrop").ok());
}

}  // namespace

TEST_CASE("the em-ir item without runs", ITEM) {
  Session s;
  const auto none = evaluate(s);
  CHECK(none.result == so::Result::not_applicable);  // no rules for `relrun`, no IR run
  s.device_map();
  s.job("j7", nfet_job(1.0));
  REQUIRE(s.run(kIr).ok());
  const auto ir_only = evaluate(s);
  CHECK(ir_only.result == so::Result::not_run);
  CHECK(says(ir_only, "no EM run of core"));
}

TEST_CASE("a budget violation of the newest IR run fails the item at the profile's severity", ITEM) {
  Session s;
  s.device_map();
  s.job("j7", nfet_job(50.0));
  REQUIRE(s.run(std::string{kIr} + " -budget VDD=0 -budget VSS=0").ok());
  const auto out = evaluate(s);
  CHECK(out.result == so::Result::warning);  // the item's default severity
  CHECK(says(out, "over the drop budget"));
  auto error = spec();
  error.severity = so::Severity::blocking;
  CHECK(rel::ReliabilityItemProvider(s.editor).evaluate(s.files(), "core", error).result == so::Result::fail);
}

TEST_CASE("a pass, and a violation of the newest EM run", ITEM) {
  Session s;
  s.device_map();
  s.job("j7", nfet_job(1.0));
  project_rules(s, 1e6);
  run_both(s);
  const auto pass = evaluate(s);
  CHECK(pass.result == so::Result::pass);
  CHECK(says(pass, "have no failures"));
  project_rules(s, 1e-6);
  CHECK(evaluate(s).result == so::Result::not_run);  // the rule file changed
  REQUIRE(s.run("emcheck -supplies -source irdrop").ok());
  const auto fail = evaluate(s);
  CHECK(fail.result == so::Result::warning);
  CHECK(says(fail, "electromigration violations"));
}

TEST_CASE("the qualifiers of the runs are shown", ITEM) {
  Session s;
  project_rules(s, 1e6);
  REQUIRE(s.run("irdrop -net VDD=1.2 -net VSS:ground -source estimate -current VDD=1e-6 -current VSS=1e-6").ok());
  REQUIRE(s.run("emcheck -supplies -source irdrop").ok());
  const auto out = evaluate(s);
  CHECK(out.result == so::Result::pass);
  CHECK(says(out, "estimated"));
}

TEST_CASE("Stale after edit (REL-EM-12)", ITEM) {
  Session s;
  s.device_map();
  s.job("j7", nfet_job(1.0));
  project_rules(s, 1e6);
  run_both(s);
  const auto before = evaluate(s);
  REQUIRE(before.result == so::Result::pass);
  so::RunResult checklist;
  so::ItemResult item;
  item.id = "em-ir";
  item.result = before.result;
  item.fingerprint = before.fingerprint;
  checklist.items = {item};
  const auto freshness = [&] {
    so::CurrentInputs now{checklist.key, {}};
    now.fingerprints["em-ir"] = evaluate(s).fingerprint;
    return so::staleness(checklist, now).at(0);
  };
  CHECK(freshness() == so::Staleness::fresh);
  s.edit();
  CHECK(freshness() == so::Staleness::stale_fingerprint);
  const auto stale = evaluate(s);
  CHECK(stale.result == so::Result::not_run);
  CHECK(says(stale, "is stale"));
  REQUIRE(s.run("save core").ok());
  CHECK(freshness() == so::Staleness::stale_fingerprint);
  REQUIRE(s.run("extract path /w").ok());  // the cell was saved in the working folder
  REQUIRE(s.run("extract").ok());
  run_both(s);
  CHECK(evaluate(s).result == so::Result::pass);
}

TEST_CASE("signoff run reports the item from the session's runs", ITEM) {
  Session s;
  s.device_map();
  s.job("j7", nfet_job(1.0));
  project_rules(s, 1e6);
  run_both(s);
  s.write("p.json", R"({"id": "mine", "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A"]},
                        "checks": [{"id": "em-ir"}]})");
  // A stream file with an empty cell `core`: the item reads the session.
  std::string gds;
  const auto record = [&](int type, int data, const std::string& body) {
    const std::size_t size = body.size() + 4;
    gds += static_cast<char>(size >> 8U);
    gds += static_cast<char>(size & 0xFFU);
    gds += static_cast<char>(type);
    gds += static_cast<char>(data);
    gds += body;
  };
  const std::string dates(24, '\0');
  record(0x00, 2, std::string{"\x02\x58", 2});
  record(0x01, 2, dates);
  record(0x02, 6, "lib1");
  record(0x03, 5, std::string{"\x3E\x41\x89\x37\x4B\xC6\xA7\xF0\x39\x44\xB8\x2F\xA0\x9B\x5A\x54", 16});
  record(0x05, 2, dates);
  record(0x06, 6, "core");
  record(0x07, 0, "");
  record(0x04, 0, "");
  s.write("core.gds", gds);
  const auto r = s.run("signoff run -profile p.json -out so core.gds");
  if (!r.ok()) {
    FAIL(r.diagnostics.front().code + " " + r.diagnostics.front().text);
  }
  const std::string words = r.value.to_string();  // run id, readiness, open items
  const auto doc = nlohmann::json::parse(s.read("so/" + words.substr(0, words.find(' ')) + "/results.json"));
  const auto& items = doc.at("items");
  const auto item = std::find_if(items.begin(), items.end(), [](const auto& i) { return i.at("id") == "em-ir"; });
  REQUIRE(item != items.end());
  INFO(item->dump());
  CHECK(item->at("result") == "pass");
}
