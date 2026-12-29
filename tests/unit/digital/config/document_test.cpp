// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ConfigDocument edits and the variable catalogue (openspec/changes/
// m10-digital-flow tasks.md 8.2; Q-DIGITAL-8, -20, -59, -60, -62, -63):
// value spans, inserted keys, JSON normalization with untouched value text,
// YAML comments, type checks and unknown-key warnings.
//
// Owner: CONFIG.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

#include "digital_fixture.hpp"
#include "hefesto/digital/config/catalogue.hpp"
#include "hefesto/digital/config/config.hpp"

namespace cfg = hefesto::digital::config;
using hefesto::digital::test::read_file;

#define EDITOR "[cap:digital-flow-run][req:Configuration editor]"

namespace {

cfg::ConfigDocument parsed(std::string_view text, cfg::ConfigFormat format) {
  auto doc = cfg::ConfigDocument::parse(text, format);
  if (!doc) {
    FAIL(doc.error().code + ": " + doc.error().text);
  }
  return std::move(doc).value();
}

void require_ok(const hefesto::diag::Status& status) {
  if (!status) {
    FAIL(status.error().code + ": " + status.error().text);
  }
}

// `text` with its first `from` replaced by `to`.
std::string replaced(std::string text, std::string_view from, std::string_view to) {
  const auto at = text.find(from);
  REQUIRE(at != std::string::npos);
  return text.replace(at, from.size(), to);
}

}  // namespace

TEST_CASE("Editing one key keeps an expression", EDITOR) {
  const std::string yaml =
      "# Basics\nDESIGN_NAME: spm\nFP_CORE_UTIL: 45 # percent\nPNR_SDC_FILE: dir::src/impl.sdc\n\n"
      "pdk::sky130*:\n  FP_CORE_UTIL: 45\n  CLOCK_PERIOD: 10.0\n";
  auto doc = parsed(yaml, cfg::ConfigFormat::yaml);
  require_ok(doc.set({"FP_CORE_UTIL"}, cfg::ConfigNode::number("40")));
  CHECK(doc.to_text() == replaced(yaml, "FP_CORE_UTIL: 45 #", "FP_CORE_UTIL: 40 #"));
}

// Stands for golden DF-RUN-03 (its replay belongs to the RUN workstream):
// the byte difference is limited to the edited value.
TEST_CASE("editing FP_CORE_UTIL in the spm example changes only that value", EDITOR) {
  const std::string yaml = read_file(hefesto::digital::test::data("config/librelane-3.0.17/spm.config.yaml"));
  auto doc = parsed(yaml, cfg::ConfigFormat::yaml);
  require_ok(doc.set({"pdk::sky130*", "FP_CORE_UTIL"}, cfg::ConfigNode::number("40")));
  CHECK(doc.to_text() == replaced(yaml, "  FP_CORE_UTIL: 45", "  FP_CORE_UTIL: 40"));
}

TEST_CASE("inserted keys go at the end of their mapping; YAML comments stay", EDITOR) {
  const std::string yaml = "# head\nA: 1 # one\npdk::x:\n  B: 2\n# tail comment\n";
  auto doc = parsed(yaml, cfg::ConfigFormat::yaml);
  require_ok(doc.set({"C"}, cfg::ConfigNode::string("dir::c.v")));
  require_ok(doc.set({"pdk::x", "D"}, cfg::ConfigNode::list({cfg::ConfigNode::string("a"),
                                                             cfg::ConfigNode::string("b c")})));
  CHECK(doc.to_text() == "# head\nA: 1 # one\npdk::x:\n  B: 2\n  D: [a, b c]\nC: dir::c.v\n# tail comment\n");
  // A value that would read back as another type is quoted (Q-DIGITAL-62).
  require_ok(doc.set({"A"}, cfg::ConfigNode::string("yes")));
  CHECK(doc.get({"A"})->kind == cfg::NodeKind::string);
  CHECK(doc.to_text().find("A: \"yes\" # one\n") != std::string::npos);
  // An empty document takes its first key.
  auto empty = parsed("# nothing yet\n", cfg::ConfigFormat::yaml);
  require_ok(empty.set({"DESIGN_NAME"}, cfg::ConfigNode::string("top")));
  CHECK(empty.to_text() == "# nothing yet\nDESIGN_NAME: top\n");
}

