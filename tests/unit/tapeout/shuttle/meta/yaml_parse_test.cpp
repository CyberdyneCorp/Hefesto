// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// yaml::parse: the info.yaml subset (Q-TAPEOUT-23) on the ttsky template
// file, one test per refused construct and one per limit (Q-TAPEOUT-24).
// The reader takes no compat setting: its behaviour and limits are the
// same in both magic-compat modes, so each test covers both.
//
// Owner: META (openspec/changes/m13-tapeout-shuttle tasks.md 4.1).

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "meta_fixture.hpp"

namespace yaml = hefesto::tapeout::shuttle::yaml;
using hefesto::test::shuttle_meta::template_info_yaml;

namespace {

std::string error_code(std::string_view text, const yaml::Limits& limits = {}) {
  const auto result = yaml::parse(text, limits);
  return result.ok() ? std::string{"ok"} : result.error().code;
}

std::uint32_t error_line(std::string_view text) {
  const auto result = yaml::parse(text);
  REQUIRE_FALSE(result.ok());
  return std::get<hefesto::diag::SourceLocation>(result.error().location).line;
}

}  // namespace

TEST_CASE("the ttsky template info.yaml reads as a tree with key order and spans",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const std::string text = template_info_yaml();
  REQUIRE(text.size() == 1584);
  const auto doc = yaml::parse(text);
  REQUIRE(doc.ok());
  const yaml::Node& root = doc.value().root();
  REQUIRE(root.kind == yaml::NodeKind::mapping);
  CHECK(root.keys == std::vector<std::string>{"project", "pinout", "yaml_version"});

  const yaml::Node* project = root.find("project");
  REQUIRE(project != nullptr);
  CHECK(project->indent == 2);
  CHECK(project->keys == std::vector<std::string>{"title", "author", "discord", "description", "language", "clock_hz",
                                                   "tiles", "top_module", "source_files"});
  const yaml::Node* top = project->find("top_module");
  REQUIRE(top != nullptr);
  CHECK(top->value == "tt_um_example");
  CHECK(top->style == yaml::ScalarStyle::double_quoted);
  CHECK(top->line == 14);
  CHECK(text.substr(top->span.begin, top->span.end - top->span.begin) == "\"tt_um_example\"");
  CHECK(project->find("clock_hz")->as_int() == 0);
  CHECK(project->find("title")->is_string());
  CHECK(project->find("title")->value.empty());
  const yaml::Node* sources = project->find("source_files");
  REQUIRE(sources->kind == yaml::NodeKind::sequence);
  REQUIRE(sources->children.size() == 1);
  CHECK(sources->children[0].value == "project.v");

  const yaml::Node* pinout = root.find("pinout");
  REQUIRE(pinout->keys.size() == 24);
  CHECK(pinout->keys.front() == "ui[0]");
  CHECK(pinout->keys.back() == "uio[7]");
  CHECK(root.find("yaml_version")->as_int() == 6);
  CHECK(doc.value().get({"project", "tiles"})->value == "1x1");
}

TEST_CASE("plain scalars resolve as PyYAML's safe_load does",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const auto doc = yaml::parse(
      "a: true\nb: Off\nc: 0x1F\nd: 017\ne: -12\nf: ~\ng:\nh: '5'\ni: 1x1\nj: 'it''s'\nk: \"t\\tab\\u00e9\"\n"
      "l: []\nm: {}\nn: a#b # comment\n");
  REQUIRE(doc.ok());
  const yaml::Node& r = doc.value().root();
  CHECK(r.find("a")->as_bool() == true);
  CHECK(r.find("b")->as_bool() == false);
  CHECK(r.find("c")->as_int() == 31);
  CHECK(r.find("d")->as_int() == 15);
  CHECK(r.find("e")->as_int() == -12);
  CHECK(r.find("f")->is_null());
  CHECK(r.find("g")->is_null());
  CHECK(r.find("h")->is_string());
  CHECK_FALSE(r.find("h")->as_int().has_value());
  CHECK(r.find("i")->is_string());
  CHECK(r.find("j")->value == "it's");
  CHECK(r.find("k")->value == "t\tab\xC3\xA9");
  CHECK(r.find("l")->kind == yaml::NodeKind::sequence);
  CHECK(r.find("l")->flow);
  CHECK(r.find("m")->kind == yaml::NodeKind::mapping);
  CHECK(r.find("n")->value == "a#b");
}

