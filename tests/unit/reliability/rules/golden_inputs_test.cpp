// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Replay of the hand-oracle RELIABILITY golden cases whose inputs are rule
// files (tests/golden/RELIABILITY/cases/REL-EMR-04, -05, -08; their
// input/oracle.json lists the expected outcome; design D15).
//
// Owner: RULES.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>

#include "fixture.hpp"
#include "hefesto/reliability/rules/rules.hpp"

namespace rel = hefesto::reliability;
namespace diag = hefesto::diag;
using hefesto::test::rel::codes_of;
using hefesto::test::rel::env;
using hefesto::test::rel::read_text;

namespace {

std::string case_input(const std::string& id, const std::string& file) {
  return read_text(std::string(HEFESTO_SOURCE_DIR) + "/tests/golden/RELIABILITY/cases/" + id + "/input/" + file);
}

diag::Diagnostic rejection(const std::string& file) {
  const std::string text = case_input("REL-EMR-04", "rules/" + file);
  auto parsed = rel::parse_rule_file(text, file);
  if (!parsed.ok()) {
    return parsed.error();
  }
  diag::NullSink sink;
  auto resolved = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  REQUIRE_FALSE(resolved.ok());
  return resolved.error();
}

}  // namespace

TEST_CASE("REL-EMR-04 replay: each invalid rule file is rejected with its code",
          "[cap:reliability-em-rules][req:Rule file validation][golden:REL-EMR-04]") {
  struct Row {
    const char* file;
    const char* code;
  };
  for (const Row& row : {Row{"malformed.json", "REL-EMR-001"}, Row{"value-zero.json", "REL-EMR-003"},
                         Row{"tc-order.json", "REL-EMR-004"}, Row{"perarea-no-thickness.json", "REL-EMR-005"},
                         Row{"overlap.json", "REL-EMR-006"}, Row{"unavailable-with-rules.json", "REL-EMR-007"},
                         Row{"via-and-contact.json", "REL-EMR-009"}}) {
    INFO(row.file);
    const diag::Diagnostic d = rejection(row.file);
    CHECK(d.code == row.code);
    CHECK(d.severity == diag::Severity::error);
  }
  const diag::Diagnostic overlap = rejection("overlap.json");
  CHECK(overlap.text.find("IMAXM1") != std::string::npos);
  CHECK(overlap.text.find("JMAXM1") != std::string::npos);
}

TEST_CASE("REL-EMR-05 replay: metal9 is ignored, the rule still applies to metal1",
          "[cap:reliability-em-rules][req:Rule file validation][golden:REL-EMR-05]") {
  auto parsed = rel::parse_rule_file(case_input("REL-EMR-05", "rules/metal9.json"), "metal9.json");
  REQUIRE(parsed.ok());
  diag::CollectingSink sink;
  auto set = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  REQUIRE(set.ok());
  const auto diagnostics = sink.take();
  REQUIRE(codes_of(diagnostics) == std::vector<std::string>{"REL-EMR-008"});
  CHECK(diagnostics.front().text.find("metal9") != std::string::npos);
  rel::LimitQuery q;
  q.type = env().type("metal1");
  q.width_um = 1.0;
  const rel::LimitResult r = set.value().lookup(q, sink);
  CHECK(r.rule_id == "JMAXM1");
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Catch::Approx(1.0));
}

TEST_CASE("REL-EMR-08 replay: the project override is the effective file",
          "[cap:reliability-em-rules][req:Rule source precedence][golden:REL-EMR-08]") {
  rel::RuleSources sources;
  sources.project = rel::RuleCandidate{rel::RuleOrigin::project, "project/reliability/em-rules.json",
                                       case_input("REL-EMR-08", "project/reliability/em-rules.json"), {}};
  sources.pdk_store =
      rel::RuleCandidate{rel::RuleOrigin::pdk_store, "bundled", std::string{*rel::bundled_rule_file("sg13g2")}, {}};
  diag::NullSink sink;
  auto set = rel::select_rules(sources, "sg13g2", *env().technology, sink);
  REQUIRE(set.ok());
  CHECK(set.value().origin() == rel::RuleOrigin::project);
  CHECK(set.value().source_path() == "project/reliability/em-rules.json");
  rel::LimitQuery q;
  q.type = env().type("metal2");
  q.width_um = 1.0;
  const rel::LimitResult r = set.value().lookup(q, sink);
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Catch::Approx(1.5));
}
