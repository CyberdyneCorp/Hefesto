// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// yaml::write and Document::set (Q-TAPEOUT-23, design D6): parse -> write
// is the identity on the template and on 200 generated subset documents
// (fixed seed); the TAPEOUT-SHUTTLE-04 edit changes only the edited lines;
// quoting follows the original style; new keys take their mapping's
// indentation. The writer takes no compat setting: the same in both
// magic-compat modes.
//
// Owner: META (openspec/changes/m13-tapeout-shuttle tasks.md 4.2).

#include <catch2/catch_test_macros.hpp>

#include <random>
#include <string>
#include <vector>

#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "meta_fixture.hpp"

namespace yaml = hefesto::tapeout::shuttle::yaml;
using hefesto::test::shuttle_meta::changed_lines;
using hefesto::test::shuttle_meta::split_lines;
using hefesto::test::shuttle_meta::template_info_yaml;

namespace {

yaml::Document read(std::string_view text) {
  auto doc = yaml::parse(text);
  REQUIRE(doc.ok());
  return std::move(doc).value();
}

/// Generator of documents inside the subset, with every scalar style,
/// comments, blank lines, CRLF, markers and same-indent sequences.
class Generator {
 public:
  explicit Generator(std::uint32_t seed) : rng_(seed) {}

  std::string document() {
    eol_ = pick(4) == 0 ? "\r\n" : "\n";
    std::string out;
    if (pick(3) == 0) {
      out += "---" + std::string(pick(2) == 0 ? " # start" : "") + eol_;
    }
    comment_lines(out, 0);
    mapping(out, 0, 1);
    if (pick(4) == 0) {
      out += "..." + eol_ + "# trailer" + eol_;
    }
    if (pick(5) == 0 && out.ends_with(eol_)) {
      out.resize(out.size() - eol_.size());  // no final line end
    }
    return out;
  }

 private:
  std::mt19937 rng_;
  std::string eol_;
  int counter_ = 0;

  std::size_t pick(std::size_t n) { return std::uniform_int_distribution<std::size_t>{0, n - 1}(rng_); }

  void comment_lines(std::string& out, std::size_t indent) {
    switch (pick(4)) {
      case 0: out += std::string(indent, ' ') + "# note " + std::to_string(counter_++) + eol_; break;
      case 1: out += eol_; break;
      case 2: out += "   " + eol_; break;
      default: break;
    }
  }

  std::string key() {
    static const std::vector<std::string> kKeys{"title", "ui[0]", "a-b", "x_y", "quoted key", "single", "k"};
    const std::size_t which = pick(kKeys.size());
    const std::string name = kKeys[which] + std::to_string(counter_++);
    if (which == 4) {
      return "\"" + name + "\"";
    }
    return which == 5 ? "'" + name + "'" : name;
  }

  std::string scalar() {
    static const std::vector<std::string> kScalars{
        "\"\"",       "\"tt_um_x\"", "'it''s'", "plain text", "0",     "42",     "-7",   "true",
        "Off",        "~",           "null",    "1x1",        "a#b",   "\"\\t\\u00e9\\\"\"", "[]", "{}",
        "'# not a comment'", "x: y",  "0x1F",    "\"a: b\"",   "3.14",  "-",      "?q",   ":z"};
    std::string value = kScalars[pick(kScalars.size())];
    if (value == "x: y") {
      value = "\"x: y\"";
    }
    if (value == "-") {
      value = "-5";
    }
    return value;
  }

  std::string trailing() {
    switch (pick(4)) {
      case 0: return "   # trailing";
      case 1: return " #";
      default: return "";
    }
  }

  void mapping(std::string& out, std::size_t indent, std::size_t depth) {
    const std::size_t entries = 1 + pick(4);
    for (std::size_t i = 0; i < entries; ++i) {
      comment_lines(out, indent);
      const std::string k = key();
      const std::size_t kind = depth >= 4 ? 0 : pick(5);
      if (kind == 0 || kind == 1) {
        out += std::string(indent, ' ') + k + ":" + std::string(1 + pick(3), ' ') + scalar() + trailing() + eol_;
      } else if (kind == 2) {
        out += std::string(indent, ' ') + k + ":" + trailing() + eol_;
        mapping(out, indent + 2 + pick(2) * 2, depth + 1);
      } else if (kind == 3) {
        out += std::string(indent, ' ') + k + ":" + eol_;
        sequence(out, pick(2) == 0 ? indent : indent + 2, depth + 1);
      } else {
        out += std::string(indent, ' ') + k + ":" + trailing() + eol_;  // empty value
      }
    }
  }