TEST_CASE("a sequence may sit at its key's indentation; --- and ... frame one document",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const auto doc = yaml::parse("---\nproject:\n  source_files:\n  - a.v\n  - \"b.v\"\n  top_module: x\n...\n# end\n");
  REQUIRE(doc.ok());
  const yaml::Node* sources = doc.value().get({"project", "source_files"});
  REQUIRE(sources != nullptr);
  REQUIRE(sources->children.size() == 2);
  CHECK(sources->children[1].value == "b.v");
  CHECK(doc.value().get({"project", "top_module"})->value == "x");
}

TEST_CASE("CRLF line ends and a byte-order mark are read", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const auto doc = yaml::parse("\xEF\xBB\xBFkey: \"v\"\r\nother: 2\r\n");
  REQUIRE(doc.ok());
  CHECK(doc.value().root().find("key")->value == "v");
  CHECK(doc.value().root().find("other")->as_int() == 2);
}

TEST_CASE("anchors, aliases and tags are refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  CHECK(error_code("a: &x 1\n") == "TAPEOUT-SHUTTLE-205");
  CHECK(error_code("&x a: 1\n") == "TAPEOUT-SHUTTLE-205");
  CHECK(error_code("a: 1\nb: *x\n") == "TAPEOUT-SHUTTLE-206");
  CHECK(error_code("- *x\n") == "TAPEOUT-SHUTTLE-206");
  CHECK(error_code("a: !!str 1\n") == "TAPEOUT-SHUTTLE-207");
  CHECK(error_code("a: !local x\n") == "TAPEOUT-SHUTTLE-207");
  CHECK(error_line("x: 1\ny:\n  z: &a 2\n") == 3);
}

TEST_CASE("a second document is refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  CHECK(error_code("a: 1\n---\nb: 2\n") == "TAPEOUT-SHUTTLE-208");
  CHECK(error_code("---\na: 1\n---\n") == "TAPEOUT-SHUTTLE-208");
  CHECK(error_code("a: 1\n...\n---\nb: 2\n") == "TAPEOUT-SHUTTLE-208");
  CHECK(error_code("---\n---\n") == "TAPEOUT-SHUTTLE-208");
  CHECK(error_code("---\na: 1\n...\n") == "ok");
}

TEST_CASE("flow collections other than [] and {} are refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  CHECK(error_code("a: [1, 2]\n") == "TAPEOUT-SHUTTLE-209");
  CHECK(error_code("a: {b: 1}\n") == "TAPEOUT-SHUTTLE-209");
  CHECK(error_code("[a]: 1\n") == "TAPEOUT-SHUTTLE-209");
  CHECK(error_code("a: [ ]\nb: {}\n") == "ok");
}

TEST_CASE("constructs outside the subset are refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  CHECK(error_code("a: |\n  text\n") == "TAPEOUT-SHUTTLE-211");
  CHECK(error_code("a: >\n  text\n") == "TAPEOUT-SHUTTLE-211");
  CHECK(error_code("? a\n: 1\n") == "TAPEOUT-SHUTTLE-211");
  CHECK(error_code("%YAML 1.1\n---\na: 1\n") == "TAPEOUT-SHUTTLE-211");
  CHECK(error_code("- a: 1\n") == "TAPEOUT-SHUTTLE-211");
  CHECK(error_code("- - a\n") == "TAPEOUT-SHUTTLE-211");
  CHECK(error_code("a: plain\n  continued\n") == "TAPEOUT-SHUTTLE-211");
  CHECK(error_code("a: \"open\n  close\"\n") == "TAPEOUT-SHUTTLE-211");
  CHECK(error_code("--- a: 1\n") == "TAPEOUT-SHUTTLE-211");
}

TEST_CASE("malformed YAML is refused with its line", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  CHECK(error_code("a:\n\t b: 1\n") == "TAPEOUT-SHUTTLE-210");
  CHECK(error_code("a: 1\n  b: 2\n") == "TAPEOUT-SHUTTLE-211");
  CHECK(error_code("a:\n    b: 1\n  c: 2\n") == "TAPEOUT-SHUTTLE-210");
  CHECK(error_code("just text\n") == "TAPEOUT-SHUTTLE-210");
  CHECK(error_code("a: b: c\n") == "TAPEOUT-SHUTTLE-210");
  CHECK(error_code("a: \"x\" y\n") == "TAPEOUT-SHUTTLE-210");
  CHECK(error_code("a: \"\\q\"\n") == "TAPEOUT-SHUTTLE-210");
  CHECK(error_code("a: @x\n") == "TAPEOUT-SHUTTLE-210");
  CHECK(error_code(std::string{"a: x\x01y\n"}) == "TAPEOUT-SHUTTLE-210");
  CHECK(error_code("a: 1\n...\nb: 2\n") == "TAPEOUT-SHUTTLE-210");
  CHECK(error_code("a:\n- 1\nb\n") == "TAPEOUT-SHUTTLE-210");
  CHECK(error_line("a: 1\nb: 2\nc d\n") == 3);
}

