// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The span-keeping JSON and YAML readers of the configuration editor
// (openspec/changes/m10-digital-flow tasks.md 8.1; Q-DIGITAL-28, -18, -62):
// round-trip byte equality on the LibreLane example configurations, the
// read-only constructs, malformed input and the limits.
//
// Owner: CONFIG.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

#include "digital_fixture.hpp"
#include "hefesto/digital/block/import/macros.hpp"
#include "hefesto/digital/config/config.hpp"

namespace cfg = hefesto::digital::config;
using hefesto::digital::test::read_file;

#define EDITOR "[cap:digital-flow-run][req:Configuration editor]"
#define LIMITS "[cap:digital-flow-run][req:Flow input limits]"
#define IMPORT "[cap:digital-flow-block-import][req:Import sources]"

namespace {

cfg::ConfigDocument parsed(std::string_view text, cfg::ConfigFormat format, const cfg::ConfigLimits& limits = {}) {
  auto doc = cfg::ConfigDocument::parse(text, format, limits);
  if (!doc) {
    FAIL(doc.error().code + ": " + doc.error().text);
  }
  return std::move(doc).value();
}

std::string fixture(std::string_view name) {
  return read_file(hefesto::digital::test::data("config/librelane-3.0.17/" + std::string{name}));
}

}  // namespace

TEST_CASE("the example configurations round-trip byte for byte", EDITOR) {
  const std::string yaml = fixture("spm.config.yaml");
  const auto spm = parsed(yaml, cfg::ConfigFormat::yaml);
  CHECK_FALSE(spm.read_only());
  CHECK(spm.to_text() == yaml);
  for (const std::string_view name : {"wrapper.config.json", "wrapper.config-tut.json"}) {
    INFO(name);
    std::string json = fixture(name);
    const auto doc = parsed(json, cfg::ConfigFormat::json);
    while (json.ends_with("\n\n")) {
      json.pop_back();  // config-tut.json ends with two LFs; Q-DIGITAL-8 writes one
    }
    CHECK(doc.to_text() == json);
  }
}

TEST_CASE("the YAML reader resolves values and keeps their spans", EDITOR) {
  const std::string yaml = fixture("spm.config.yaml");
  const auto spm = parsed(yaml, cfg::ConfigFormat::yaml);
  const cfg::ConfigNode* files = spm.get({"VERILOG_FILES"});
  REQUIRE(files != nullptr);
  CHECK(files->kind == cfg::NodeKind::string);
  CHECK(files->text == "dir::src/*.v");
  CHECK(spm.source(*files) == "dir::src/*.v");
  const cfg::ConfigNode* period = spm.get({"pdk::sky130*", "scl::sky130_fd_sc_hs", "CLOCK_PERIOD"});
  REQUIRE(period != nullptr);
  CHECK(period->kind == cfg::NodeKind::number);
  CHECK(period->text == "8");
  CHECK(spm.get({"PDN_SKIPTRIM"})->kind == cfg::NodeKind::boolean);
  CHECK(spm.get({"pdk::gf180mcu*", "PL_TARGET_DENSITY"})->text == "0.5");
  // The JSON reader keeps the number spelling and the list items.
  const auto wrapper = parsed(fixture("wrapper.config.json"), cfg::ConfigFormat::json);
  const cfg::ConfigNode* area = wrapper.get({"DIE_AREA"});
  REQUIRE(area != nullptr);
  REQUIRE(area->items.size() == 4);
  CHECK(area->items[3].text == "600");
}

