// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// EM rule files (capability reliability-em-rules; openspec/changes/
// m10-reliability tasks 3.1-3.4, 3.6): validation, precedence, lookup,
// temperature, the bundled files and `emrules show` lines.
//
// Owner: RULES.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "fixture.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/rules/rules.hpp"

namespace rel = hefesto::reliability;
namespace diag = hefesto::diag;
using Catch::Approx;
using hefesto::test::rel::codes_of;
using hefesto::test::rel::env;

#define VALIDATION "[cap:reliability-em-rules][req:Rule file validation]"
#define PRECEDENCE "[cap:reliability-em-rules][req:Rule source precedence]"
#define LOOKUP "[cap:reliability-em-rules][req:Limit lookup]"
#define TEMPERATURE "[cap:reliability-em-rules][req:Temperature dependence]"
#define IHP "[cap:reliability-em-rules][req:Bundled rules for IHP sg13g2]"
#define GF "[cap:reliability-em-rules][req:Bundled rules for gf180mcu]"
#define SKY "[cap:reliability-em-rules][req:No bundled rules for sky130]"
#define STORE "[cap:reliability-em-rules][req:EM rule file in the PDK store]"
#define AUTHORING "[cap:reliability-em-rules][req:Rule file authoring and inspection]"
#define TERMINAL "[cap:reliability-em-rules][req:Resistor-terminal and fill types]"

namespace {

std::string file_with(const std::string& rules, const std::string& status = "user") {
  return R"({"schema": 1, "pdk": "reltest", "status": ")" + status + R"(", "source": {"document": "test"}, "rules": [)" +
         rules + "]}";
}

std::string wire_rule(const std::string& id, const std::string& types, const std::string& width,
                      const std::string& limit = R"({"type": "perWidth", "values": [{"tC": 105, "value": 1}]})") {
  return R"({"id": ")" + id + R"(", "types": [)" + types + R"(], "kind": "wire", "metric": "avg", "direction": "any", )" +
         (width.empty() ? std::string{} : R"("width": )" + width + ", ") + R"("limit": )" + limit + "}";
}

std::string error_code(std::string_view text) {
  diag::CollectingSink sink;
  auto parsed = rel::parse_rule_file(text, "t.json");
  if (!parsed.ok()) {
    return parsed.error().code;
  }
  auto resolved = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  return resolved.ok() ? std::string{} : resolved.error().code;
}

rel::RuleSet bundled(std::string_view pdk) {
  const auto text = rel::bundled_rule_file(pdk);
  REQUIRE(text.has_value());
  auto parsed = rel::parse_rule_file(*text, pdk);
  REQUIRE(parsed.ok());
  diag::NullSink sink;
  auto resolved = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  REQUIRE(resolved.ok());
  return std::move(resolved).value();
}

rel::LimitQuery wire(std::string_view type, double width, rel::Metric metric = rel::Metric::avg,
                     rel::Direction dir = rel::Direction::uni, std::optional<double> temp = std::nullopt) {
  rel::LimitQuery q;
  q.type = env().type(type);
  q.kind = rel::Kind::wire;
  q.width_um = width;
  q.metric = metric;
  q.direction = dir;
  q.temp_c = temp;
  return q;
}

rel::LimitQuery cut(std::string_view type, rel::Kind kind, std::optional<double> temp = std::nullopt) {
  rel::LimitQuery q;
  q.type = env().type(type);
  q.kind = kind;
  q.temp_c = temp;
  return q;
}

}  // namespace

TEST_CASE("Overlapping width ranges", VALIDATION) {
  const std::string text = file_with(
      wire_rule("A1", R"("metal1")", R"({"min": 0.16, "max": 0.36})") + ", " +
      wire_rule("B1", R"("metal1")", R"({"min": 0.30})"));
  auto parsed = rel::parse_rule_file(text, "t.json");
  REQUIRE(parsed.ok());
  diag::CollectingSink sink;
  auto resolved = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  REQUIRE_FALSE(resolved.ok());
  CHECK(resolved.error().code == "REL-EMR-006");
  CHECK(resolved.error().text.find("A1") != std::string::npos);
  CHECK(resolved.error().text.find("B1") != std::string::npos);
}