TEST_CASE("YAML collections are written in block style within the subset", EDITOR) {
  auto doc = parsed("A: 1\nB:\n  - x\n  - y\nC: {p: 1}\n", cfg::ConfigFormat::yaml);
  cfg::ConfigNode entry = cfg::ConfigNode::mapping();
  entry.set_member("lef", cfg::ConfigNode::list({cfg::ConfigNode::string("dir::m.lef")}));
  cfg::ConfigNode macros = cfg::ConfigNode::mapping();
  macros.set_member("m", entry);
  require_ok(doc.set({"MACROS"}, macros));
  require_ok(doc.set({"B"}, cfg::ConfigNode::number("2")));  // a block list replaced by a scalar
  // A flow mapping that receives a collection is rewritten in block style (Q-DIGITAL-63).
  require_ok(doc.set({"C", "q"}, cfg::ConfigNode::list({cfg::ConfigNode::list()})));
  CHECK(doc.to_text() == "A: 1\nB: 2\nC:\n  p: 1\n  q:\n    - []\nMACROS:\n  m:\n    lef: [dir::m.lef]\n");
  CHECK_FALSE(cfg::ConfigDocument::parse(doc.to_text(), cfg::ConfigFormat::yaml).value().read_only());
  // A scalar member of a flow mapping is replaced in place.
  auto flow = parsed("C: {p: 1, q: 2} # keep\n", cfg::ConfigFormat::yaml);
  require_ok(flow.set({"C", "q"}, cfg::ConfigNode::string("a,b")));
  CHECK(flow.to_text() == "C: {p: 1, q: \"a,b\"} # keep\n");
}

// Regression (fuzz-nightly, fuzz_flow_config): a flow mapping rewritten in
// block style copied its plain keys as written, so a key that is plain only in
// flow style (`-k` after a comma) changed meaning at a line start. (The fuzz
// input used `#k`, which PyYAML reads as a comment; that now opens read-only.)
TEST_CASE("a flow mapping rewritten in block style keeps keys that need quotes", EDITOR) {
  auto doc = parsed("C: {a: 1,-k, b c: 2}\n", cfg::ConfigFormat::yaml);
  REQUIRE(doc.get({"C"})->items.size() == 3);
  require_ok(doc.set({"C", "a"}, cfg::ConfigNode::list({cfg::ConfigNode::string("x")})));
  CHECK(doc.to_text() == "C:\n  a: [x]\n  \"-k\": \n  b c: 2\n");
  const auto again = parsed(doc.to_text(), cfg::ConfigFormat::yaml);
  REQUIRE(again.get({"C"})->items.size() == 3);
  CHECK(again.get({"C", "-k"}) != nullptr);
  CHECK(again.get({"C", "b c"})->text == "2");
  // The fuzz input's shape: a key with control and non-ASCII bytes.
  auto fuzz = parsed(std::string{"{a>; 0,-\x1d \x82\xf5\x87\xd3\xdf\x86\xa2}\n"}, cfg::ConfigFormat::yaml);
  require_ok(fuzz.set({"a>; 0"}, cfg::ConfigNode::list({cfg::ConfigNode::string("x")})));
  const auto read_back = cfg::ConfigDocument::parse(fuzz.to_text(), cfg::ConfigFormat::yaml);
  REQUIRE(read_back.ok());
  REQUIRE_FALSE(read_back.value().read_only());
  CHECK(read_back.value().root()->items.size() == 2);
}

