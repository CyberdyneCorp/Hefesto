// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `.res.ext` resistors in render_with_map's name map (M9 R7, SIMLAYOUT;
// simulation-ui-and-crossprobe "Data feed to 3D overlays"): the netlister
// writes them as Magic does, without a width, and the map lists each one
// with its nodes, so simulation can attach the segment geometry it measures
// on the layout. The text stays render()'s, byte for byte. The cell is
// NL-RES-01's `wire` (restest), extracted and resistance-extracted in
// memory.
//
// Owner: SIMLAYOUT (M9 R7).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "../../extract/command/run_fixture.hpp"
#include "hefesto/netlist/name_map.hpp"
#include "hefesto/netlist/spice/spice.hpp"

namespace netlist = hefesto::netlist;
namespace spice = hefesto::netlist::spice;

using extcmd_test::read_source;
using extcmd_test::Session;

TEST_CASE("The name map lists the extresist resistors and the text stays render's",
          "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]") {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Session s(compat, true, "/w", read_source("tests/golden/NETLIST/cases/NL-RES-01/input/restest.tech"));
    s.load("wire", read_source("tests/golden/NETLIST/cases/NL-RES-01/input/wire.mag"));
    REQUIRE(s.run("extract all").ok());
    REQUIRE(s.run("extresist").ok());
    spice::SpiceSettings settings;
    settings.extresist = true;
    const auto mapped = spice::render_with_map(s.editor, s.files(), "wire", settings);
    REQUIRE(mapped.ok());
    const auto plain = spice::render(s.editor, s.files(), "wire", settings);
    REQUIRE(plain.ok());
    CHECK(mapped.value().text == plain.value());
    const std::vector<netlist::ResistorEntry> expected{{"R0", "", "out.t3", "out.t2"},
                                                       {"R1", "", "out.t1", "out.t3"},
                                                       {"R2", "", "out.t0", "out.t1"}};
    CHECK(mapped.value().names.resistors == expected);
    for (const netlist::ResistorEntry& r : expected) {
      CHECK(mapped.value().text.find(r.netlist_name + " " + r.node1 + " " + r.node2 + " ") != std::string::npos);
    }
    for (const netlist::ResistorEntry& r : expected) {  // no width on the resistor lines, as Magic
      const std::size_t at = mapped.value().text.find("\n" + r.netlist_name + " ");
      REQUIRE(at != std::string::npos);
      const std::string line = mapped.value().text.substr(at + 1, mapped.value().text.find('\n', at + 1) - at - 1);
      CHECK(line.find("w=") == std::string::npos);
    }
    // Without `extresist on` there are none.
    settings.extresist = false;
    const auto off = spice::render_with_map(s.editor, s.files(), "wire", settings);
    REQUIRE(off.ok());
    CHECK(off.value().names.resistors.empty());
  }
}