TEST_CASE("Unknown layer name", VALIDATION) {
  auto parsed = rel::parse_rule_file(file_with(wire_rule("JM1", R"("metal1", "metal9")", "")), "t.json");
  REQUIRE(parsed.ok());
  diag::CollectingSink sink;
  auto resolved = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  REQUIRE(resolved.ok());
  const auto diagnostics = sink.take();
  REQUIRE(diagnostics.size() == 1);
  CHECK(diagnostics.front().code == "REL-EMR-008");
  CHECK(diagnostics.front().severity == diag::Severity::warning);
  CHECK(diagnostics.front().text.find("\"metal9\"") != std::string::npos);
  const rel::LimitResult r = resolved.value().lookup(wire("metal1", 2.0), sink);
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Approx(2.0));
  CHECK(r.rule_id == "JM1");
}

TEST_CASE("REL-EMR-04: each invalid file gives its code", VALIDATION) {
  const std::string good = wire_rule("W", R"("metal1")", "");
  CHECK(error_code("{not json") == "REL-EMR-001");
  CHECK(error_code(R"({"schema": 2, "pdk": "x", "status": "user", "source": {"document": "d"}, "rules": []})") ==
        "REL-EMR-001");
  CHECK(error_code(R"({"schema": 1, "status": "user", "source": {"document": "d"}, "rules": []})") == "REL-EMR-002");
  CHECK(error_code(file_with(good).replace(1, 0, R"("extra": 1, )")) == "REL-EMR-002");
  CHECK(error_code(file_with(wire_rule("W", R"("metal1")", "",
                                       R"({"type": "perWidth", "values": [{"tC": 105, "value": 0}]})"))) ==
        "REL-EMR-003");
  CHECK(error_code(file_with(wire_rule("W", R"("metal1")", "", R"({"type": "perWidth", "values": []})"))) ==
        "REL-EMR-003");
  CHECK(error_code(file_with(wire_rule(
            "W", R"("metal1")", "",
            R"({"type": "perWidth", "values": [{"tC": 110, "value": 1}, {"tC": 85, "value": 2}]})"))) ==
        "REL-EMR-004");
  CHECK(error_code(file_with(wire_rule("W", R"("metal1")", "",
                                       R"({"type": "perArea", "values": [{"tC": 105, "value": 1}]})"))) ==
        "REL-EMR-005");
  CHECK(error_code(file_with(good + ", " + wire_rule("V", R"("metal1")", R"({"min": 1.0})"))) == "REL-EMR-006");
  CHECK(error_code(file_with(good, "unavailable")) == "REL-EMR-007");
  const std::string via =
      R"({"id": "V1", "types": ["via1"], "kind": "via", "metric": "avg", "direction": "any", "limit": {"type": "perCut", "values": [{"tC": 105, "value": 1}]}})";
  const std::string contact =
      R"({"id": "C1", "types": ["via1"], "kind": "contact", "metric": "avg", "direction": "any", "limit": {"type": "perCut", "values": [{"tC": 105, "value": 1}]}})";
  CHECK(error_code(file_with(via + ", " + contact)) == "REL-EMR-009");
  CHECK(error_code(file_with(good)).empty());
}

TEST_CASE("an EM rule file over the input limits is refused", "[cap:reliability-ir-drop][req:Reliability input limits]") {
  rel::Limits limits;
  limits.rule_count = 1;
  const std::string text =
      file_with(wire_rule("A", R"("metal1")", "") + ", " + wire_rule("B", R"("metal2")", ""));
  auto many = rel::parse_rule_file(text, "t.json", limits);
  REQUIRE_FALSE(many.ok());
  CHECK(many.error().code == "REL-LIMIT-001");
  CHECK(many.error().text.find("1 rules") != std::string::npos);
  limits = rel::Limits{};
  limits.rule_file_bytes = 16;
  auto big = rel::parse_rule_file(text, "t.json", limits);
  REQUIRE_FALSE(big.ok());
  CHECK(big.error().code == "REL-LIMIT-001");
  CHECK(rel::Limits{}.rule_file_bytes == 1024 * 1024);
  CHECK(rel::Limits{}.rule_count == 4096);
}

