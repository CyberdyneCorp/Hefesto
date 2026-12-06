// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Pin and power-pin items (openspec/changes/m13-tapeout-signoff tasks.md
// 11.1, 11.2; design D10, Q-TAPEOUT-69), with a replay of
// TAPEOUT-SIGNOFF-08's tt pin_check and power_pin_check verdicts.
//
// Owner: PINS.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/pins/pins.hpp"

namespace so = hefesto::tapeout::signoff;
namespace fs = std::filesystem;

namespace {

const fs::path kCase = fs::path(HEFESTO_SOURCE_DIR) / "tests/golden/TAPEOUT/TAPEOUT-SIGNOFF-08/input";

so::ChecklistProfile tt_profile() {
  so::ChecklistProfile p;
  p.id = "tinytapeout-sky130A";
  p.pdk.family = "sky130";
  p.layers.pin_layers = {"met4"};
  p.layers.power_pins = {"VGND", "VDPWR"};
  p.pin_template = "template.def";
  return p;
}

constexpr std::string_view kDef = R"(VERSION 5.8 ;
DESIGN t ;
UNITS DISTANCE MICRONS 1000 ;
PINS 2 ;
    - a + NET a + DIRECTION INPUT + USE SIGNAL
      + PORT
        + LAYER met4 ( -150 -500 ) ( 150 500 )
        + PLACED ( 1000 2000 ) N ;
    - b + NET b + DIRECTION INPUT + USE SIGNAL
      + PORT
        + LAYER met4 ( -150 -500 ) ( 150 500 )
        + PLACED ( 5000 2000 ) S ;
END PINS
END DESIGN
)";

constexpr std::string_view kLef = R"(VERSION 5.7 ;
MACRO t
  PIN a
    USE SIGNAL ;
    PORT
      LAYER met4 ;
        RECT 0.850 1.500 1.150 2.500 ;
    END
  END a
  PIN b
    USE SIGNAL ;
    PORT
      LAYER met4 ;
        RECT 4.850 1.500 5.150 2.500 ;
    END
  END b
  PIN extra
    USE SIGNAL ;
    PORT
      LAYER met2 ;
        RECT 0 0 1 1 ;
    END
  END extra
  PIN VGND
    USE GROUND ;
    PORT
      LAYER met4 ;
        RECT 0 0 1 1 ;
    END
  END VGND
END t
)";

bool has(const so::ItemResult& item, std::string_view text) {
  for (const auto& m : item.messages) {
    if (m.text.find(text) != std::string::npos) {
      return true;
    }
  }
  return false;
}

}  // namespace

TEST_CASE("TAPEOUT-SIGNOFF-08 replay: missing and moved template pins",
          "[cap:tapeout-signoff-checklist][req:Pin and power-pin checks]") {
  if (!fs::exists(kCase / "template.def")) {
    SKIP("TAPEOUT-SIGNOFF-08 not generated");
  }
  hefesto::platform::LocalFileSystem files;
  const so::PinInputs inputs{kCase / "template.def", kCase / "tt_um_pins.lef", kCase / "tt_um_pins.v"};
  const auto pins = so::check_pins(files, tt_profile(), inputs);
  CHECK(pins.result == so::Result::fail);
  CHECK(has(pins, "Pin uo_out[0] not found in tt_um_pins.lef"));
  CHECK(has(pins, "Port ui_in[0] has different dimensions in tt_um_pins.lef and template.def"));
  CHECK(pins.messages.size() == 2);  // VGND and VDPWR are power pins, not extra pins
}

TEST_CASE("Missing USE GROUND", "[cap:tapeout-signoff-checklist][req:Pin and power-pin checks]") {
  if (!fs::exists(kCase / "tt_um_pins.lef")) {
    SKIP("TAPEOUT-SIGNOFF-08 not generated");
  }
  hefesto::platform::LocalFileSystem files;
  const so::PinInputs inputs{kCase / "template.def", kCase / "tt_um_pins.lef", kCase / "tt_um_pins.v"};
  const auto power = so::check_power_pins(files, tt_profile(), inputs);
  CHECK(power.result == so::Result::fail);
  REQUIRE(power.messages.size() == 1);
  CHECK(power.messages.front().text == "VGND does not have a corresponding 'USE GROUND ;'");
  CHECK(power.messages.front().code == "TAPEOUT-SIGNOFF-459");
}

