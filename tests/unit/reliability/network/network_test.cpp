// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Analysis networks (capability reliability-ir-drop, "Power-grid network
// extraction"; openspec/changes/m10-reliability tasks 4.1-4.3) and hook R1
// in extresist/network.
//
// Owner: NETWORK.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/extresist/network/network.hpp"
#include "hefesto/reliability/network/network.hpp"

namespace rel = hefesto::reliability;
namespace db = hefesto::db;
namespace extresist = hefesto::extresist;
using Catch::Approx;
using hefesto::test::rel::env;

#define EXTRACTION "[cap:reliability-ir-drop][req:Power-grid network extraction]"

namespace {

struct Box {
  const char* type;
  db::Rect rect;
};

std::unique_ptr<db::CellDef> cell(const std::vector<Box>& boxes) {
  auto c = std::make_unique<db::CellDef>("core", env().technology->plane_count());
  for (const Box& b : boxes) {
    REQUIRE(db::paint(*c, *env().technology, b.rect, env().type(b.type)).ok());
  }
  return c;
}

rel::BuildOptions options() {
  rel::BuildOptions o;
  o.technology = env().technology.get();
  o.style = &env().style;
  o.cif = env().cif ? &*env().cif : nullptr;
  o.um_per_unit = 0.01;
  return o;
}

/// A vertical VPWR metal1 strap of three abutting tiles of widths 400, 600
/// and 400 units, which stay three tiles (maximal horizontal strips); a
/// black-box port at the top end makes the last tile a resistor too.
std::unique_ptr<db::CellDef> strap() {
  return cell({{"metal1", db::Rect{0, 0, 400, 1000}}, {"metal1", db::Rect{0, 1000, 600, 2000}},
               {"metal1", db::Rect{0, 2000, 400, 3000}}});
}

rel::BlackBoxPort top_port() {
  return rel::BlackBoxPort{"u1/VPWR", db::Rect{100, 2900, 300, 3000}, env().type("metal1")};
}

}  // namespace

TEST_CASE("Reduction disabled", EXTRACTION) {
  auto c = strap();
  rel::BuildOptions o = options();
  o.black_boxes = {top_port()};
  auto net = rel::build_network(*c, rel::NetStart{"VPWR", db::Point{200, 50}, env().type("metal1")}, o);
  if (!net.ok()) {
    FAIL(net.error().text);
  }
  const rel::AnalysisNetwork& n = net.value();
  REQUIRE(n.resistors.size() == 3);
  std::vector<double> widths;
  for (const rel::AnalysisResistor& r : n.resistors) {
    CHECK_FALSE(r.cut);
    widths.push_back(r.width_um);
  }
  std::sort(widths.begin(), widths.end());
  CHECK(widths == std::vector<double>{4.0, 4.0, 6.0});
  for (std::size_t k = 0; k < n.nodes.size(); ++k) {
    CHECK(n.nodes[k].name == "VPWR.n" + std::to_string(k));
  }
}

TEST_CASE("Resistor rectangles recorded", EXTRACTION) {
  // The scenario's two tiles abut vertically here: Magic's planes merge
  // horizontally abutting tiles of one type and height into one tile.
  auto c = strap();
  rel::BuildOptions o = options();
  o.black_boxes = {top_port()};
  auto net = rel::build_network(*c, rel::NetStart{"VPWR", db::Point{200, 50}, env().type("metal1")}, o);
  REQUIRE(net.ok());
  std::vector<rel::RectUm> rects;
  for (const rel::AnalysisResistor& r : net.value().resistors) {
    REQUIRE(r.rect.has_value());
    rects.push_back(*r.rect);
  }
  const auto has = [&](rel::RectUm want) { return std::find(rects.begin(), rects.end(), want) != rects.end(); };
  CHECK(has(rel::RectUm{0, 0, 4, 10}));
  CHECK(has(rel::RectUm{0, 10, 6, 20}));
  CHECK(has(rel::RectUm{0, 20, 4, 30}));
}