TEST_CASE("Project override wins", PRECEDENCE) {
  std::string project{*rel::bundled_rule_file("sg13g2")};
  const std::string from = R"("id": "JMAXM2")";
  const auto at = project.find(from);
  REQUIRE(at != std::string::npos);
  const auto value = project.find(R"("value": 2)", at);
  project.replace(value, 11, R"("value": 1.5)");
  rel::RuleSources sources;
  sources.project = rel::RuleCandidate{rel::RuleOrigin::project, "/p/reliability/em-rules.json", project, {}};
  sources.pdk_store = rel::RuleCandidate{rel::RuleOrigin::pdk_store, "bundled", std::string{*rel::bundled_rule_file("sg13g2")}, {}};
  diag::NullSink sink;
  auto set = rel::select_rules(sources, "sg13g2", *env().technology, sink);
  REQUIRE(set.ok());
  CHECK(set.value().origin() == rel::RuleOrigin::project);
  CHECK(set.value().source_path() == "/p/reliability/em-rules.json");
  const rel::LimitResult r = set.value().lookup(wire("metal2", 1.0), sink);
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Approx(1.5));
  CHECK(r.rule_id == "JMAXM2");
}

TEST_CASE("sky130 without user data", PRECEDENCE SKY) {
  for (const char* pdk : {"sky130A", "sky130B"}) {
    INFO(pdk);
    rel::RuleSources sources;
    sources.pdk_store = rel::RuleCandidate{rel::RuleOrigin::pdk_store, "bundled", std::string{*rel::bundled_rule_file(pdk)}, {}};
    diag::CollectingSink sink;
    auto set = rel::select_rules(sources, pdk, *env().technology, sink);
    REQUIRE(set.ok());
    CHECK(set.value().origin() == rel::RuleOrigin::none);
    const auto diagnostics = sink.take();
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().code == "REL-EMR-020");
    CHECK(diagnostics.front().text.find(std::string{"no EM limits are available for "} + pdk) != std::string::npos);
    const rel::LimitResult r = set.value().lookup(wire("metal1", 1.0), sink);
    CHECK_FALSE(r.limit_ma);
    CHECK(r.unchecked == rel::Unchecked::no_rules);
    auto parsed = rel::parse_rule_file(*rel::bundled_rule_file(pdk), pdk);
    REQUIRE(parsed.ok());
    CHECK(parsed.value().status == rel::RuleStatus::unavailable);
    CHECK(parsed.value().source.document.find("(x.4)") != std::string::npos);
  }
}

TEST_CASE("adapters follow the PDK store, the first plugin id in code-point order", PRECEDENCE) {
  const std::string a = file_with(wire_rule("FROM_A", R"("metal1")", ""));
  const std::string b = file_with(wire_rule("FROM_B", R"("metal1")", ""));
  rel::RuleSources sources;
  sources.other_adapters = {rel::RuleCandidate{rel::RuleOrigin::other_adapter, "b", b, "org.b"},
                            rel::RuleCandidate{rel::RuleOrigin::other_adapter, "a", a, "org.a"}};
  diag::NullSink sink;
  auto set = rel::select_rules(sources, "x", *env().technology, sink);
  REQUIRE(set.ok());
  CHECK(set.value().lookup(wire("metal1", 1.0), sink).rule_id == "FROM_A");
  sources.selected_adapter = rel::RuleCandidate{rel::RuleOrigin::selected_adapter, "b", b, "org.b"};
  set = rel::select_rules(sources, "x", *env().technology, sink);
  REQUIRE(set.ok());
  CHECK(set.value().lookup(wire("metal1", 1.0), sink).rule_id == "FROM_B");
}

TEST_CASE("REL-EMR-06: sg13g2 lookups", LOOKUP IHP) {
  const rel::RuleSet set = bundled("sg13g2");
  diag::NullSink sink;
  struct Row {
    const char* type;
    double width;
    double limit;
    const char* id;
  };
  for (const Row& row : {Row{"metal1", 0.20, 0.36, "IMAXM1"}, Row{"metal1", 0.36, 0.36, "IMAXM1"},
                         Row{"metal1", 0.50, 0.50, "JMAXM1"}, Row{"metal2", 1.00, 2.00, "JMAXM2"}}) {
    INFO(row.type << " " << row.width);
    const rel::LimitResult r = set.lookup(wire(row.type, row.width), sink);
    REQUIRE(r.limit_ma);
    CHECK(*r.limit_ma == Approx(row.limit));
    CHECK(r.rule_id == row.id);
  }
  CHECK(set.lookup(wire("metal1", 0.10), sink).unchecked == rel::Unchecked::no_rule);
}