TEST_CASE("JSON is written with four spaces and untouched value text kept", EDITOR) {
  const std::string json = "{\"A\":1.50,\"B\" : [ \"dir::x.v\" ],\"C\":\"\\u00e9\",\"D\":{}}";
  auto doc = parsed(json, cfg::ConfigFormat::json);
  CHECK(doc.to_text() ==
        "{\n    \"A\": 1.50,\n    \"B\": [\n        \"dir::x.v\"\n    ],\n    \"C\": \"\\u00e9\",\n    \"D\": {}\n}\n");
  require_ok(doc.set({"A"}, cfg::ConfigNode::number("2")));
  require_ok(doc.set({"D", "E"}, cfg::ConfigNode::boolean(true)));
  require_ok(doc.set({"F"}, cfg::ConfigNode::string("q\"uote")));
  CHECK(doc.to_text() == "{\n    \"A\": 2,\n    \"B\": [\n        \"dir::x.v\"\n    ],\n    \"C\": \"\\u00e9\",\n"
                         "    \"D\": {\n        \"E\": true\n    },\n    \"F\": \"q\\\"uote\"\n}\n");
}

TEST_CASE("a repeated key: reads and edits act on its last occurrence", EDITOR) {
  const std::string yaml = "A: 1\nB: 2\nA: 3\n";
  auto doc = parsed(yaml, cfg::ConfigFormat::yaml);
  CHECK(doc.get({"A"})->text == "3");  // as LibreLane reads it (Q-DIGITAL-62)
  require_ok(doc.set({"A"}, cfg::ConfigNode::number("4")));
  CHECK(doc.to_text() == "A: 1\nB: 2\nA: 4\n");
  auto json = parsed("{\"A\": 1, \"A\": 2}", cfg::ConfigFormat::json);
  CHECK(json.get({"A"})->text == "2");
}

TEST_CASE("a repeated key of a flow mapping rewritten in block style keeps its last occurrence", EDITOR) {
  // fuzz-nightly 47636886301 (fuzz_flow_config): the rewrite set the first occurrence while reads see the last.
  auto doc = parsed("{A, B, A}\n", cfg::ConfigFormat::yaml);
  require_ok(doc.set({"A"}, cfg::ConfigNode::list({cfg::ConfigNode::string("x")})));
  const cfg::ConfigNode* a = doc.get({"A"});
  REQUIRE(a != nullptr);
  CHECK(a->kind == cfg::NodeKind::list);
  auto again = cfg::ConfigDocument::parse(doc.to_text(), cfg::ConfigFormat::yaml);
  REQUIRE(again.ok());
  CHECK(again.value().get({"A"})->kind == cfg::NodeKind::list);
  CHECK(again.value().root()->items.front().kind == cfg::NodeKind::null);
}

namespace {

// `doc` with `path` set to `value`: the written text reads back editable with
// `path` holding a value of the same kind.
std::string set_and_reread(std::string_view yaml, const cfg::ConfigPath& path, const cfg::ConfigNode& value) {
  auto doc = parsed(yaml, cfg::ConfigFormat::yaml);
  require_ok(doc.set(path, value));
  const auto again = cfg::ConfigDocument::parse(doc.to_text(), cfg::ConfigFormat::yaml);
  REQUIRE(again.ok());
  REQUIRE_FALSE(again.value().read_only());
  const cfg::ConfigNode* edited = again.value().get(path);
  REQUIRE(edited != nullptr);
  CHECK(edited->kind == value.kind);
  return doc.to_text();
}

}  // namespace