TEST_CASE("the YAML subset: sequences, compact items, flow collections, quotes", EDITOR) {
  const std::string text =
      "A:\n- x\n- 'it''s'\nB:\n  - k: 1\n    l: [a, \"b c\"]\n  - - n\nC: {p: 1, q: \"two\"}\n"
      "D: \"tab\\tand \\u00e9\"\nE: ~\nF: yes\nG: 1e3\nH:\n";
  const auto doc = parsed(text, cfg::ConfigFormat::yaml);
  REQUIRE_FALSE(doc.read_only());
  CHECK(doc.to_text() == text);
  CHECK(doc.get({"A"})->items.size() == 2);
  CHECK(doc.get({"A"})->items[1].text == "it's");
  const cfg::ConfigNode* b = doc.get({"B"});
  REQUIRE(b->items.size() == 2);
  CHECK(b->items[0].member("l")->items[1].text == "b c");
  CHECK(b->items[1].kind == cfg::NodeKind::list);
  CHECK(doc.get({"C", "q"})->text == "two");
  CHECK(doc.get({"D"})->text == "tab\tand \xC3\xA9");
  CHECK(doc.get({"E"})->kind == cfg::NodeKind::null);
  CHECK(doc.get({"F"})->kind == cfg::NodeKind::boolean);  // PyYAML (YAML 1.1) resolution, Q-DIGITAL-62
  CHECK(doc.get({"G"})->kind == cfg::NodeKind::string);   // PyYAML needs a signed exponent
  CHECK(doc.get({"H"})->kind == cfg::NodeKind::null);
}

// Regression: PyYAML's resolver (Q-DIGITAL-62) takes ".5" but not "-.5" or
// "." as a float, and sexagesimal "1:30" and "0:30.5" as numbers.
TEST_CASE("plain scalars resolve as PyYAML resolves them", EDITOR) {
  const auto doc = parsed("A: .5\nB: -.5\nC: .\nD: 1:30\nE: 0:30.5\nF: 1:60\nG: 1:30e+1\nH: 1_000.0\nI: .e+5\n",
                          cfg::ConfigFormat::yaml);
  const std::pair<std::string_view, cfg::NodeKind> expected[] = {
      {"A", cfg::NodeKind::number}, {"B", cfg::NodeKind::string}, {"C", cfg::NodeKind::string},
      {"D", cfg::NodeKind::number}, {"E", cfg::NodeKind::number}, {"F", cfg::NodeKind::string},
      {"G", cfg::NodeKind::string}, {"H", cfg::NodeKind::number}, {"I", cfg::NodeKind::string},
  };
  for (const auto& [key, kind] : expected) {
    INFO(key);
    REQUIRE(doc.get({std::string{key}}) != nullptr);
    CHECK(doc.get({std::string{key}})->kind == kind);
  }
}

TEST_CASE("a quote inside a plain scalar does not hide a comment", EDITOR) {
  // CI run 47662449809 (fuzz_flow_config): the `"` after the `[` of the plain key `A["` was read as an
  // opening quote, so the comment became part of the value.
  const auto doc = parsed("A[\": #c, [x: \"y\" #d\nB: [\"#\", 'e'] # f\n", cfg::ConfigFormat::yaml);
  const cfg::ConfigNode* a = doc.get({"A[\""});
  REQUIRE(a != nullptr);
  CHECK(a->kind == cfg::NodeKind::null);
  const cfg::ConfigNode* b = doc.get({"B"});
  REQUIRE(b != nullptr);
  REQUIRE(b->items.size() == 2);
  CHECK(b->items[0].text == "#");
  CHECK(b->items[1].text == "e");
  // A bracket after a blank inside a plain key opens no flow collection either.
  const auto key = parsed("x [\"Z: #c, \"\nC: a - \"b # d\"\n", cfg::ConfigFormat::yaml);
  REQUIRE(key.get({"x [\"Z"}) != nullptr);
  CHECK(key.get({"x [\"Z"})->kind == cfg::NodeKind::null);
  REQUIRE(key.get({"C"}) != nullptr);
  CHECK(key.get({"C"})->text == "a - \"b");
  // `:` before a tab separates nothing in the subset, so the quote after it is plain text too.
  const auto tab = parsed("k :\t\"Z: #c, \"\n", cfg::ConfigFormat::yaml);
  REQUIRE(tab.get({"k :\t\"Z"}) != nullptr);
  CHECK(tab.get({"k :\t\"Z"})->kind == cfg::NodeKind::null);
}