TEST_CASE("Narrow IHP metal1 uses the absolute limit", LOOKUP) {
  diag::NullSink sink;
  const rel::LimitResult r = bundled("sg13g2").lookup(wire("metal1", 0.20, rel::Metric::avg, rel::Direction::uni, 105.0), sink);
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Approx(0.36));
  CHECK(r.rule_id == "IMAXM1");
  CHECK(r.type == rel::LimitType::absolute);
}

TEST_CASE("Wide IHP metal2 scales with width", LOOKUP) {
  diag::NullSink sink;
  const rel::LimitResult r = bundled("sg13g2").lookup(wire("metal2", 1.00, rel::Metric::avg, rel::Direction::uni, 105.0), sink);
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Approx(2.0));
  CHECK(r.rule_id == "JMAXM2");
}

TEST_CASE("Width boundary", LOOKUP) {
  diag::NullSink sink;
  const rel::LimitResult r = bundled("sg13g2").lookup(wire("metal1", 0.36), sink);
  REQUIRE(r.limit_ma);
  CHECK(r.rule_id == "IMAXM1");
  CHECK(*r.limit_ma == Approx(0.36));
}

TEST_CASE("TopVia2 per-cut limit", IHP) {
  diag::NullSink sink;
  const rel::LimitResult r = bundled("sg13g2").lookup(cut("via6", rel::Kind::via, 105.0), sink);
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Approx(10.0));
  CHECK(r.rule_id == "JMAXTVIA2");
  CHECK(r.type == rel::LimitType::per_cut);
}

TEST_CASE("the direction preference falls back for bidirectional current", LOOKUP) {
  diag::NullSink sink;
  const rel::RuleSet set = bundled("gf180mcuD");
  // bi + avg: no bi/avg or any/avg rule, so the uni/avg rule applies.
  const rel::LimitResult r = set.lookup(wire("metal1", 1.0, rel::Metric::avg, rel::Direction::bi, 110.0), sink);
  REQUIRE(r.limit_ma);
  CHECK(r.rule_id == "EM_MX_UNI");
  CHECK(*r.limit_ma == Approx(1.0));
  // uni + peakdir: only a bi rule exists, never used for uni current.
  CHECK(set.lookup(wire("metal1", 1.0, rel::Metric::peakdir, rel::Direction::uni, 110.0), sink).unchecked ==
        rel::Unchecked::no_rule);
}

TEST_CASE("gf180 interpolation at 100 °C", TEMPERATURE) {
  const std::vector<rel::TempPoint> points{{85, 2.09}, {110, 1.0}};
  const auto v = rel::limit_at(points, 100.0);
  REQUIRE(v);
  CHECK(*v == Approx(1.3271).margin(5e-5));
}

TEST_CASE("Below the table", TEMPERATURE) {
  const std::vector<rel::TempPoint> points{{85, 2.09}, {110, 1.0}};
  CHECK(rel::limit_at(points, 27.0) == 2.09);
}

TEST_CASE("Above the table", TEMPERATURE) {
  diag::CollectingSink sink;
  const rel::RuleSet set = bundled("sg13g2");
  const rel::LimitResult r = set.lookup(wire("metal2", 1.0, rel::Metric::avg, rel::Direction::uni, 125.0), sink);
  CHECK_FALSE(r.limit_ma);
  CHECK(r.unchecked == rel::Unchecked::above_table);
  (void)set.lookup(wire("metal2", 1.5, rel::Metric::avg, rel::Direction::uni, 125.0), sink);
  CHECK(codes_of(sink.take()) == std::vector<std::string>{"REL-EMR-010"});  // once per rule
}

TEST_CASE("REL-EMR-07: gf180mcuD metal1 uni over temperature", TEMPERATURE GF) {
  const rel::RuleSet set = bundled("gf180mcuD");
  diag::CollectingSink sink;
  struct Row {
    double t;
    double v;
  };
  for (const Row& row : {Row{27, 2.09}, Row{85, 2.09}, Row{100, 1.3271}, Row{110, 1.0}, Row{117.5, 0.8154},
                         Row{125, 0.67}}) {
    INFO(row.t);
    const rel::LimitResult r = set.lookup(wire("metal1", 1.0, rel::Metric::avg, rel::Direction::uni, row.t), sink);
    REQUIRE(r.limit_ma);
    CHECK(*r.limit_ma == Approx(row.v).margin(5e-5));
  }
  CHECK(sink.take().empty());
  CHECK(set.lookup(wire("metal1", 1.0, rel::Metric::avg, rel::Direction::uni, 130.0), sink).unchecked ==
        rel::Unchecked::above_table);
  CHECK(codes_of(sink.take()) == std::vector<std::string>{"REL-EMR-010"});
}