// Regression (CI fuzz job on PR #196, fuzz_flow_config, input
// `Af0KICB7ICAgIH0K`): an indented flow mapping at the top level rewritten in
// block style kept its indentation before the first entry only, so a nested
// value landed at that entry's column and the new key read back as null.
TEST_CASE("an indented top-level flow mapping is rewritten in block style at column 0", EDITOR) {
  cfg::ConfigNode map = cfg::ConfigNode::mapping();
  map.set_member("k: v", cfg::ConfigNode::list({cfg::ConfigNode::number("1")}));
  CHECK(set_and_reread("  {    }\n", {"NEW_KEY"}, map) == "NEW_KEY:\n  \"k: v\": [1]\n");
  const cfg::ConfigNode list = cfg::ConfigNode::list({cfg::ConfigNode::string("x")});
  CHECK(set_and_reread("# head\n    {a: 1, b: x} # c\n", {"N"}, list) == "# head\na: 1\nb: x\nN: [x] # c\n");
  CHECK(set_and_reread("  {a: 1}", {"a"}, map) == "a:\n  \"k: v\": [1]");
  // Nested flow mappings already took their key's column.
  CHECK(set_and_reread("  A: {p: 1}\n  B: 2\n", {"A", "q"}, map) ==
        "  A:\n    p: 1\n    q:\n      \"k: v\": [1]\n  B: 2\n");
  CHECK(set_and_reread("A:\n  B: {p: 1}\n", {"A", "B", "q"}, list) == "A:\n  B:\n    p: 1\n    q: [x]\n");
}

TEST_CASE("tabs separate the entries of a flow mapping as spaces do", EDITOR) {
  const auto doc = parsed("{\ta: 1,\tb: 2\t}\n", cfg::ConfigFormat::yaml);
  REQUIRE(doc.get({"a"}) != nullptr);
  CHECK(doc.get({"a"})->text == "1");
  REQUIRE(doc.get({"b"}) != nullptr);
  CHECK(doc.get({"b"})->text == "2");
  CHECK(doc.get({"\ta"}) == nullptr);
}

// Regression (fuzz-nightly 51490771583, fuzz_flow_config): the flow reader
// took `\t' #x` after `{` for a plain key while the comment scan took the
// quote for an (unterminated) quoted scalar and so never saw ` #x` as a
// comment. The value `#x` read as text; rewritten in block style it became a
// comment and the member's value was lost.
TEST_CASE("regression: a quote after a tab in a flow mapping opens a quoted scalar", EDITOR) {
  const auto doc = cfg::ConfigDocument::parse("{\t' #x, k  : #x, m}\n", cfg::ConfigFormat::yaml);
  REQUIRE(doc.ok());
  CHECK(doc.value().read_only());  // a quoted scalar that does not close on its line
  const auto spaced = cfg::ConfigDocument::parse("{ ' #x, k  : #x, m}\n", cfg::ConfigFormat::yaml);
  REQUIRE(spaced.ok());
  CHECK(spaced.value().read_only());
}

TEST_CASE("edits under a missing key or a non-dictionary are refused", EDITOR) {
  auto doc = parsed("A: 1\n", cfg::ConfigFormat::yaml);
  CHECK(doc.set({"X", "Y"}, cfg::ConfigNode::number("1")).error().code == "DIGITAL-CONFIG-057");
  CHECK(doc.set({"A", "Y"}, cfg::ConfigNode::number("1")).error().code == "DIGITAL-CONFIG-003");
  CHECK(doc.set({}, cfg::ConfigNode::number("1")).error().code == "DIGITAL-CONFIG-003");
  CHECK(doc.to_text() == "A: 1\n");
}

TEST_CASE("the bundled catalogue gives variable types", EDITOR) {
  const cfg::VariableCatalogue* catalogue = cfg::load_catalogue("3.0.17");
  REQUIRE(catalogue != nullptr);
  CHECK(catalogue->flow() == "Classic");
  const cfg::VariableInfo* period = catalogue->find("CLOCK_PERIOD");
  REQUIRE(period != nullptr);
  CHECK(period->type == "Decimal");
  CHECK(period->units == "ns");
  CHECK(catalogue->find("FILL_CELL") == catalogue->find("FILL_CELLS"));  // a deprecated name
  CHECK_FALSE(catalogue->flow_variables().empty());
  CHECK(cfg::load_catalogue("9.9.9") == nullptr);  // untested: no types, no warnings
  CHECK(cfg::load_catalogue("3.0.17", "NoSuchFlow") == nullptr);
  CHECK(cfg::bundled_digital_asset("librelane-3.0.17-steps.json").has_value());
}

