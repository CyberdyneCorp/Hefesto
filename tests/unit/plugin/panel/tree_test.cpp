// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// panel::Tree: one test per node type of "Panels and views" and one per
// refusal (capability plugin-api; m13-plugins task 14.1, design D20,
// Q-PLUGIN-6). Every case runs with magic-compat ON and OFF: panels are
// native and behave the same. Owner: PANEL.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>

#include "hefesto/plugin/abi/codes.hpp"
#include "panel/panel_fixture.hpp"

namespace {

using hefesto::plugin::test::panel_text;
using hefesto::plugin::test::PanelFixture;
using hefesto::plugin::test::ValueText;
namespace panel = hefesto::plugin::panel;
namespace codes = hefesto::plugin::panel::codes;

#define PANEL_TAGS "[cap:plugin-api][req:Panels and views]"

/// The registered tree of panel `main`.
std::shared_ptr<const panel::Tree> registered(PanelFixture& f) {
  const auto state = f.registry.panel("org.example.viafix", "main");
  REQUIRE(state.has_value());
  return state->tree;
}

const panel::Node& only_child(const panel::Tree& tree) {
  REQUIRE(tree.root().children.size() == 1);
  return tree.nodes()[tree.root().children[0]];
}

void refused(PanelFixture& f, std::string_view text, hf_status status, std::string_view code) {
  CHECK(f.reg(text) == status);
  CHECK(f.last_code() == code);
  CHECK(f.registry.count("org.example.viafix") == 0);
}

}  // namespace

TEST_CASE("Panel node column and row", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[column id c spacing 4 children [[row spacing 2 children [[label text a] [label text b]]]]]")) ==
          HF_OK);
  const auto tree = registered(f);
  CHECK(tree->id() == "main");
  CHECK(tree->title() == "Test");
  CHECK(tree->nodes().size() == 4);
  CHECK(tree->root().kind == panel::NodeKind::column);
  CHECK(tree->root().spacing == 4);
  const panel::Node& row = only_child(*tree);
  CHECK(row.kind == panel::NodeKind::row);
  CHECK(row.spacing == 2);
  CHECK(row.children.size() == 2);
  CHECK(tree->nodes()[row.children[1]].text == "b");
  CHECK(f.slot->registrations[hefesto::plugin::abi::ExtensionKind::panel] == 1);
}

TEST_CASE("Panel node label", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[label id l text \"Pitch in um\"]")) == HF_OK);
  const auto tree = registered(f);
  CHECK(tree->root().kind == panel::NodeKind::label);
  CHECK(tree->root().text == "Pitch in um");
  CHECK(tree->find_node("l") == &tree->root());
}

TEST_CASE("Panel node button", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[button id go title Stitch command \"viafix::stitch -pitch $pitch\"]", "[[pitch 0.34]]")) ==
          HF_OK);
  const auto tree = registered(f);
  CHECK(tree->root().kind == panel::NodeKind::button);
  CHECK(tree->root().text == "Stitch");
  CHECK(tree->root().command == "viafix::stitch -pitch $pitch");
  const std::vector<panel::Scalar> values{panel::Scalar{0.5}};
  CHECK(tree->expand_command(tree->root(), values) == "viafix::stitch -pitch 0.5");
}

TEST_CASE("Panel nodes text-field, number-field and toggle", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[column children [[text-field id t label Name var name] [number-field var pitch] "
                           "[number-field var count] [toggle label On var on]]]",
                           "[[name \"top cell\"] [pitch 0.34] [count 3] [on #t]]")) == HF_OK);
  const auto tree = registered(f);
  const auto& kids = tree->root().children;
  REQUIRE(kids.size() == 4);
  CHECK(tree->nodes()[kids[0]].kind == panel::NodeKind::text_field);
  CHECK(tree->nodes()[kids[0]].variable == "name");
  CHECK(tree->nodes()[kids[0]].text == "Name");
  CHECK(tree->nodes()[kids[1]].kind == panel::NodeKind::number_field);
  CHECK(tree->nodes()[kids[2]].variable == "count");
  CHECK(tree->nodes()[kids[3]].kind == panel::NodeKind::toggle);
  REQUIRE(tree->variables().size() == 4);
  CHECK(std::get<std::string>(tree->variables()[0].initial) == "top cell");
  CHECK(std::get<double>(tree->variables()[1].initial) == 0.34);
  CHECK(std::get<std::int64_t>(tree->variables()[2].initial) == 3);
  CHECK(std::get<bool>(tree->variables()[3].initial));
}

TEST_CASE("Panel node choice", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[choice id c label Mode var mode values [fast exact]]", "[[mode exact]]")) == HF_OK);
  const auto tree = registered(f);
  CHECK(tree->root().kind == panel::NodeKind::choice);
  CHECK(tree->root().values == std::vector<std::string>{"fast", "exact"});
}