  void sequence(std::string& out, std::size_t indent, std::size_t depth) {
    const std::size_t items = 1 + pick(3);
    for (std::size_t i = 0; i < items; ++i) {
      if (pick(4) == 0 && depth < 4) {
        out += std::string(indent, ' ') + "-" + eol_;
        mapping(out, indent + 2, depth + 1);
      } else {
        out += std::string(indent, ' ') + "- " + scalar() + trailing() + eol_;
      }
    }
  }
};

/// Every scalar reachable through mapping keys, with its path.
void scalar_paths(const yaml::Node& node, yaml::Path& path, std::vector<yaml::Path>& out) {
  if (node.kind == yaml::NodeKind::mapping) {
    for (std::size_t i = 0; i < node.keys.size(); ++i) {
      path.push_back(node.keys[i]);
      scalar_paths(node.children[i], path, out);
      path.pop_back();
    }
  } else if (node.kind == yaml::NodeKind::scalar || node.kind == yaml::NodeKind::null) {
    out.push_back(path);
  }
}

}  // namespace

TEST_CASE("the template info.yaml writes back byte-identical", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const std::string text = template_info_yaml();
  const auto doc = read(text);
  CHECK_FALSE(doc.edited());
  CHECK(yaml::write(doc) == text);
}

TEST_CASE("parse then write is the identity on 200 generated subset documents",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  Generator generator{20261202U};
  for (int i = 0; i < 200; ++i) {
    const std::string text = generator.document();
    INFO("document " << i << ":\n" << text);
    auto doc = yaml::parse(text);
    REQUIRE(doc.ok());
    CHECK(yaml::write(doc.value()) == text);

    // Rewriting every scalar with its own string value keeps the file
    // readable and each value unchanged.
    std::vector<yaml::Path> paths;
    yaml::Path path;
    scalar_paths(doc.value().root(), path, paths);
    for (const auto& p : paths) {
      const yaml::Node* node = doc.value().get(p);
      if (node->kind == yaml::NodeKind::scalar && node->is_string()) {
        REQUIRE(doc.value().set(p, node->value).ok());
      }
    }
    const std::string written = yaml::write(doc.value());
    const auto again = yaml::parse(written);
    REQUIRE(again.ok());
    for (const auto& p : paths) {
      const yaml::Node* before = doc.value().get(p);
      const yaml::Node* after = again.value().get(p);
      REQUIRE(after != nullptr);
      CHECK(after->value == before->value);
    }
    CHECK(split_lines(written).size() == split_lines(text).size());
  }
}

TEST_CASE("TAPEOUT-SHUTTLE-04: editing tiles and top_module changes only those lines",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  // The template with an unknown key added by the user (kept on write).
  std::string text = template_info_yaml();
  const std::string marker = "  source_files:\n";
  text.insert(text.find(marker), "  my_note: keep me   # unknown to Tiny Tapeout\n");
  auto doc = read(text);
  REQUIRE(doc.set({"project", "tiles"}, "2x2").ok());
  REQUIRE(doc.set({"project", "top_module"}, "tt_um_hefesto_inv").ok());
  const std::string written = yaml::write(doc);

  CHECK(changed_lines(text, written) == std::vector<std::size_t>{11, 14});
  const auto lines = split_lines(written);
  CHECK(lines[10] == "  tiles: \"2x2\"          # Valid values: 1x1, 1x2, 2x2, 3x2, 4x2, 6x2 or 8x2");
  CHECK(lines[13] == "  top_module:  \"tt_um_hefesto_inv\"");
  CHECK(written.find("  my_note: keep me   # unknown to Tiny Tapeout\n") != std::string::npos);
  CHECK(written.find("# Do not change!\nyaml_version: 6\n") != std::string::npos);

  const auto reread = read(written);
  CHECK(reread.get({"project", "tiles"})->value == "2x2");
  CHECK(reread.get({"project", "my_note"})->value == "keep me");
}

TEST_CASE("edited values keep their quoting style when it can hold them",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  auto doc = read("a: plain\nb: 'single'\nc: \"double\"\nd: 5\ne:\nf: ~ # null\ng: plain\n");
  REQUIRE(doc.set({"a"}, "still plain").ok());
  REQUIRE(doc.set({"b"}, "it's").ok());
  REQUIRE(doc.set({"c"}, "x").ok());
  REQUIRE(doc.set({"d"}, yaml::Scalar::of(std::int64_t{50000000})).ok());
  REQUIRE(doc.set({"e"}, yaml::Scalar::of(true)).ok());
  REQUIRE(doc.set({"f"}, "text").ok());
  REQUIRE(doc.set({"g"}, "true").ok());  // a string that would read as a bool is quoted
  CHECK(yaml::write(doc) ==
        "a: still plain\nb: 'it''s'\nc: \"x\"\nd: 50000000\ne: true\nf: text # null\ng: \"true\"\n");
}