TEST_CASE("template pins on placed and rotated DEF pins, extra pins and pin layers",
          "[cap:tapeout-signoff-checklist][req:Pin and power-pin checks]") {
  hefesto::platform::MemoryFileSystem files;
  REQUIRE(files.write_atomic("/t.def", std::string{kDef}).ok());
  REQUIRE(files.write_atomic("/t.lef", std::string{kLef}).ok());
  auto def = so::read_def_pins(files, "/t.def");
  REQUIRE(def.ok());
  REQUIRE(def.value().size() == 2);
  CHECK(def.value()[1].shapes.front() == so::PinShape{"met4", 4850, 1500, 5150, 2500});  // S: rotated 180
  const auto item = so::check_pins(files, tt_profile(), so::PinInputs{"/t.def", "/t.lef", std::nullopt});
  CHECK(item.result == so::Result::fail);
  CHECK(has(item, "Extra pin extra in t.lef is not in the template"));
  CHECK(has(item, "Pin extra has a shape on met2, not an allowed pin layer"));
  CHECK_FALSE(has(item, "Pin a"));
  CHECK_FALSE(has(item, "Port b"));
}

TEST_CASE("missing pin inputs follow Q-TAPEOUT-69", "[cap:tapeout-signoff-checklist][req:Results from other capabilities]") {
  hefesto::platform::MemoryFileSystem files;
  auto profile = tt_profile();
  const auto no_lef = so::check_pins(files, profile, so::PinInputs{"/t.def", std::nullopt, std::nullopt});
  CHECK(no_lef.result == so::Result::fail);
  CHECK(no_lef.messages.front().text.starts_with("required file not provided"));
  const auto no_verilog = so::check_power_pins(files, profile, so::PinInputs{std::nullopt, "/t.lef", std::nullopt});
  CHECK(no_verilog.result == so::Result::fail);
  CHECK(no_verilog.messages.front().text == "required file not provided: Verilog (-verilog)");
  CHECK(so::check_pins(files, profile, so::PinInputs{}).result == so::Result::not_applicable);
  profile.layers.power_pins.clear();
  CHECK(so::check_power_pins(files, profile, so::PinInputs{}).result == so::Result::not_applicable);
  CHECK(so::check_pins(files, profile, so::PinInputs{"/none.def", "/none.lef", std::nullopt}).messages.front().code ==
        "TAPEOUT-SIGNOFF-452");
}

TEST_CASE("a LEF RECT with a MASK number reads its four coordinates",
          "[cap:tapeout-signoff-checklist][req:Pin and power-pin checks]") {
  hefesto::platform::MemoryFileSystem files;
  REQUIRE(files.write_atomic("/m.lef", "MACRO t\n  PIN a\n    PORT\n      LAYER met4 ;\n"
                                       "        RECT MASK 2 0.850 1.500 1.150 2.500 ;\n    END\n  END a\nEND t\n")
              .ok());
  auto pins = so::read_lef_pins(files, "/m.lef");
  REQUIRE(pins.ok());
  REQUIRE(pins.value().size() == 1);
  REQUIRE(pins.value()[0].shapes.size() == 1);
  CHECK(pins.value()[0].shapes[0] == so::PinShape{"met4", 850, 1500, 1150, 2500});
}

TEST_CASE("pin inputs over a limit are refused", "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  // Q-TAPEOUT-244: more pins and pin shapes than kMaxPinRecords.
  std::string def = "UNITS DISTANCE MICRONS 1000 ;\nPINS 1 ;\n";
  def.reserve(def.size() + (so::kMaxPinRecords + 1) * 6);
  for (std::size_t i = 0; i <= so::kMaxPinRecords; ++i) {
    def += "- a ;\n";
  }
  hefesto::platform::MemoryFileSystem files;
  REQUIRE(files.write_atomic("/flood.def", def).ok());
  auto flood = so::read_def_pins(files, "/flood.def");
  REQUIRE_FALSE(flood.ok());
  CHECK(flood.error().code == "TAPEOUT-SIGNOFF-460");
  // A file larger than kMaxPinFileBytes is refused before it is read.
  const fs::path big = fs::temp_directory_path() / "hefesto-pins-big.lef";
  {
    std::ofstream out(big, std::ios::binary);
    out.seekp(static_cast<std::streamoff>(so::kMaxPinFileBytes));  // sparse
    out.put('\n');
  }
  hefesto::platform::LocalFileSystem local;
  auto refused = so::read_lef_pins(local, big);
  fs::remove(big);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "TAPEOUT-SIGNOFF-460");
}