TEST_CASE("Panel node table with cross-probe targets", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[table id t columns [Net Value] rows [[vdd 1.8] [gnd 0] [x #t]] "
                           "probes [[net vdd] [area top 0 0 10 20] []]]")) == HF_OK);
  const auto tree = registered(f);
  REQUIRE(tree->root().table != nullptr);
  const panel::Table& t = *tree->root().table;
  CHECK(t.columns == std::vector<std::string>{"Net", "Value"});
  REQUIRE(t.rows.size() == 3);
  CHECK(std::get<double>(t.rows[0][1]) == 1.8);
  CHECK(std::get<std::int64_t>(t.rows[1][1]) == 0);
  CHECK(std::get<bool>(t.rows[2][1]));
  REQUIRE(t.probes.size() == 3);
  CHECK(t.probes[0].kind == panel::Probe::Kind::net);
  CHECK(t.probes[0].name == "vdd");
  CHECK(t.probes[1].kind == panel::Probe::Kind::area);
  CHECK(t.probes[1].name == "top");
  CHECK(t.probes[1].y1 == 20);
  CHECK(t.probes[2].kind == panel::Probe::Kind::none);
}

TEST_CASE("Panel node image from RGBA pixels and from PNG bytes", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[column children [[image id a width 2 height 1 rgba \"\\x00\\x01\\x02\\xff\\x10\\x20\\x30\\x40\"] "
                           "[image id b png \"\\x89PNG\\x0d\\x0a\\x1a\\x0a\\x00\\x00\\x00\\x0dIHDR"
                           "\\x00\\x00\\x00\\x03\\x00\\x00\\x00\\x05\\x08\\x06\\x00\\x00\\x00\"]]]")) == HF_OK);
  const auto tree = registered(f);
  const panel::Image& rgba = *tree->find_node("a")->image;
  CHECK(rgba.format == panel::Image::Format::rgba);
  CHECK(rgba.width == 2);
  CHECK(rgba.data.size() == 8);
  CHECK(rgba.data[3] == '\xff');
  const panel::Image& png = *tree->find_node("b")->image;
  CHECK(png.format == panel::Image::Format::png);
  CHECK(png.width == 3);
  CHECK(png.height == 5);
}

TEST_CASE("Panel node plot", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[plot id p x-label Time x-unit ns y-label V y-unit V series "
                           "[[series name out x [0 1 2.5] y [0.0 1.8 nan]]]]")) == HF_OK);
  const auto tree = registered(f);
  const panel::Plot& plot = *tree->root().plot;
  CHECK(plot.x_unit == "ns");
  CHECK(plot.y_label == "V");
  REQUIRE(plot.series.size() == 1);
  CHECK(plot.series[0].name == "out");
  CHECK(plot.series[0].x == std::vector<double>{0.0, 1.0, 2.5});
  CHECK(plot.series[0].y.size() == 3);
}