TEST_CASE("a '#' where a flow node starts opens a comment", EDITOR) {
  // fuzz-nightly 47680147927 (fuzz_flow_config): in `{"b" :#c}` the `#` after the value indicator was read
  // as the start of a plain value, so a block-style rewrite of the mapping turned it into a comment. PyYAML
  // skips a comment wherever a token starts, so the comment takes the closing bracket with it.
  for (const std::string_view text : {std::string_view{"{\"b\" :#c}\n"}, std::string_view{"A: [x,#y]\n"},
                                      std::string_view{"A: {#k: v}\n"}}) {
    INFO(text);
    const auto doc = parsed(text, cfg::ConfigFormat::yaml);
    REQUIRE(doc.read_only());
    CHECK(doc.read_only_reason()->text.find("a multi-line flow collection") != std::string::npos);
    CHECK(doc.to_text() == text);
  }
  // Inside a plain scalar a `#` stays text.
  const auto plain = parsed("A: [x, a#b]\nB: c#d\n", cfg::ConfigFormat::yaml);
  REQUIRE(plain.get({"A"}) != nullptr);
  REQUIRE(plain.get({"A"})->items.size() == 2);
  CHECK(plain.get({"A"})->items[1].text == "a#b");
  CHECK(plain.get({"B"})->text == "c#d");
}

TEST_CASE("a plain scalar in a flow mapping ends before trailing tabs", EDITOR) {
  // fuzz-nightly 47662232969 (fuzz_flow_config): the flow value kept its trailing tab, so its text changed
  // when the mapping was rewritten in block style.
  auto doc = parsed("{a: b\t, c}\n", cfg::ConfigFormat::yaml);
  REQUIRE(doc.get({"a"}) != nullptr);
  CHECK(doc.get({"a"})->text == "b");
  CHECK(doc.source(*doc.get({"a"})) == "b");
}

TEST_CASE("a carriage return inside a YAML line opens the file read-only", EDITOR) {
  // fuzz_flow_config (seed regression-yaml-cr-flow-comment.raw): in `\r{a: b\t,#c` the comment scan skipped
  // the leading CR as a blank and took `{` as a flow mapping, so `,#` opened a comment, while the key reader
  // took `\r{a` as a plain key with the value `b\t,`. Setting that value to a plain string moved the `#`
  // after a non-blank, and the comment became part of the value. YAML takes a lone CR as a line break.
  for (const std::string_view text : {std::string_view{"\r{a: b\t,#c\n"}, std::string_view{"A: 1\rB: 2\n"},
                                      std::string_view{"A: x\r#c\n"}, std::string_view{"# c\rA: 1\n"}}) {
    INFO(text);
    const auto doc = parsed(text, cfg::ConfigFormat::yaml);
    REQUIRE(doc.read_only());
    CHECK(doc.read_only_reason()->code == "DIGITAL-CONFIG-028");
    CHECK(doc.read_only_reason()->text.find("a carriage return inside a line") != std::string::npos);
    CHECK(doc.to_text() == text);
  }
  // CRLF line ends, and a CR as the last byte, stay editable.
  for (const std::string_view text : {std::string_view{"A: 1\r\nB: x # c\r\n"}, std::string_view{"A: 1\r"}}) {
    INFO(text);
    auto doc = parsed(text, cfg::ConfigFormat::yaml);
    REQUIRE_FALSE(doc.read_only());
    CHECK(doc.get({"A"})->text == "1");
    REQUIRE(doc.set({"A"}, cfg::ConfigNode::string("dir::src/a b,[c].v")).ok());
    CHECK(doc.get({"A"})->text == "dir::src/a b,[c].v");
  }
}