TEST_CASE("Wrong type", EDITOR) {
  const std::string yaml = "CLOCK_PERIOD: 10\n";
  auto doc = parsed(yaml, cfg::ConfigFormat::yaml);
  const cfg::VariableCatalogue* catalogue = cfg::load_catalogue("3.0.17");
  auto word = cfg::value_from_word("fast", catalogue->find("CLOCK_PERIOD"));
  REQUIRE(word.ok());
  auto refused = cfg::set_variable(doc, {"CLOCK_PERIOD"}, word.value(), catalogue);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-CONFIG-003");
  CHECK(refused.error().text.find("is not a number") != std::string::npos);
  CHECK(doc.to_text() == yaml);  // nothing saved
  auto accepted = cfg::set_variable(doc, {"CLOCK_PERIOD"}, cfg::ConfigNode::number("12.5"), catalogue);
  REQUIRE(accepted.ok());
  CHECK(accepted.value().empty());
  CHECK(doc.to_text() == "CLOCK_PERIOD: 12.5\n");
}

TEST_CASE("type checks follow LibreLane's types", EDITOR) {
  const cfg::VariableCatalogue* catalogue = cfg::load_catalogue("3.0.17");
  REQUIRE(catalogue != nullptr);
  const auto fits = [&](std::string_view name, const cfg::ConfigNode& value) {
    const cfg::VariableInfo* info = catalogue->find(name);
    REQUIRE(info != nullptr);
    return cfg::check_value(*info, value).ok();
  };
  using N = cfg::ConfigNode;
  CHECK(fits("VERILOG_FILES", N::string("dir::src/*.v")));  // one string for a list
  CHECK(fits("VERILOG_FILES", N::list({N::string("a.v")})));
  CHECK_FALSE(fits("VERILOG_FILES", N::mapping()));
  CHECK(fits("PDN_SKIPTRIM", N::boolean(true)));
  CHECK_FALSE(fits("PDN_SKIPTRIM", N::string("maybe")));
  CHECK(fits("FP_SIZING", N::string("absolute")));
  CHECK_FALSE(fits("FP_SIZING", N::string("huge")));
  CHECK(fits("DIE_AREA", N::list({N::number("0"), N::number("0"), N::number("600"), N::number("600")})));
  CHECK_FALSE(fits("DIE_AREA", N::list({N::number("0")})));
  CHECK(fits("CLOCK_PERIOD", N::string("expr::$X * 2")));  // never evaluated, never checked
  CHECK_FALSE(fits("CLOCK_PERIOD", N::null_value()));
  CHECK(fits("MACROS", N::null_value()));  // optional
  // The words of a script.
  auto list = cfg::value_from_word("a.v {b c.v}", catalogue->find("VERILOG_FILES"));
  REQUIRE(list.ok());
  CHECK(list.value().items.size() == 2);
  CHECK(list.value().items[1].text == "b c.v");
  CHECK(cfg::value_from_word("on", catalogue->find("PDN_SKIPTRIM")).value().kind == cfg::NodeKind::boolean);
  CHECK(cfg::value_from_word("7", nullptr).value().kind == cfg::NodeKind::number);
  CHECK(cfg::value_from_word("seven", nullptr).value().kind == cfg::NodeKind::string);
}