TEST_CASE("Panel refusals: node set and keys", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  SECTION("canvas is not a node type (Q-PLUGIN-6)") {
    refused(f, panel_text("[canvas id c]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("unknown key") {
    refused(f, panel_text("[label text a colour red]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("key given twice") {
    refused(f, panel_text("[label text a text b]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("key without a value") {
    refused(f, panel_text("[label text]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("missing required key") {
    refused(f, "[panel id main]", HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("wrong head") {
    refused(f, "[dialog id main root [label]]", HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("empty panel id") {
    refused(f, "[panel id \"\" root [label]]", HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("wrong value kind") {
    refused(f, panel_text("[column spacing wide]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("negative spacing") {
    refused(f, panel_text("[column spacing -1]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("duplicate node id") {
    refused(f, panel_text("[column children [[label id a] [label id a]]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("text that is not UTF-8") {
    refused(f, panel_text("[label text \"\\xff\"]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("text with NUL") {
    refused(f, panel_text("[label text \"a\\x00b\"]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
}

TEST_CASE("Panel refusals: variables and bindings", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  SECTION("field bound to an undeclared variable") {
    refused(f, panel_text("[toggle var on]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("toggle bound to a string variable") {
    refused(f, panel_text("[toggle var on]", "[[on yes]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("number-field bound to a bool variable") {
    refused(f, panel_text("[number-field var on]", "[[on #f]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("variable declared twice") {
    refused(f, panel_text("[label]", "[[a 1] [a 2]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("variable name breaks the naming rule") {
    refused(f, panel_text("[label]", "[[Pitch 1]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("variable of kind list") {
    refused(f, panel_text("[label]", "[[a [1]]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("button without id") {
    refused(f, panel_text("[button title Go command go]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("button command uses an undeclared variable") {
    refused(f, panel_text("[button id b title Go command \"viafix::stitch -pitch $pitch\"]"), HF_E_INVALID_ARG,
            codes::kMalformed);
  }
  SECTION("choice whose variable is not one of its values") {
    refused(f, panel_text("[choice var mode values [a b]]", "[[mode c]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("choice value listed twice") {
    refused(f, panel_text("[choice var mode values [a a]]", "[[mode a]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
}

TEST_CASE("Panel refusals: tables, images and plots", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  SECTION("table row of another width") {
    refused(f, panel_text("[table columns [a b] rows [[1 2] [3]]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("table without columns") {
    refused(f, panel_text("[table columns [] rows []]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("table cell that is a list") {
    refused(f, panel_text("[table columns [a] rows [[[1]]]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("probes not one per row") {
    refused(f, panel_text("[table columns [a] rows [[1] [2]] probes [[]]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("malformed probe") {
    refused(f, panel_text("[table columns [a] rows [[1]] probes [[area top 0 0]]]"), HF_E_INVALID_ARG,
            codes::kMalformed);
  }
  SECTION("probe area with swapped corners") {
    refused(f, panel_text("[table columns [a] rows [[1]] probes [[area top 10 0 0 5]]]"), HF_E_INVALID_ARG,
            codes::kMalformed);
  }
  SECTION("rgba bytes not width * height * 4") {
    refused(f, panel_text("[image width 2 height 2 rgba \"abc\"]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("image width zero") {
    refused(f, panel_text("[image width 0 height 2 rgba \"\"]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("png together with rgba keys") {
    refused(f, panel_text("[image width 1 height 1 png \"x\"]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("png bytes without a PNG header") {
    refused(f, panel_text("[image png \"GIF89a not a png file at all\"]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("plot series with more x than y") {
    refused(f, panel_text("[plot series [[series x [1 2] y [1]]]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
  SECTION("plot point that is not a number") {
    refused(f, panel_text("[plot series [[series x [a] y [1]]]]"), HF_E_INVALID_ARG, codes::kMalformed);
  }
}

TEST_CASE("Panel refusals: values that break the ABI rules", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  SECTION("null value") {
    CHECK(hefesto::plugin::panel::register_from_value(f.registry, *f.slot, nullptr) == HF_E_INVALID_ARG);
    CHECK(f.last_code() == codes::kMalformed);
  }
  SECTION("struct_size too small") {
    ValueText v = PanelFixture::parse(panel_text("[label]"));
    hf_value root = *v.root();
    root.struct_size = 4;
    v.set_root(root);
    CHECK(f.reg(v) == HF_E_INVALID_ARG);
    CHECK(f.last_code() == codes::kMalformed);
  }
  SECTION("list with a null items pointer and a count") {
    ValueText v = PanelFixture::parse(panel_text("[label]"));
    hf_value root = *v.root();
    root.items = nullptr;
    v.set_root(root);
    CHECK(f.reg(v) == HF_E_INVALID_ARG);
  }
  SECTION("string with a null pointer and a length") {
    ValueText v;
    hf_value id = ValueText::make(HF_VALUE_STRING);
    id.s = hf_str{nullptr, 3};
    v.set_root(v.list({v.str("panel"), v.str("id"), id, v.str("root"), v.list({v.str("label")})}));
    CHECK(f.reg(v) == HF_E_INVALID_ARG);
    CHECK(f.last_code() == codes::kMalformed);
  }
  SECTION("list items carrying different struct_size values") {
    ValueText v;
    std::vector<hf_value> items{v.str("panel"), v.str("id"), v.str("main"), v.str("root"), v.list({v.str("label")})};
    items[2].struct_size = 8;  // the first item's size is the stride
    v.set_root(v.list(items));
    CHECK(f.reg(v) == HF_E_INVALID_ARG);
  }
}

TEST_CASE("Panel registration checks", "[cap:plugin-api][req:Plugin input limits]") {
  PanelFixture f{GENERATE(true, false)};
  SECTION("outside init") {
    f.slot->in_init = false;
    CHECK(f.reg(panel_text("[label]")) == HF_E_STATE);
    CHECK(f.last_code() == hefesto::plugin::codes::kRegOutsideInit);
  }
  SECTION("undeclared extension kind") {
    f.slot->declared = {};
    CHECK(f.reg(panel_text("[label]")) == HF_E_UNDECLARED);
    CHECK(f.last_code() == hefesto::plugin::codes::kRegUndeclared);
  }
  SECTION("the same panel id twice") {
    REQUIRE(f.reg(panel_text("[label]")) == HF_OK);
    CHECK(f.reg(panel_text("[label]")) == HF_E_INVALID_ARG);
    CHECK(f.last_code() == codes::kMalformed);
    CHECK(f.registry.count("org.example.viafix") == 1);
  }
  SECTION("unbound slot") {
    const ValueText v = PanelFixture::parse(panel_text("[label]"));
    CHECK(hefesto::plugin::panel::register_from_value(*f.slot, v.root()) == HF_E_STATE);
    hefesto::plugin::panel::bind(*f.slot, &f.registry);
    CHECK(hefesto::plugin::panel::register_from_value(*f.slot, v.root()) == HF_OK);
    hefesto::plugin::panel::bind(*f.slot, nullptr);
    CHECK(hefesto::plugin::panel::registry_of(*f.slot) == nullptr);
  }
}