TEST_CASE("strings that need quoting are double-quoted", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  auto doc = read("a: x\nb: y\nc: z\nd: 'w'\n");
  REQUIRE(doc.set({"a"}, "k: v").ok());
  REQUIRE(doc.set({"b"}, "").ok());
  REQUIRE(doc.set({"c"}, "1x1").ok());
  REQUIRE(doc.set({"d"}, "tab\there").ok());
  const std::string written = yaml::write(doc);
  CHECK(written == "a: \"k: v\"\nb: \"\"\nc: \"1x1\"\nd: \"tab\\there\"\n");
  const auto reread = read(written);
  CHECK(reread.root().find("d")->value == "tab\there");
  CHECK(reread.root().find("b")->is_string());
}

TEST_CASE("new keys are appended with the mapping's indentation", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const std::string text = template_info_yaml();
  auto doc = read(text);
  REQUIRE(doc.set({"project", "analog_pins"}, yaml::Scalar::of(std::int64_t{2})).ok());
  REQUIRE(doc.set({"project", "uses_vapwr"}, yaml::Scalar::of(true)).ok());
  REQUIRE(doc.set({"pinout", "ua[0]"}, "VIN").ok());
  REQUIRE(doc.set({"hefesto"}, "added").ok());
  const std::string written = yaml::write(doc);
  CHECK(written.find("    - \"project.v\"\n  analog_pins: 2\n  uses_vapwr: true\n\n# The pinout") !=
        std::string::npos);
  CHECK(written.find("  uio[7]: \"\"\n  ua[0]: \"VIN\"\n\n# Do not change!") != std::string::npos);
  CHECK(written.ends_with("yaml_version: 6\nhefesto: \"added\"\n"));
  const auto reread = read(written);
  CHECK(reread.get({"project", "analog_pins"})->as_int() == 2);
  CHECK(reread.get({"pinout", "ua[0]"})->value == "VIN");
}

TEST_CASE("a key appended to a file without a final line end", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  auto doc = read("a:\n  b: 1");
  REQUIRE(doc.set({"a", "c"}, yaml::Scalar::of(std::int64_t{2})).ok());
  REQUIRE(doc.set({"a", "c"}, yaml::Scalar::of(std::int64_t{3})).ok());
  REQUIRE(doc.set({"d"}, "x y").ok());
  CHECK(yaml::write(doc) == "a:\n  b: 1\n  c: 3\nd: \"x y\"");
}

// Regression (round-1 review): an added key was always preceded by a bare
// LF, so the last line of a CRLF file lost its CR (Q-TAPEOUT-108).
TEST_CASE("Key added to a CRLF file", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  auto doc = read("a:\r\n  b: 1\r\nc: 2\r\n");
  REQUIRE(doc.set({"a", "x"}, yaml::Scalar::of(std::int64_t{5})).ok());
  REQUIRE(doc.set({"d"}, "e").ok());
  CHECK(yaml::write(doc) == "a:\r\n  b: 1\r\n  x: 5\r\nc: 2\r\nd: \"e\"\r\n");
  auto unterminated = read("a: 1\r\nb: 2");
  REQUIRE(unterminated.set({"c"}, yaml::Scalar::of(std::int64_t{3})).ok());
  CHECK(yaml::write(unterminated) == "a: 1\r\nb: 2\r\nc: 3");
}

TEST_CASE("set refuses a value with a control character the reader refuses",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  auto doc = read("a: x\n");
  CHECK(doc.set({"a"}, std::string{"x\ny"}).error().code == "TAPEOUT-SHUTTLE-220");
  CHECK(doc.set({"b"}, std::string{"x\0y", 3}).error().code == "TAPEOUT-SHUTTLE-220");
  CHECK_FALSE(doc.edited());
  REQUIRE(doc.set({"a"}, "tab\tok").ok());
}

TEST_CASE("set refuses paths through non-mappings and collection values",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  auto doc = read("a:\n  - 1\nb: {}\nc: 1\n");
  CHECK(doc.set({"a"}, "x").error().code == "TAPEOUT-SHUTTLE-220");
  CHECK(doc.set({"a", "k"}, "x").error().code == "TAPEOUT-SHUTTLE-220");
  CHECK(doc.set({"b", "k"}, "x").error().code == "TAPEOUT-SHUTTLE-220");
  CHECK(doc.set({"c", "k"}, "x").error().code == "TAPEOUT-SHUTTLE-220");
  CHECK(doc.set({"missing", "k"}, "x").error().code == "TAPEOUT-SHUTTLE-220");
  CHECK(doc.set({}, "x").error().code == "TAPEOUT-SHUTTLE-220");
  CHECK_FALSE(doc.edited());
  CHECK(yaml::write(doc) == "a:\n  - 1\nb: {}\nc: 1\n");
}