TEST_CASE("YAML constructs outside the subset open read-only with DIGITAL-CONFIG-028", EDITOR) {
  const std::pair<std::string_view, std::string_view> cases[] = {
      {"A: 1\nB: &x 2\n", "line 2: an anchor"},
      {"A: 1\nB: *x\n", "line 2: an alias"},
      {"A: !!str 1\n", "line 1: a tag"},
      {"A: |\n  text\n", "line 1: a block (multi-line) scalar"},
      {"A: one\n  two\n", "line 2: a multi-line scalar"},
      {"A:\n  just text\n", "line 2: a multi-line scalar"},
      {"A: \"open\n  close\"\n", "line 1: a multi-line quoted scalar"},
      {"A: 1\n---\nB: 2\n", "line 2: several documents"},
      {"%YAML 1.1\nA: 1\n", "line 1: a directive"},
      {"A: [[1, 2]]\n", "line 1: a nested flow collection"},
      {"A: [1,\n  2]\n", "line 1: a multi-line flow collection"},
      {"? A\n: 1\n", "line 1: a complex key"},
  };
  for (const auto& [text, reason] : cases) {
    INFO(text);
    auto doc = parsed(text, cfg::ConfigFormat::yaml);
    REQUIRE(doc.read_only());
    CHECK(doc.read_only_reason()->code == "DIGITAL-CONFIG-028");
    CHECK(doc.read_only_reason()->text.find(std::string{reason}) != std::string::npos);
    CHECK(doc.to_text() == text);  // launchable: the file is kept as it is
    CHECK(doc.get({"A"}) == nullptr);
    CHECK(doc.set({"A"}, cfg::ConfigNode::number("3")).error().code == "DIGITAL-CONFIG-028");
  }
  // A leading document marker and a trailing end marker are one document.
  CHECK_FALSE(parsed("---\nA: 1\n...\n", cfg::ConfigFormat::yaml).read_only());
}

TEST_CASE("a Tcl configuration is read-only and kept as it is", EDITOR) {
  const std::string tcl = "set ::env(DESIGN_NAME) spm\n";
  const auto doc = parsed(tcl, cfg::ConfigFormat::tcl);
  REQUIRE(doc.read_only());
  CHECK(doc.read_only_reason()->code == "DIGITAL-CONFIG-028");
  CHECK(doc.to_text() == tcl);
  CHECK(cfg::config_format("config.tcl") == cfg::ConfigFormat::tcl);
  CHECK(cfg::config_format("config.yml") == cfg::ConfigFormat::yaml);
  CHECK_FALSE(cfg::config_format("config.toml").has_value());
}

TEST_CASE("malformed configurations are DIGITAL-CONFIG-001 naming the line", EDITOR) {
  const std::pair<std::string_view, cfg::ConfigFormat> cases[] = {
      {"A:\n\tB: 1\n", cfg::ConfigFormat::yaml},       // tab indentation
      {"A: a: b\n", cfg::ConfigFormat::yaml},          // a mapping value inside a plain scalar
      {"A:\n    B: 1\n  C: 2\n", cfg::ConfigFormat::yaml},  // bad indentation
      {"A: \"\\q\"\n", cfg::ConfigFormat::yaml},       // a bad escape
      {"- a\n- b\n", cfg::ConfigFormat::yaml},         // the top level is not a dictionary
      {"{\"A\": 1,}", cfg::ConfigFormat::json},        // trailing comma
      {"{\"A\": 01}", cfg::ConfigFormat::json},        // leading zero
      {"{\"A\": \"\xC3\"}", cfg::ConfigFormat::json},  // invalid UTF-8
      {"{\"A\": 1} x", cfg::ConfigFormat::json},       // text after the value
      {"[1]", cfg::ConfigFormat::json},                // not a dictionary
  };
  for (const auto& [text, format] : cases) {
    INFO(text);
    auto doc = cfg::ConfigDocument::parse(text, format);
    REQUIRE_FALSE(doc.ok());
    CHECK(doc.error().code == "DIGITAL-CONFIG-001");
    CHECK(doc.error().text.find("line ") != std::string::npos);
  }
}

