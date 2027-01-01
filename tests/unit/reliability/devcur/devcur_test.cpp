// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Device-current maps (capability reliability-ir-drop, "Load current
// sources", "Reliability input limits"; openspec/changes/m10-reliability
// task 7.1): the reader with its limit, lookup by model, the vectors of a
// device instance and the "save currents" list, on a hand-written map.
//
// Owner: DEVCUR.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/reliability/devcur/devcur.hpp"

namespace rel = hefesto::reliability;

#define LOADS "[cap:reliability-ir-drop][req:Load current sources]"
#define LIMITS "[cap:reliability-ir-drop][req:Reliability input limits]"

namespace {

const char* const kMap = R"({
  "schema": 1,
  "pdk": "sky130A",
  "devices": {
    "sky130_fd_pr__nfet_01v8": {
      "element": "msky130_fd_pr__nfet_01v8",
      "terminals": {
        "d": {"vector": "@m.{inst}.{element}[id]", "sign": "into"},
        "s": {"vector": "@m.{inst}.{element}[is]", "sign": "into"}
      }
    },
    "res_out": {"terminals": {"t1": {"vector": "@r.{inst}[i]", "sign": "out"}}}
  }
})";

rel::DeviceCurrentMap parsed() {
  auto map = rel::parse_device_current_map(kMap);
  REQUIRE(map.ok());
  return map.value();
}

}  // namespace

TEST_CASE("a hand-written device-current map is read and looked up by model", LOADS) {
  const rel::DeviceCurrentMap map = parsed();
  CHECK(map.pdk == "sky130A");
  const rel::DeviceCurrentEntry* nfet = map.find("sky130_fd_pr__nfet_01v8");
  REQUIRE(nfet != nullptr);
  CHECK(nfet->terminals.at("d").sign == 1.0);
  CHECK(map.find("res_out")->terminals.at("t1").sign == -1.0);
  CHECK(map.find("sky130_fd_pr__pfet_01v8") == nullptr);  // not in the map: no saved current
  CHECK(map.find("SKY130_FD_PR__NFET_01V8") == nullptr);  // models match exactly
}

TEST_CASE("the vectors of a device instance expand the map's templates in lower case", LOADS) {
  const rel::DeviceCurrentMap map = parsed();
  const rel::DeviceCurrentEntry& nfet = *map.find("sky130_fd_pr__nfet_01v8");
  CHECK(rel::terminal_vector(nfet, "d", "xdut.X0") == "@m.xdut.x0.msky130_fd_pr__nfet_01v8[id]");
  CHECK(rel::terminal_vector(nfet, "s", "xdut.X0") == "@m.xdut.x0.msky130_fd_pr__nfet_01v8[is]");
  CHECK_FALSE(rel::terminal_vector(nfet, "g", "xdut.X0").has_value());
}

TEST_CASE("save currents saves exactly the vectors the map names", LOADS) {
  const rel::DeviceCurrentMap map = parsed();
  const std::vector<rel::DeviceInstance> devices{{"xdut.x1", "sky130_fd_pr__nfet_01v8"},
                                                 {"xdut.x0", "sky130_fd_pr__nfet_01v8"},
                                                 {"xdut.x0", "sky130_fd_pr__nfet_01v8"},
                                                 {"xdut.x9", "unmapped_model"},
                                                 {"xdut.r1", "res_out"}};
  CHECK(rel::saved_current_vectors(map, devices) ==
        std::vector<std::string>{"@m.xdut.x0.msky130_fd_pr__nfet_01v8[id]", "@m.xdut.x0.msky130_fd_pr__nfet_01v8[is]",
                                 "@m.xdut.x1.msky130_fd_pr__nfet_01v8[id]", "@m.xdut.x1.msky130_fd_pr__nfet_01v8[is]",
                                 "@r.xdut.r1[i]"});
}

TEST_CASE("malformed device-current maps are refused with REL-DEVCUR-001", LOADS) {
  for (const char* text : {"{", "[]", R"({"schema": 2, "devices": {}})", R"({"schema": 1})",
                           R"({"schema": 1, "devices": {}, "extra": 1})",
                           R"({"schema": 1, "devices": {"m": {"terminals": {}}}})",
                           R"({"schema": 1, "devices": {"m": {"terminals": {"d": {"vector": ""}}}}})",
                           R"({"schema": 1, "devices": {"m": {"terminals": {"d": {"vector": "v", "sign": "up"}}}}})",
                           R"({"schema": 1, "devices": {"m": {"terminals": {"d": {"vector": "v", "x": 1}}}}})"}) {
    INFO(text);
    auto map = rel::parse_device_current_map(text);
    REQUIRE_FALSE(map.ok());
    CHECK(map.error().code == "REL-DEVCUR-001");
  }
}

TEST_CASE("a device-current map above 1 MiB is not read", LIMITS) {
  const std::string text = std::string(rel::Limits{}.device_map_bytes + 1, ' ');
  auto map = rel::parse_device_current_map(text);
  REQUIRE_FALSE(map.ok());
  CHECK(map.error().code == "REL-LIMIT-002");
  CHECK(map.error().text.find("1048576") != std::string::npos);
}

TEST_CASE("every bundled device-current map reads, with opposite signs for source and drain", LOADS) {
  CHECK(rel::bundled_device_map_pdks() == std::vector<std::string_view>{"gf180mcuA", "gf180mcuB", "gf180mcuC",
                                                                        "gf180mcuD", "sg13g2", "sky130A", "sky130B"});
  CHECK_FALSE(rel::bundled_device_map("scmos").has_value());
  for (const std::string_view pdk : rel::bundled_device_map_pdks()) {
    INFO(pdk);
    const auto map = rel::parse_device_current_map(*rel::bundled_device_map(pdk));
    REQUIRE(map.ok());
    CHECK(map.value().pdk == pdk);
    CHECK_FALSE(map.value().devices.empty());
    for (const auto& [model, entry] : map.value().devices) {
      INFO(model);
      const bool p_channel = model.find("pfet") != std::string::npos || model.find("pmos") != std::string::npos;
      CHECK(entry.terminals.at("d").sign == (p_channel ? -1.0 : 1.0));
      CHECK(entry.terminals.at("s").sign == (p_channel ? 1.0 : -1.0));
    }
  }
  const auto sky = rel::parse_device_current_map(*rel::bundled_device_map("sky130A"));
  CHECK(rel::terminal_vector(*sky.value().find("sky130_fd_pr__nfet_01v8"), "s", "xdut.X0") ==
        "@m.xdut.x0.msky130_fd_pr__nfet_01v8[id]");
}
