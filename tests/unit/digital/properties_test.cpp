// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The HEFESTO_BLOCK_SUPPLY and HEFESTO_BLOCK_STALE value codec (Q-DIGITAL-15;
// hefesto/digital/block/properties.hpp).
//
// Owner: SCAFFOLD (BLOCK).

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/digital/block/properties.hpp"

namespace digital = hefesto::digital;

TEST_CASE("supply maps encode as a Tcl list of {instance {pin net ...}}",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  digital::SupplyMaps maps;
  maps["u_spm"] = {{"VPWR", "vdda1"}, {"VGND", "vssa1"}};
  maps["u_ctl 2"] = {{"vccd1", "net with space"}};
  maps["u_empty"] = {};
  const std::string text = digital::encode_supply_maps(maps);
  CHECK(text == "{{u_ctl 2} {vccd1 {net with space}}} {u_spm {VGND vssa1 VPWR vdda1}}");
  auto back = digital::decode_supply_maps(text);
  REQUIRE(back.ok());
  maps.erase("u_empty");
  CHECK(back.value() == maps);
  CHECK(digital::encode_supply_maps({}).empty());
}

TEST_CASE("a malformed supply property is refused naming it", "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  for (const std::string bad : {"{u_spm {VPWR}}", "{a b c}", "{unbalanced"}) {
    INFO(bad);
    auto out = digital::decode_supply_maps(bad);
    REQUIRE_FALSE(out.ok());
    CHECK(out.error().code == "DIGITAL-BLOCK-002");
    CHECK(out.error().text.find("HEFESTO_BLOCK_SUPPLY") != std::string::npos);
  }
}

TEST_CASE("stale instances encode as a sorted Tcl list", "[cap:digital-flow-block-import][req:Block update]") {
  const digital::StaleInstances stale{"u_spm_1", "u_spm", "odd name"};
  const std::string text = digital::encode_stale(stale);
  CHECK(text == "{odd name} u_spm u_spm_1");
  auto back = digital::decode_stale(text);
  REQUIRE(back.ok());
  CHECK(back.value() == stale);
}

TEST_CASE("an oversized stale property hits the Q-DIGITAL-18 limit",
          "[cap:digital-flow-block-import][req:Block import input limits]") {
  const std::string big(64, 'a');
  auto out = digital::decode_stale(big, 16);
  REQUIRE_FALSE(out.ok());
  CHECK(out.error().code == "DIGITAL-BLOCK-018");
  CHECK(out.error().text.find("16 bytes") != std::string::npos);
}
