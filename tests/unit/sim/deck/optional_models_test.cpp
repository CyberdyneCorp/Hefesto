// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The optional section variables of the bundled corner tables (simulation-
// corners "Bundled corner tables"; M9 R14, row R14-SIM-3): a variable's
// `.lib` line when the deck uses a device its section defines. The store
// mimics the sg13g2 layout: cornerRES.lib's sections include the resistor
// model file that defines `rppd` (SIMADV-CO-04).
//
// Owner: SIMDECK.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/deck/deck.hpp"

namespace {

using namespace hefesto;

constexpr const char* kModels = "/store/ihp-sg13g2/libs.tech/ngspice/models/";

void ihp_store(platform::MemoryFileSystem& files) {
  const std::string dir = kModels;
  REQUIRE(files.write_atomic(dir + "cornerMOSlv.lib", ".LIB mos_tt\n.include moslv.lib\n.ENDL mos_tt\n").ok());
  REQUIRE(files.write_atomic(dir + "moslv.lib", ".subckt sg13_lv_nmos d g s b\n.ends\n").ok());
  REQUIRE(files.write_atomic(dir + "cornerRES.lib",
                             "* resistors\n.LIB res_typ\n.param r=1\n.include resistors_mod.lib\n.ENDL res_typ\n"
                             ".LIB res_bcs\n.include \"resistors_bcs.lib\"\n.ENDL res_bcs\n")
              .ok());
  REQUIRE(files.write_atomic(dir + "resistors_mod.lib",
                             ".subckt RPPD 1 2 bn w=1 l=1\nR1 1 2 1k\n.ends\n.model res_rppd r3_cmc\n").ok());
  REQUIRE(files.write_atomic(dir + "resistors_bcs.lib", ".subckt rbcs_only 1 2\n.ends\n").ok());
  // A section that includes itself: the reader stops at the files it has read.
  REQUIRE(files.write_atomic(dir + "cornerCAP.lib",
                             ".LIB cap_typ\n.lib cornerCAP.lib cap_typ\n.subckt cap_cmim 1 2\n.ends\n.ENDL cap_typ\n")
              .ok());
}

const sim::OptionalModelLine* find_line(const std::vector<sim::OptionalModelLine>& lines, const std::string& text) {
  for (const auto& l : lines) {
    if (l.line == text) {
      return &l;
    }
  }
  return nullptr;
}

}  // namespace

TEST_CASE("R14-SIM-3: an optional variable's section names its devices",
          "[cap:simulation-corners][req:Bundled corner tables]") {
  platform::MemoryFileSystem files;
  ihp_store(files);
  const auto d = sim::ModelDescriptor::load("sg13g2");
  REQUIRE(d.ok());
  const auto optional = sim::optional_model_lines_at(d.value(), files, "/store", "ss");
  // Corner ss sets <res> to res_typ (the typical word of every variable but <mos> and <moshv>).
  const auto* res = find_line(optional, ".lib \"" + std::string{kModels} + "cornerRES.lib\" res_typ");
  REQUIRE(res != nullptr);
  CHECK(res->names == std::vector<std::string>{"res_rppd", "rppd"});  // not rbcs_only of section res_bcs
  const auto* cap = find_line(optional, ".lib \"" + std::string{kModels} + "cornerCAP.lib\" cap_typ");
  REQUIRE(cap != nullptr);
  CHECK(cap->names == std::vector<std::string>{"cap_cmim"});
  // <mos> is always used (model_lines_at writes it); variables without a file in the store are left out.
  CHECK(optional.size() == 2);
}

TEST_CASE("R14-SIM-3: the deck gets an optional library only when it uses its devices",
          "[cap:simulation-corners][req:Bundled corner tables]") {
  platform::MemoryFileSystem files;
  ihp_store(files);
  const auto d = sim::ModelDescriptor::load("sg13g2");
  REQUIRE(d.ok());
  const auto optional = sim::optional_model_lines_at(d.value(), files, "/store", "tt");
  const std::string res = ".lib \"" + std::string{kModels} + "cornerRES.lib\" res_typ";
  CHECK(sim::used_model_lines(optional, {"* title", "Xr vdd out 0 rppd w=0.5e-6 l=2e-6", ".op"}) ==
        std::vector<std::string>{res});
  CHECK(sim::used_model_lines(optional, {"* title", "Xr vdd out 0", "+ RPPD w=1"}) == std::vector<std::string>{res});
  // A comment, a dot card or the element name itself names no device.
  CHECK(sim::used_model_lines(optional, {"* uses rppd", ".param rppd=1", "rppd a b 1k",
                                         "XM1 out in 0 0 sg13_lv_nmos w=1u"})
            .empty());
}