TEST_CASE("hook R1 is inert when record_rectangles is clear", EXTRACTION) {
  // The same extresist construction with the flag clear and set: every
  // field but source_rect is identical, and the flag-clear network has none.
  const auto build = [](bool record) {
    auto c = strap();
    extresist::YankRequest req;
    req.area = db::Rect{198, 48, 202, 52};
    req.start_types = env().technology->connects_to(env().type("metal1"));
    auto geometry = extresist::yank_net(*c, *env().technology, req);
    REQUIRE(geometry.ok());
    extresist::BuildInput in;
    in.technology = env().technology.get();
    in.cif = env().cif ? &*env().cif : nullptr;
    in.start = db::Point{200, 50};
    in.driver = extresist::NetDriver{db::Point{200, 50}, env().type("metal1"), true};
    in.ports = {extresist::NetPort{"p", db::Rect{100, 2900, 300, 3000}, env().type("metal1"), true}};
    in.record_rectangles = record;
    auto net = extresist::build_network(geometry.value(), env().style, {}, in);
    REQUIRE(net.ok());
    for (const std::string& m : net.value().messages) {
      UNSCOPED_INFO("message: " << m);
    }
    return net.value();
  };
  const extresist::Network off = build(false);
  const extresist::Network on = build(true);
  REQUIRE(off.resistors.size() == on.resistors.size());
  REQUIRE_FALSE(off.resistors.empty());
  for (std::size_t i = 0; i < off.resistors.size(); ++i) {
    const auto& a = off.resistors[i];
    const auto& b = on.resistors[i];
    CHECK_FALSE(a.source_rect.has_value());
    CHECK(b.source_rect.has_value());
    CHECK((a.a == b.a && a.b == b.b && a.resistance == b.resistance && a.width == b.width &&
           a.centerline == b.centerline && a.type == b.type && a.status == b.status));
  }
  CHECK(off.nodes.size() == on.nodes.size());
  CHECK(off.messages == on.messages);
}

TEST_CASE("resistances are converted from milliohms to ohms in double precision", EXTRACTION) {
  extresist::Network n;
  n.nodes.resize(2);
  extresist::NetResistor r;
  r.a = 0;
  r.b = 1;
  r.resistance = static_cast<double>(static_cast<float>(123.456));
  r.width = 200;
  r.type = env().type("metal1");
  r.source_rect = db::Rect{0, 0, 100, 200};
  n.resistors.push_back(r);
  auto out = rel::to_analysis(n, "VDD", options());
  REQUIRE(out.ok());
  CHECK(out.value().resistors[0].ohms == static_cast<double>(static_cast<float>(123.456)) / 1000.0);
  CHECK(out.value().resistors[0].width_um == Approx(2.0));
  CHECK(out.value().resistors[0].rect == rel::RectUm{0, 0, 1, 2});
}

TEST_CASE("a contact resistor keeps its cut counts", EXTRACTION) {
  extresist::Network n;
  n.nodes.resize(2);
  extresist::NetResistor r;
  r.a = 0;
  r.b = 1;
  r.resistance = 5000;
  r.width = 2;       // nx
  r.centerline = 3;  // ny
  r.type = env().type("via1");
  n.resistors.push_back(r);
  auto out = rel::to_analysis(n, "VDD", options());
  REQUIRE(out.ok());
  CHECK(out.value().resistors[0].cut);
  CHECK(out.value().resistors[0].cuts_x == 2);
  CHECK(out.value().resistors[0].cuts_y == 3);
  CHECK(out.value().resistors[0].ohms == 5.0);
}