// Regression (round-1 review): double-quoted escapes decoded control
// characters the scanner refuses raw (Q-TAPEOUT-103 (f), -108).
TEST_CASE("an escape that decodes to a control character is refused",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  for (const char* text : {"top_module: \"tt_um_a\\0b\"\n", "a: \"\\x01\"\n", "a: \"x\\ny\"\n", "a: \"\\e\"\n",
                           "a: \"\\r\"\n", "a: \"\\u007F\"\n", "a: \"\\U0000001f\"\n", "a:\n  - \"\\b\"\n"}) {
    INFO(text);
    CHECK(error_code(text) == "TAPEOUT-SHUTTLE-210");
  }
  CHECK(error_line("a: 1\nb: \"\\0\"\n") == 2);
  // Tab and the printable escapes stay accepted.
  const auto ok = yaml::parse("a: \"x\\ty\\u00e9\\\"\"\n");
  REQUIRE(ok.ok());
  CHECK(ok.value().root().find("a")->value == "x\ty\xC3\xA9\"");
}

TEST_CASE("a key repeated in one mapping is refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  CHECK(error_code("a: 1\nb: 2\na: 3\n") == "TAPEOUT-SHUTTLE-212");
  CHECK(error_code("a:\n  x: 1\nb:\n  x: 2\n") == "ok");
}

TEST_CASE("info.yaml over 256 KiB is refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  std::string text;
  while (text.size() <= 256U * 1024U) {
    text += "# " + std::string(1000, 'c') + "\n";
  }
  CHECK(error_code(text) == "TAPEOUT-SHUTTLE-201");
  const auto result = yaml::parse(text);
  CHECK(result.error().text.find("262144") != std::string::npos);
  text.resize(256U * 1024U);
  text.back() = '\n';
  CHECK(error_code(text) == "ok");
}

TEST_CASE("info.yaml over 4096 lines is refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  std::string text;
  for (int i = 0; i < 4096; ++i) {
    text += "k" + std::to_string(i) + ": 1\n";
  }
  CHECK(error_code(text) == "ok");
  text += "last: 1\n";
  CHECK(error_code(text) == "TAPEOUT-SHUTTLE-202");
  CHECK(error_line(text) == 4097);
}

TEST_CASE("an info.yaml line over 4096 bytes is refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const std::string fits = "a: \"" + std::string(4096 - 5, 'x') + "\"\n";
  CHECK(error_code(fits) == "ok");
  const std::string over = "a: \"" + std::string(4096 - 4, 'x') + "\"\n";
  CHECK(error_code(over) == "TAPEOUT-SHUTTLE-203");
}

TEST_CASE("info.yaml nested deeper than 16 is refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const auto nested = [](int depth) {
    std::string text;
    for (int i = 0; i < depth; ++i) {
      text += std::string(static_cast<std::size_t>(i) * 2, ' ') + "k" + std::to_string(i) + ":\n";
    }
    text += std::string(static_cast<std::size_t>(depth) * 2, ' ') + "leaf: 1\n";
    return text;
  };
  // depth keys open depth + 1 mappings (the root counts 1).
  CHECK(error_code(nested(15)) == "ok");
  CHECK(error_code(nested(16)) == "TAPEOUT-SHUTTLE-204");
  std::string items;
  for (int i = 0; i < 17; ++i) {
    items += std::string(static_cast<std::size_t>(i) * 2, ' ') + "-\n";
  }
  CHECK(error_code(items) == "TAPEOUT-SHUTTLE-204");
}

TEST_CASE("the limits are parameters of the reader", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  yaml::Limits tight;
  tight.max_bytes = 8;
  CHECK(error_code("key: value\n", tight) == "TAPEOUT-SHUTTLE-201");
  tight = {};
  tight.max_lines = 1;
  CHECK(error_code("a: 1\nb: 2\n", tight) == "TAPEOUT-SHUTTLE-202");
  tight = {};
  tight.max_depth = 1;
  CHECK(error_code("a:\n  b: 1\n", tight) == "TAPEOUT-SHUTTLE-204");
}