TEST_CASE("the default temperature is the file's basis", TEMPERATURE) {
  diag::NullSink sink;
  const rel::RuleSet set = bundled("gf180mcuD");
  REQUIRE(set.default_temperature() == 110.0);
  CHECK(*set.lookup(wire("metal1", 1.0), sink).limit_ma == Approx(1.0));
}

TEST_CASE("gf180mcuD top metal", GF) {
  diag::NullSink sink;
  const rel::LimitResult r = bundled("gf180mcuD").lookup(wire("metal5", 2.0, rel::Metric::avg, rel::Direction::uni, 110.0), sink);
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Approx(4.4));
  CHECK(r.rule_id == "EM_TOP11K_UNI");
}

TEST_CASE("gf180mcuD lower metal", GF) {
  diag::NullSink sink;
  const rel::LimitResult r =
      bundled("gf180mcuD").lookup(wire("metal4", 1.0, rel::Metric::peakdir, rel::Direction::bi, 125.0), sink);
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Approx(1.0));
}

TEST_CASE("REL-EMR-02: the top-metal row of each gf180mcu variant", GF AUTHORING) {
  struct Row {
    const char* pdk;
    const char* line;
  };
  for (const Row& row : {Row{"gf180mcuA", "EM_TOP30K_UNI wire metal3 avg/uni perWidth 16.52@85 8.01@110 5.37@125"},
                         Row{"gf180mcuB", "EM_TOP11K_UNI wire metal4 avg/uni perWidth 4.5@85 2.2@110 1.5@125"},
                         Row{"gf180mcuC", "EM_TOP9K_UNI wire metal5 avg/uni perWidth 3.77@85 1.8@110 1.21@125"},
                         Row{"gf180mcuD", "EM_TOP11K_UNI wire metal5 avg/uni perWidth 4.5@85 2.2@110 1.5@125"}}) {
    INFO(row.pdk);
    auto parsed = rel::parse_rule_file(*rel::bundled_rule_file(row.pdk), row.pdk);
    REQUIRE(parsed.ok());
    const auto lines = rel::show_lines(parsed.value());
    CHECK(std::find(lines.begin(), lines.end(), row.line) != lines.end());
    CHECK(parsed.value().basis.temperature_c == 110.0);
    CHECK(parsed.value().rules.front().note.find("Ea = 0.7 eV") != std::string::npos);
  }
}

TEST_CASE("Show rule", AUTHORING) {
  auto parsed = rel::parse_rule_file(*rel::bundled_rule_file("sg13g2"), "sg13g2");
  REQUIRE(parsed.ok());
  const auto lines = rel::show_lines(parsed.value());
  CHECK(std::find(lines.begin(), lines.end(), "JMAXM2 wire metal2 avg/any perWidth 2@105") != lines.end());
}

TEST_CASE("REL-EMR-01: the full emrules show output of the bundled sg13g2 file", AUTHORING IHP STORE) {
  auto parsed = rel::parse_rule_file(*rel::bundled_rule_file("sg13g2"), "sg13g2");
  REQUIRE(parsed.ok());
  CHECK(parsed.value().basis.lifetime_hours == 96360.0);
  CHECK(parsed.value().basis.failure_fraction == 0.0001);
  const std::vector<std::string> expected{
      "IMAXM1 wire metal1 avg/any absolute 0.36@105",
      "JMAXM1 wire metal1 avg/any perWidth 1@105",
      "IMAXM2 wire metal2 avg/any absolute 0.6@105",
      "JMAXM2 wire metal2 avg/any perWidth 2@105",
      "IMAXM3 wire metal3 avg/any absolute 0.6@105",
      "JMAXM3 wire metal3 avg/any perWidth 2@105",
      "IMAXM4 wire metal4 avg/any absolute 0.6@105",
      "JMAXM4 wire metal4 avg/any perWidth 2@105",
      "IMAXM5 wire metal5 avg/any absolute 0.6@105",
      "JMAXM5 wire metal5 avg/any perWidth 2@105",
      "JMAXM6 wire metal6 avg/any perWidth 15@105",
      "JMAXM7 wire metal7 avg/any perWidth 16@105",
      "JMAXCNT contact ndiffc,pdiffc,nsubdiffcont,psubdiffcont,polycont avg/any perCut 0.3@105",
      "JMAXVIA1 via via1 avg/any perCut 0.4@105",
      "JMAXVIA2 via via2 avg/any perCut 0.4@105",
      "JMAXVIA3 via via3 avg/any perCut 0.4@105",
      "JMAXVIA4 via via4 avg/any perCut 0.4@105",
      "JMAXTVIA1 via via5 avg/any perCut 1.4@105",
      "JMAXTVIA2 via via6 avg/any perCut 10@105"};
  CHECK(rel::show_lines(parsed.value()) == expected);
}

