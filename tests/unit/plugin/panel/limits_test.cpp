// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The caps of a panel tree (design D20, Q-PLUGIN-16, Q-PLUGIN-60), each at
// and one past the cap, with magic-compat ON and OFF (capability
// plugin-api, Requirement "Plugin input limits"; m13-plugins task 14.1).
// Owner: PANEL.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>
#include <vector>

#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "panel/panel_fixture.hpp"

namespace {

using hefesto::plugin::test::panel_text;
using hefesto::plugin::test::PanelFixture;
using hefesto::plugin::test::ValueText;
namespace panel = hefesto::plugin::panel;
namespace codes = hefesto::plugin::panel::codes;

#define LIMIT_TAGS "[cap:plugin-api][req:Plugin input limits]"

std::string repeat(std::string_view piece, std::size_t n) {
  std::string out;
  out.reserve(piece.size() * n);
  for (std::size_t k = 0; k < n; ++k) {
    out += piece;
  }
  return out;
}

/// A column holding `n - 1` labels (n nodes in all).
std::string nodes(std::size_t n) {
  return "[column children [" + repeat("[label] ", n - 1) + "]]";
}

/// `depth` columns nested inside each other around a label (depth + 1 nodes deep).
std::string nested(std::size_t depth) {
  return repeat("[column children [", depth) + "[label]" + repeat("]]", depth);
}

/// [table columns [c0 ...] rows [[1 ...] ...]] with `columns` x `rows` cells.
std::string table(std::size_t columns, std::size_t rows) {
  std::string cols = "[";
  for (std::size_t k = 0; k < columns; ++k) {
    cols += "c" + std::to_string(k) + " ";
  }
  return "[table columns " + cols + "] rows [" + repeat("[" + repeat("1 ", columns) + "] ", rows) + "]]";
}

/// A PNG file of `size` bytes whose IHDR says width x height.
std::string png(std::uint32_t width, std::uint32_t height, std::size_t size) {
  std::string out{"\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR", 16};
  for (const std::uint32_t v : {width, height}) {
    out += static_cast<char>(v >> 24);
    out += static_cast<char>((v >> 16) & 0xFF);
    out += static_cast<char>((v >> 8) & 0xFF);
    out += static_cast<char>(v & 0xFF);
  }
  out.resize(size, '\0');
  return out;
}

/// [panel id main root ROOT] with ROOT built by the caller in `v`.
void wrap(ValueText& v, hf_value root) {
  v.set_root(v.list({v.str("panel"), v.str("id"), v.str("main"), v.str("root"), root}));
}

hf_value image_png(ValueText& v, std::string bytes) {
  return v.list({v.str("image"), v.str("png"), v.str(std::move(bytes))});
}

hf_value image_rgba(ValueText& v, std::int64_t w, std::int64_t h) {
  return v.list({v.str("image"), v.str("width"), ValueText::integer(w), v.str("height"), ValueText::integer(h),
                 v.str("rgba"), v.str(std::string(static_cast<std::size_t>(w * h * 4), '\x7f'))});
}

/// A plot of `series` series, each `points` points (one shared list of x = y).
hf_value plot(ValueText& v, std::size_t series, const hf_value& points) {
  std::vector<hf_value> all;
  for (std::size_t k = 0; k < series; ++k) {
    all.push_back(v.list({v.str("series"), v.str("x"), points, v.str("y"), points}));
  }
  return v.list({v.str("plot"), v.str("series"), v.list(std::move(all))});
}

hf_value numbers(ValueText& v, std::size_t n) {
  return v.list(std::vector<hf_value>(n, ValueText::real(0.5)));
}

void at_and_past(bool compat, const std::string& at, const std::string& past) {
  PanelFixture f{compat};
  CHECK(f.reg(at) == HF_OK);
  PanelFixture g{compat};
  CHECK(g.reg(past) == HF_E_LIMIT);
  CHECK(g.last_code() == codes::kLimit);
  CHECK(g.registry.count("org.example.viafix") == 0);
}

}  // namespace

TEST_CASE("Panel tree of 10000 nodes; 10001 refused", LIMIT_TAGS) {
  at_and_past(GENERATE(true, false), panel_text(nodes(panel::kMaxNodes)), panel_text(nodes(panel::kMaxNodes + 1)));
}

TEST_CASE("Panel tree 32 nodes deep; 33 refused", LIMIT_TAGS) {
  at_and_past(GENERATE(true, false), panel_text(nested(panel::kMaxDepth - 1)), panel_text(nested(panel::kMaxDepth)));
}

TEST_CASE("Panel tables of 100000 cells; 100001 refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  at_and_past(compat, panel_text(table(1, panel::kMaxTableCells)), panel_text(table(1, panel::kMaxTableCells + 1)));
  // The cap counts every table of the tree.
  at_and_past(compat, panel_text("[column children [" + table(2, 25'000) + table(5, 10'000) + "]]"),
              panel_text("[column children [" + table(2, 25'000) + table(1, 50'001) + "]]"));
}

TEST_CASE("Panel image of 4096 x 4096 RGBA pixels; 4097 refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  {
    PanelFixture f{compat};
    ValueText v;
    wrap(v, image_rgba(v, panel::kMaxImageSide, panel::kMaxImageSide));
    CHECK(f.reg(v) == HF_OK);
  }
  PanelFixture g{compat};
  ValueText w;
  wrap(w, image_rgba(w, panel::kMaxImageSide + 1, 1));
  CHECK(g.reg(w) == HF_E_LIMIT);
  CHECK(g.last_code() == codes::kLimit);
}

