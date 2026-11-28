// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Values the hierarchical writer computes unlike the flat one (task 17.4,
// NETLIST-PDK-*):
// - The SI value of a device perimeter parameter (`p` / `p0`): Magic's flat
//   writer scales it by 1e-12 (ext2spice.c:2297-2299, Q-NETLIST-19 (a),
//   compat), its hierarchical writer by 1e-6 in both modes
//   (ext2hier.c:305-307). Regression: the hierarchical sections took the
//   flat factor, so the gf180mcu antenna diodes read `pj=1.86p` where Magic
//   writes `pj=1.86u` (the device values of the captured
//   gf180mcu_fd_sc_mcu7t5v0__antenna.ext).
// - A modeled resistor's w/l (spcHierOutputResistor, ext2hier.c:566-577):
//   w is rounded to a float before scaling, so sky130 probec_p_8's
//   w=-1123705434 reads `w=-5618.52734k` in hierarchical output and
//   `w=-5618.52686k` in flat output (the captured NETLIST-PDK-sky130 files);
//   in scale mode the hierarchical writer truncates w and l to integers
//   with magic-compat ON and writes `%g` with it OFF (Q-NETLIST-19 (b));
//   with `resistor tee on` each half has l/2.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "spice_fixture.hpp"

using namespace spice_test;

namespace {

constexpr const char* kCell =
    "timestamp 0\nversion 8.3\ntech nltest\nstyle nltest\nscale 1000 1 0.5\nresistclasses 1000 5000 100\n"
    "parameters dn a=area p=pj\n"
    "port \"I\" 1 28 162 95 542 metal1\n"
    "port \"VPW\" 2 10 -50 110 50 metal1\n"
    "node \"I\" 0 0 28 162 metal1 0 0 0 0 0 0\n"
    "node \"VPW\" 0 0 10 -50 metal1 0 0 0 0 0 0\n"
    "device diode dn 36 118 37 119 a=8208 p=372 \"VPW\" 0 0 \"I\" 138 0\n";

constexpr const char* kResistor =
    "timestamp 0\nversion 8.3\ntech nltest\nstyle nltest\nscale 1000 1 500000\nresistclasses 1000 5000 100\n"
    "port \"A\" 1 0 0 1 1 poly\n"
    "port \"B\" 2 10 0 11 1 poly\n"
    "node \"A\" 0 0 0 0 poly 0 0 0 0 0 0\n"
    "node \"B\" 0 0 10 0 poly 0 0 0 0 0 0\n"
    "node \"R\" 0 0 5 0 poly 0 0 0 0 0 0\n"
    "device devres rppd 872 575 873 576 240 -1123705434 \"None\" \"R\" 0 0 \"A\" 140 0 \"B\" 60 0\n";

constexpr const char* kScaled =
    "timestamp 0\nversion 8.3\ntech nltest\nstyle nltest\nscale 1000 1 0.5\nresistclasses 1000 5000 100\n"
    "port \"A\" 1 0 0 1 1 poly\n"
    "port \"B\" 2 10 0 11 1 poly\n"
    "node \"A\" 0 0 0 0 poly 0 0 0 0 0 0\n"
    "node \"B\" 0 0 10 0 poly 0 0 0 0 0 0\n"
    "node \"R\" 0 0 5 0 poly 0 0 0 0 0 0\n"
    "device devres rppd 0 0 1 1 25 7 \"None\" \"R\" 0 0 \"A\" 2 0 \"B\" 2 0\n";

struct DiodeCase : Session {
  explicit DiodeCase(bool magic_compat, std::string_view grid = {}) {
    write("nltest.tech", golden("NL-FLAT-06/input/nltest.tech"));
    write("antenna.ext", kCell);
    write("res.ext", kResistor);
    write("scaled.ext", kScaled);
    REQUIRE(hefesto::settings::set(project, "magic-compat", magic_compat ? "on" : "off").ok());
    if (!grid.empty()) {
      // The grid of the sky130 rc file, whose cells say `scale 1000 1 500000`.
      REQUIRE(run("scalegrid " + std::string{grid}).ok());
    }
    REQUIRE(run("tech load /w/nltest -noprompt").ok());
    REQUIRE(run("ext2spice scale off").ok());
  }

  void write(const std::string& name, const std::string& text) {
    REQUIRE(services.files().write_atomic(hefesto::platform::Path{"/w/" + name}, text).ok());
  }

  std::string netlist(std::string_view hierarchy, const std::string& cell = "antenna") {
    REQUIRE(run("ext2spice hierarchy " + std::string{hierarchy}).ok());
    const auto r = run("ext2spice -p /w " + cell);
    INFO(take_printed());
    REQUIRE(r.ok());
    auto text = services.files().read(hefesto::platform::Path{cell + ".spice"});
    REQUIRE(text.ok());
    return text.value();
  }
};

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

void check_hier(bool magic_compat) {
  DiodeCase c{magic_compat};
  const std::string text = c.netlist("on");
  INFO(text);
  CHECK(has(text, " pj=1.86u area=0.2052p\n"));
}

}  // namespace

TEST_CASE("A hierarchical diode perimeter is scaled to microns with magic-compat ON",
          "[cap:netlist-spice-devices][req:Device parameter output]") {
  check_hier(true);
}

TEST_CASE("A hierarchical diode perimeter is scaled to microns with magic-compat OFF",
          "[cap:netlist-spice-devices][req:Device parameter output]") {
  check_hier(false);
}

TEST_CASE("A flat diode perimeter keeps Magic's 1e-12 factor with magic-compat ON",
          "[cap:netlist-spice-devices][req:Device parameter output]") {
  DiodeCase c{true};
  const std::string text = c.netlist("off");
  INFO(text);
  CHECK(has(text, " pj=1.86p area=0.2052p\n"));
}

TEST_CASE("A hierarchical resistor width is rounded to a float before scaling with magic-compat ON",
          "[cap:netlist-spice-devices][req:Resistor lines]") {
  DiodeCase c{true, "1000000 2"};
  const std::string hier = c.netlist("on", "res");
  INFO(hier);
  CHECK(has(hier, " rppd w=-5618.52734k l=1.2"));
  const std::string flat = c.netlist("off", "res");
  INFO(flat);
  CHECK(has(flat, " rppd w=-5618.52686k l=1.2"));
}

TEST_CASE("A hierarchical resistor width is rounded to a float before scaling with magic-compat OFF",
          "[cap:netlist-spice-devices][req:Resistor lines]") {
  DiodeCase c{false, "1000000 2"};
  const std::string hier = c.netlist("on", "res");
  INFO(hier);
  CHECK(has(hier, " rppd w=-5618.52734k l=1.2"));
}

TEST_CASE("A hierarchical scale-mode resistor truncates w and l with magic-compat ON",
          "[cap:netlist-spice-devices][req:Resistor lines]") {
  DiodeCase c{true};
  REQUIRE(c.run("ext2spice scale on").ok());
  REQUIRE(c.run("ext2spice resistor tee on").ok());
  const std::string text = c.netlist("on", "scaled");
  INFO(text);
  CHECK(has(text, " rppd w=7 l=12\n"));
}

TEST_CASE("A hierarchical scale-mode resistor writes %g w and l with magic-compat OFF",
          "[cap:netlist-spice-devices][req:Resistor lines]") {
  DiodeCase c{false};
  REQUIRE(c.run("ext2spice scale on").ok());
  REQUIRE(c.run("ext2spice resistor tee on").ok());
  const std::string text = c.netlist("on", "scaled");
  INFO(text);
  CHECK(has(text, " rppd w=7 l=12.5\n"));
}
