// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Schematic symbols for blocks (tasks.md 12.3; digital-flow-mixed-signal
// "Schematic symbols for blocks"; golden DF-MS-06): pin sides, groups in
// port index order, contiguous bus pins, the netlist template in black-box
// order, and `block symbol`. Native: the same with magic-compat ON and OFF
// (design D5).
// Owner: MIXED.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/digital/export/symbol.hpp"
#include "place/place_fixture.hpp"

namespace macro = hefesto::digital::macro;
namespace db = hefesto::db;
using hefesto::digital::test::PlaceSession;
using macro::PinSide;
using macro::SymbolPin;

namespace {

macro::Port port(std::string name, std::uint32_t index, db::PortClass c, db::PortUse use = db::PortUse::signal) {
  return macro::Port{std::move(name), index, c, use, db::Rect{0, 0, 10, 10}, hefesto::tech::kSpace};
}

}  // namespace

TEST_CASE("Bus pin on a symbol", "[cap:digital-flow-mixed-signal][req:Schematic symbols for blocks]") {
  std::vector<macro::Port> ports;
  for (std::uint32_t i = 0; i < 8; ++i) {
    ports.push_back(port("data[" + std::to_string(i) + "]", i + 1, db::PortClass::input));
  }
  ports.push_back(port("y", 9, db::PortClass::output));
  const auto symbol = macro::make_symbol("blk", ports);
  CHECK(symbol.pins == std::vector<SymbolPin>{{"data[7:0]", PinSide::left, true}, {"y", PinSide::right, false}});
  CHECK(symbol.netlist_template ==
        "X@name @data[0] @data[1] @data[2] @data[3] @data[4] @data[5] @data[6] @data[7] @y blk");
}

TEST_CASE("Symbol pin sides, group order, split buses and the black-box call order (DF-MS-06)",
          "[cap:digital-flow-mixed-signal][req:Schematic symbols for blocks]") {
  const std::vector<macro::Port> ports = {
      port("vss", 1, db::PortClass::bidirectional, db::PortUse::ground),
      port("io", 2, db::PortClass::bidirectional),
      port("en", 3, db::PortClass::input),
      port("vref", 4, db::PortClass::input, db::PortUse::analog),
      port("vdd", 5, db::PortClass::bidirectional, db::PortUse::power),
      port("d<2>", 6, db::PortClass::output),
      port("q", 7, db::PortClass::output),
      port("d<0>", 8, db::PortClass::output),  // d<0>, d<2>: not contiguous, individual pins
      port("t", 9, db::PortClass::tristate),
      port("vdd2", 10, db::PortClass::bidirectional, db::PortUse::power),
  };
  const auto symbol = macro::make_symbol("ldo", ports, {"vdd", "vdd2", "vss", "en", "vref", "io", "q", "d<2>", "d<0>", "t"});
  CHECK(symbol.pins == std::vector<SymbolPin>{{"en", PinSide::left, false},
                                              {"d<2>", PinSide::right, false},
                                              {"q", PinSide::right, false},
                                              {"d<0>", PinSide::right, false},
                                              {"io", PinSide::right, false},    // inouts and analog below the outputs
                                              {"vref", PinSide::right, false},  // analog, though its class is input
                                              {"t", PinSide::right, false},     // tristate output
                                              {"vdd", PinSide::top, false},
                                              {"vdd2", PinSide::top, false},
                                              {"vss", PinSide::bottom, false}});
  CHECK(symbol.netlist_template == "X@name @vdd @vdd2 @vss @en @vref @io @q @d<2> @d<0> @t ldo");
  CHECK(macro::pin_side_name(PinSide::bottom) == "bottom");
}

TEST_CASE("block symbol of a stored block", "[cap:digital-flow-mixed-signal][req:Schematic symbols for blocks]") {
  for (const bool compat : {true, false}) {
    PlaceSession s{compat};
    s.manifest("spm");
    (void)s.block("spm", db::Rect{0, 0, 1000, 1000}, hefesto::digital::test::spm_ports());
    const auto r = s.run("block symbol spm");
    INFO(hefesto::digital::test::texts(r));
    REQUIRE(r.ok());
    // No netlist or LEF view stored: the call follows port index order.
    CHECK(r.value.to_string() == "pins {{a right} {VPWR top} {VGND bottom}} template {X@name @VPWR @VGND @a spm}");
    CHECK_FALSE(s.run("block symbol nope").ok());
  }
}