TEST_CASE("unknown keys warn only with a catalogue", EDITOR) {
  auto doc = parsed("DESIGN_NAME: x\nNOT_A_VARIABLE: 1\nmeta:\n  version: 2\npdk::sky130*:\n  ALSO_UNKNOWN: 2\n",
                    cfg::ConfigFormat::yaml);
  const cfg::VariableCatalogue* catalogue = cfg::load_catalogue("3.0.17");
  const auto found = cfg::validate(doc, catalogue);
  REQUIRE(found.size() == 2);
  CHECK(found[0].code == "DIGITAL-CONFIG-004");
  CHECK(found[0].severity == hefesto::diag::Severity::warning);
  CHECK(found[1].text.find("ALSO_UNKNOWN") != std::string::npos);
  CHECK(cfg::validate(doc, cfg::load_catalogue("9.9.9")).empty());
  auto warned = cfg::set_variable(doc, {"OTHER"}, cfg::ConfigNode::number("1"), catalogue);
  REQUIRE(warned.ok());
  REQUIRE(warned.value().size() == 1);
  CHECK(warned.value().front().code == "DIGITAL-CONFIG-004");
  CHECK(doc.get({"OTHER"}) != nullptr);
  auto untested = cfg::set_variable(doc, {"OTHER2"}, cfg::ConfigNode::number("1"), nullptr);
  REQUIRE(untested.ok());
  CHECK(untested.value().empty());
}

TEST_CASE("the example configurations validate against their catalogue", EDITOR) {
  const cfg::VariableCatalogue* catalogue = cfg::load_catalogue("3.0.17");
  for (const auto& [name, format] : {std::pair{std::string_view{"spm.config.yaml"}, cfg::ConfigFormat::yaml},
                                     std::pair{std::string_view{"wrapper.config.json"}, cfg::ConfigFormat::json},
                                     std::pair{std::string_view{"wrapper.config-tut.json"}, cfg::ConfigFormat::json}}) {
    INFO(name);
    const auto doc = parsed(read_file(hefesto::digital::test::data("config/librelane-3.0.17/" + std::string{name})), format);
    for (const auto& d : cfg::validate(doc, catalogue)) {
      FAIL_CHECK(d.code + ": " + d.text);
    }
  }
}

// Regression: a number with an exponent but no dot or exponent sign (`1e-3`,
// `2E5`) was written as typed, and PyYAML (Q-DIGITAL-62) reads it as a string.
TEST_CASE("numbers are written to YAML in the form PyYAML reads as a number", EDITOR) {
  auto doc = parsed("FP_CORE_UTIL: 45\nPL_TARGET_DENSITY_PCT: 50\nA: 1\nB: 1\n", cfg::ConfigFormat::yaml);
  require_ok(doc.set({"FP_CORE_UTIL"}, cfg::ConfigNode::number("1e-3")));
  require_ok(doc.set({"PL_TARGET_DENSITY_PCT"}, cfg::ConfigNode::number("2E5")));
  require_ok(doc.set({"A"}, cfg::ConfigNode::number("1.5e3")));
  require_ok(doc.set({"B"}, cfg::ConfigNode::number("-7")));
  require_ok(doc.set({"C"}, cfg::ConfigNode::list({cfg::ConfigNode::number("3e2")})));
  CHECK(doc.to_text() ==
        "FP_CORE_UTIL: 1.0e-3\nPL_TARGET_DENSITY_PCT: 2.0E+5\nA: 1.5e+3\nB: -7\nC: [3.0e+2]\n");
  const auto reread = cfg::ConfigDocument::parse(doc.to_text(), cfg::ConfigFormat::yaml);
  REQUIRE(reread.ok());
  for (const char* key : {"FP_CORE_UTIL", "PL_TARGET_DENSITY_PCT", "A", "B"}) {
    INFO(key);
    CHECK(reread.value().get({key})->kind == cfg::NodeKind::number);
  }
  CHECK(reread.value().get({"C"})->items.at(0).kind == cfg::NodeKind::number);
  // JSON keeps the JSON spelling.
  auto json = parsed("{\"FP_CORE_UTIL\": 45}", cfg::ConfigFormat::json);
  require_ok(json.set({"FP_CORE_UTIL"}, cfg::ConfigNode::number("1e-3")));
  CHECK(json.to_text().find("1e-3") != std::string::npos);
}