TEST_CASE("configuration limits stop the read with the limit code", LIMITS) {
  cfg::ConfigLimits limits;
  limits.bytes = 8;
  auto big = cfg::ConfigDocument::parse("{\"A\": 12345}", cfg::ConfigFormat::json, limits);
  REQUIRE_FALSE(big.ok());
  CHECK(big.error().code == "DIGITAL-RUN-018");
  CHECK(big.error().text.find("exceeds the limit of 8") != std::string::npos);
  limits = {};
  limits.depth = 2;
  for (const auto& [text, format] : {std::pair{std::string_view{"{\"A\": {\"B\": [1]}}"}, cfg::ConfigFormat::json},
                                     std::pair{std::string_view{"A:\n  B: [1]\n"}, cfg::ConfigFormat::yaml},
                                     std::pair{std::string_view{"A:\n  B:\n    - 1\n"}, cfg::ConfigFormat::yaml}}) {
    INFO(text);
    auto deep = cfg::ConfigDocument::parse(text, format, limits);
    REQUIRE_FALSE(deep.ok());
    CHECK(deep.error().code == "DIGITAL-RUN-018");
    CHECK(deep.error().text.find("nesting depth") != std::string::npos);
  }
  limits = {};
  limits.keys = 2;
  for (const auto& [text, format] : {std::pair{std::string_view{"{\"A\": 1, \"B\": {\"C\": 2}}"}, cfg::ConfigFormat::json},
                                     std::pair{std::string_view{"A: 1\nB: {C: 2}\n"}, cfg::ConfigFormat::yaml}}) {
    INFO(text);
    auto many = cfg::ConfigDocument::parse(text, format, limits);
    REQUIRE_FALSE(many.ok());
    CHECK(many.error().text.find("key count 3") != std::string::npos);
  }
  // The block-import limits raise DIGITAL-BLOCK-018.
  hefesto::digital::Limits block;
  block.config_keys = 1;
  auto imported =
      cfg::ConfigDocument::parse("A: 1\nB: 2\n", cfg::ConfigFormat::yaml, cfg::ConfigLimits::for_block_import(block));
  REQUIRE_FALSE(imported.ok());
  CHECK(imported.error().code == "DIGITAL-BLOCK-018");
}

TEST_CASE("an edit that passes a limit leaves the document unchanged", LIMITS) {
  cfg::ConfigLimits limits;
  limits.keys = 1;
  auto doc = parsed("A: 1\n", cfg::ConfigFormat::yaml, limits);
  auto added = doc.set({"B"}, cfg::ConfigNode::number("2"));
  REQUIRE_FALSE(added.ok());
  CHECK(added.error().code == "DIGITAL-RUN-018");
  CHECK(doc.to_text() == "A: 1\n");
}

TEST_CASE("MACROS entries are read with the configuration readers", IMPORT) {
  const std::string yaml = read_file(hefesto::digital::test::data("macros/config.yaml"));
  auto entry = hefesto::digital::parse_macros_entry(yaml, hefesto::digital::ConfigSyntax::yaml, "/cfg", "spm", {});
  REQUIRE(entry.ok());
  CHECK(entry.value().views.at("lef").front() == "/cfg/../spm_final/lef/spm.lef");
  // A JSON number keeps its spelling for PLACE (exact decimals).
  auto json = hefesto::digital::parse_macros_entry(
      "{\"MACROS\": {\"m\": {\"lef\": \"a.lef\", \"instances\": {\"u\": {\"location\": [10.50, 2], "
      "\"orientation\": \"N\"}}}}}",
      hefesto::digital::ConfigSyntax::json, "/cfg", "", {});
  REQUIRE(json.ok());
  REQUIRE(json.value().instances.size() == 1);
  CHECK(json.value().instances.front().x == "10.50");
  // A construct outside the YAML subset refuses the import, naming it.
  auto anchored = hefesto::digital::parse_macros_entry("MACROS:\n  m: &a\n    lef: x.lef\n",
                                                       hefesto::digital::ConfigSyntax::yaml, "/cfg", "", {});
  REQUIRE_FALSE(anchored.ok());
  CHECK(anchored.error().code == "DIGITAL-CONFIG-001");
  CHECK(anchored.error().text.find("line 2: an anchor") != std::string::npos);
}