TEST_CASE("Panel PNG image of 16 MiB and 4096 pixels a side; one past refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  const auto side = static_cast<std::uint32_t>(panel::kMaxImageSide);
  for (const auto& [bytes, status] : std::vector<std::pair<std::string, hf_status>>{
           {png(side, side, panel::kMaxPngBytes), HF_OK},
           {png(side, side, panel::kMaxPngBytes + 1), HF_E_LIMIT},
           {png(side + 1, 1, 64), HF_E_LIMIT},
           {png(1, side + 1, 64), HF_E_LIMIT}}) {
    PanelFixture f{compat};
    ValueText v;
    wrap(v, image_png(v, bytes));
    CHECK(f.reg(v) == status);
  }
}

TEST_CASE("Panel images of 64 MiB in a tree; one byte more refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  PanelFixture f{compat};
  ValueText v;
  wrap(v, v.list({v.str("column"), v.str("children"),
                  v.list({image_rgba(v, 4096, 3072), image_png(v, png(4, 4, panel::kMaxPngBytes))})}));
  CHECK(f.reg(v) == HF_OK);
  PanelFixture g{compat};
  ValueText w;
  wrap(w, w.list({w.str("column"), w.str("children"),
                  w.list({image_rgba(w, 4096, 3072), image_png(w, png(4, 4, panel::kMaxPngBytes)), image_rgba(w, 1, 1)})}));
  CHECK(g.reg(w) == HF_E_LIMIT);
}

TEST_CASE("Panel plot of 16 series of 1000000 points; 17 series or 1000001 points refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  ValueText v;
  const hf_value full = numbers(v, panel::kMaxPlotPoints);
  {
    // At both D20 caps at once, which is also the tree's 16 000 000-point cap.
    PanelFixture f{compat};
    wrap(v, plot(v, panel::kMaxPlotSeries, full));
    CHECK(f.reg(v) == HF_OK);
  }
  {
    PanelFixture f{compat};
    ValueText w;
    wrap(w, plot(w, panel::kMaxPlotSeries + 1, numbers(w, 1)));
    CHECK(f.reg(w) == HF_E_LIMIT);
    CHECK(f.last_code() == codes::kLimit);
  }
  {
    PanelFixture f{compat};
    ValueText w;
    wrap(w, plot(w, 1, numbers(w, panel::kMaxPlotPoints + 1)));
    CHECK(f.reg(w) == HF_E_LIMIT);
  }
  {
    PanelFixture f{compat};
    wrap(v, v.list({v.str("column"), v.str("children"),
                    v.list({plot(v, panel::kMaxPlotSeries, full), plot(v, 1, numbers(v, 1))})}));
    CHECK(f.reg(v) == HF_E_LIMIT);
  }
}

TEST_CASE("Panel limits of Q-PLUGIN-60: variables, columns, choice values", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  const auto vars = [](std::size_t n) {
    std::string out = "[";
    for (std::size_t k = 0; k < n; ++k) {
      out += "[v" + std::to_string(k) + " 1] ";
    }
    return out + "]";
  };
  at_and_past(compat, panel_text("[label]", vars(panel::kMaxVariables)),
              panel_text("[label]", vars(panel::kMaxVariables + 1)));
  at_and_past(compat, panel_text(table(panel::kMaxTableColumns, 1)), panel_text(table(panel::kMaxTableColumns + 1, 1)));
  const auto choice = [](std::size_t n) {
    std::string values;
    for (std::size_t k = 0; k < n; ++k) {
      values += "o" + std::to_string(k) + " ";
    }
    return panel_text("[choice var m values [" + values + "]]", "[[m o0]]");
  };
  at_and_past(compat, choice(panel::kMaxChoiceValues), choice(panel::kMaxChoiceValues + 1));
  const std::string at(panel::kMaxChoiceValueBytes, 'a');
  const std::string past(panel::kMaxChoiceValueBytes + 1, 'a');
  at_and_past(compat, panel_text("[choice var m values [" + at + "]]", "[[m " + at + "]]"),
              panel_text("[choice var m values [" + past + "]]", "[[m " + past + "]]"));
}

TEST_CASE("Panel strings: 4 KiB ids and titles, 64 KiB label text, 1 MiB commands; one past refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  const std::size_t id_cap = hefesto::plugin::abi::kMaxDescriptorString;
  const std::size_t text_cap = hefesto::plugin::abi::kMaxHelpText;
  const std::size_t command_cap = hefesto::plugin::abi::kMaxStringArgument;
  at_and_past(compat, panel_text("[label]", "[]", std::string(id_cap, 'p')),
              panel_text("[label]", "[]", std::string(id_cap + 1, 'p')));
  at_and_past(compat, panel_text("[label text " + std::string(text_cap, 't') + "]"),
              panel_text("[label text " + std::string(text_cap + 1, 't') + "]"));
  at_and_past(compat, panel_text("[button id b title go command " + std::string(command_cap, 'c') + "]"),
              panel_text("[button id b title go command " + std::string(command_cap + 1, 'c') + "]"));
}

TEST_CASE("Panels per plugin: 64 registered; the 65th refused with PLUGIN-REG-004", LIMIT_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  for (std::uint32_t k = 0; k < panel::kMaxPanelsPerPlugin; ++k) {
    REQUIRE(f.reg(panel_text("[label]", "[]", "p" + std::to_string(k))) == HF_OK);
  }
  CHECK(f.reg(panel_text("[label]", "[]", "extra")) == HF_E_LIMIT);
  CHECK(f.last_code() == hefesto::plugin::codes::kRegLimit);
  CHECK(f.registry.count("org.example.viafix") == panel::kMaxPanelsPerPlugin);
}