TEST_CASE("load points come from device terminals and black-box ports", EXTRACTION) {
  extresist::Network n;
  n.nodes.resize(3);
  n.nodes[2].location = db::Point{150, 2950};
  extresist::NetDevice layout;
  layout.terminals = {extresist::kNoNode, extresist::kNoNode, 0, 1};  // gate, substrate, S/D
  n.devices.push_back(layout);
  n.input_devices = {0};
  rel::BuildOptions o = options();
  extresist::NetDevice named;
  named.name = "M1";
  o.devices.devices = {named};
  o.black_boxes = {top_port()};
  auto out = rel::to_analysis(n, "VDD", o);
  REQUIRE(out.ok());
  const auto& loads = out.value().loads;
  REQUIRE(loads.size() == 3);
  CHECK((loads[0].device == "M1" && loads[0].node == 0 && !loads[0].black_box));
  CHECK((loads[1].device == "M1" && loads[1].node == 1));
  CHECK((loads[2].device == "u1/VPWR" && loads[2].node == 2 && loads[2].black_box));
}

TEST_CASE("a network over the limits fails with REL-LIMIT-006", "[cap:reliability-ir-drop][req:Reliability input limits]") {
  extresist::Network n;
  n.nodes.resize(3);
  rel::BuildOptions o = options();
  o.limits.network_nodes = 2;
  auto out = rel::to_analysis(n, "VDD", o);
  REQUIRE_FALSE(out.ok());
  CHECK(out.error().code == "REL-LIMIT-006");
}

TEST_CASE("no geometry at the start point fails with REL-NET-001", EXTRACTION) {
  auto c = strap();
  auto net = rel::build_network(*c, rel::NetStart{"VPWR", db::Point{5000, 5000}, env().type("metal1")}, options());
  REQUIRE_FALSE(net.ok());
  CHECK(net.error().code == "REL-NET-001");
}

TEST_CASE("the network cache is keyed by cell, net, digest and style and dropped on an edit", EXTRACTION) {
  rel::NetworkCache cache;
  auto network = std::make_shared<rel::AnalysisNetwork>();
  network->net = "VDD";
  const rel::NetworkKey key{"core", "VDD", "sha-1", "rel"};
  cache.put(key, network);
  CHECK(cache.find(key) == network);
  CHECK(cache.find(rel::NetworkKey{"core", "VDD", "sha-2", "rel"}) == nullptr);   // saved after an edit
  CHECK(cache.find(rel::NetworkKey{"core", "VDD", "sha-1", "other"}) == nullptr);  // another extract style
  cache.put(rel::NetworkKey{"other", "VDD", "sha-1", "rel"}, network);
  cache.invalidate_cell("core");  // an edit of `core`
  CHECK(cache.find(key) == nullptr);
  CHECK(cache.size() == 1);
  cache.clear();
  CHECK(cache.size() == 0);
}

TEST_CASE("the net's capacitance is distributed over the nodes by their area",
          "[cap:reliability-ir-drop][req:Dynamic analysis]") {
  extresist::Network n;
  n.nodes.resize(3);
  n.nodes[0].cap = 100.0;  // before reduce() `cap` is the node's area
  n.nodes[1].cap = 300.0;
  rel::BuildOptions o = options();
  o.net_cap_f = 4e-15;
  auto out = rel::to_analysis(n, "VDD", o);
  REQUIRE(out.ok());
  CHECK(out.value().nodes[0].cap_f == Approx(1e-15));
  CHECK(out.value().nodes[1].cap_f == Approx(3e-15));
  CHECK(out.value().nodes[2].cap_f == 0.0);
  o.net_cap_f = 0.0;
  CHECK(rel::to_analysis(n, "VDD", o).value().nodes[1].cap_f == 0.0);
  // The strap's own construction gives every node an area.
  auto c = strap();
  rel::BuildOptions built_options = options();
  built_options.black_boxes = {top_port()};
  built_options.net_cap_f = 5e-15;
  auto built = rel::build_network(*c, rel::NetStart{"VPWR", db::Point{200, 50}, env().type("metal1")}, built_options);
  REQUIRE(built.ok());
  double total = 0.0;
  for (const rel::AnalysisNode& node : built.value().nodes) {
    total += node.cap_f;
  }
  CHECK(total == Approx(5e-15));
}