TEST_CASE("every bundled file is valid", STORE) {
  CHECK(rel::bundled_rule_pdks() == std::vector<std::string_view>{"gf180mcuA", "gf180mcuB", "gf180mcuC", "gf180mcuD",
                                                                  "sg13g2", "sky130A", "sky130B"});
  for (const std::string_view pdk : rel::bundled_rule_pdks()) {
    INFO(pdk);
    auto parsed = rel::parse_rule_file(*rel::bundled_rule_file(pdk), pdk);
    REQUIRE(parsed.ok());
    CHECK(parsed.value().pdk == pdk);
  }
  CHECK_FALSE(rel::bundled_rule_file("nosuch").has_value());
}

TEST_CASE("Resistor-terminal metal uses the parent's limit", TERMINAL) {
  diag::NullSink sink;
  const rel::LimitResult r = bundled("sg13g2").lookup(wire("rmetal2", 1.0, rel::Metric::avg, rel::Direction::uni, 105.0), sink);
  REQUIRE(r.limit_ma);
  CHECK(*r.limit_ma == Approx(2.0));
  CHECK(r.rule_id == "JMAXM2");
  CHECK(1.5 / *r.limit_ma == Approx(0.75));  // the item's ratio (status by EM, round 2)
}

TEST_CASE("a fill type gets no parent limit", TERMINAL) {
  diag::NullSink sink;
  CHECK(bundled("sg13g2").lookup(wire("m2fill", 1.0), sink).unchecked == rel::Unchecked::no_rule);
}

TEST_CASE("aliases resolve to their canonical types", VALIDATION) {
  auto parsed = rel::parse_rule_file(file_with(wire_rule("ALL", R"("allm2")", "")), "t.json");
  REQUIRE(parsed.ok());
  diag::CollectingSink sink;
  auto set = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  REQUIRE(set.ok());
  CHECK(sink.take().empty());
  CHECK(set.value().lookup(wire("metal2", 1.0), sink).rule_id == "ALL");
  CHECK(set.value().lookup(wire("rmetal2", 1.0), sink).rule_id == "ALL");
  CHECK(set.value().lookup(wire("metal1", 1.0), sink).unchecked == rel::Unchecked::no_rule);
}

TEST_CASE("a width at or below widthAdjust is unchecked with REL-EMR-011", LOOKUP) {
  const std::string rule = R"({"id": "ADJ", "types": ["metal1"], "kind": "wire", "metric": "avg", "direction": "any", "widthAdjust": 0.5, "limit": {"type": "perWidth", "values": [{"tC": 105, "value": 1}]}})";
  auto parsed = rel::parse_rule_file(file_with(rule), "t.json");
  REQUIRE(parsed.ok());
  diag::CollectingSink sink;
  auto set = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  REQUIRE(set.ok());
  CHECK(set.value().lookup(wire("metal1", 0.5), sink).unchecked == rel::Unchecked::width_adjust);
  CHECK(codes_of(sink.take()) == std::vector<std::string>{"REL-EMR-011"});
  CHECK(*set.value().lookup(wire("metal1", 1.5), sink).limit_ma == Approx(1.0));
}

TEST_CASE("perArea limits scale with width and thickness", LOOKUP) {
  const std::string rule = R"({"id": "AREA", "types": ["metal1"], "kind": "wire", "metric": "rms", "direction": "any", "thickness": 0.5, "limit": {"type": "perArea", "values": [{"tC": 105, "value": 4}]}})";
  auto parsed = rel::parse_rule_file(file_with(rule), "t.json");
  REQUIRE(parsed.ok());
  diag::NullSink sink;
  auto set = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  REQUIRE(set.ok());
  CHECK(*set.value().lookup(wire("metal1", 2.0, rel::Metric::rms), sink).limit_ma == Approx(4.0));
}
