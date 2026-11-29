// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plot/params: the `plot parameters` listing and setter (capability
// plot-output "Plot parameters"; Magic 8.3.694 plot/plotMain.c:280-650;
// Q-MISC-49 pnmmaxmem range, Q-MISC-51 (a) no HP/Versatec parameters).
//
// Owner: PLOTCMD.

#include <catch2/catch_test_macros.hpp>

#include <sstream>
#include <string>

#include "hefesto/plot/params/params.hpp"

namespace plot = hefesto::plot;

namespace {

constexpr const char* kDefaultListing =
    "General plotting parameters are:\n"
    "    showCellNames: true\n"
    "\n"
    "Postscript plotting parameters are:\n"
    "    PS_cellIdFont:  \"/Helvetica\"\n"
    "    PS_cellNameFont:\"/HelveticaBold\"\n"
    "    PS_labelFont:   \"/Helvetica\"\n"
    "    PS_cellIdSize:  8\n"
    "    PS_cellNameSize:12\n"
    "    PS_labelSize:   12\n"
    "    PS_boundary:   true\n"
    "    PS_width:       612 (8.500 in)\n"
    "    PS_height:      792 (11.000 in)\n"
    "    PS_margin:      72 (1.000 in)\n"
    "\n"
    "PNM plotting parameters are:\n"
    "    pnmmaxmem: 65536 KB\n"
    "    pnmdownsample: 0\n"
    "    pnmbackground: 255\n";

std::string listing(const plot::Params& p) {
  std::ostringstream out;
  p.print(out);
  return out.str();
}

std::string error_of(plot::Params& p, const char* name, const char* value) {
  const auto r = p.set(name, value);
  REQUIRE_FALSE(r.ok());
  return r.error().text;
}

}  // namespace

TEST_CASE("plot parameters prints Magic's listing without the HP/Versatec group",
          "[cap:plot-output][req:Plot parameters]") {
  const plot::Params p;
  CHECK(listing(p) == kDefaultListing);
}

TEST_CASE("plot parameters rejects a zero label size", "[cap:plot-output][req:Plot parameters]") {
  plot::Params p;
  CHECK(error_of(p, "ps_labelsize", "0") == "PS_labelSize must be an integer greater than zero.");
  CHECK(p.ps_label_size == 12);
}

TEST_CASE("plot parameters reports every constraint with Magic's text", "[cap:plot-output][req:Plot parameters]") {
  plot::Params p;
  CHECK(error_of(p, "showcellnames", "maybe") == "ShowCellNames can only be \"true\" or \"false\".");
  CHECK(error_of(p, "ps_cellidsize", "-1") == "PS_cellIdSize must be an integer greater than zero.");
  CHECK(error_of(p, "ps_namesize", "x") == "PS_cellNameSize must be an integer greater than zero.");
  CHECK(error_of(p, "ps_boundary", "yes") == "PS_boundary can only be \"true\" or \"false\".");
  CHECK(error_of(p, "ps_width", "0") == "PS_Width must be an integer greater than zero.");
  CHECK(error_of(p, "ps_height", "1.5") == "PS_Height must be an integer greater than zero.");
  CHECK(error_of(p, "ps_margin", "-1") == "PS_Margin must be an integer greater than or equal to zero.");
  CHECK(error_of(p, "pnmdownsample", "-1") == "pnmdownsample must be an integer zero or larger.");
  CHECK(error_of(p, "pnmbackground", "256") == "pnmbackground must be an integer 0-255.");
  CHECK(listing(p) == kDefaultListing);  // nothing changed
}

TEST_CASE("pnmmaxmem accepts 1 to 4194304 KB", "[cap:plot-output][req:Plot parameters]") {
  plot::Params p;
  CHECK(error_of(p, "pnmmaxmem", "0") == "pnmmaxmem must be an integer greater than zero.");  // Magic's text
  CHECK(error_of(p, "pnmmaxmem", "x") == "pnmmaxmem must be an integer greater than zero.");
  CHECK(error_of(p, "pnmmaxmem", "4194305") == "pnmmaxmem must be an integer 1-4194304.");
  CHECK(error_of(p, "pnmmaxmem", "99999999999") == "pnmmaxmem must be an integer 1-4194304.");
  REQUIRE(p.set("pnmmaxmem", "4194304").ok());
  CHECK(p.pnm_maxmem == 4194304);
  REQUIRE(p.set("pnmmaxmem", "1").ok());
  CHECK(p.pnm_maxmem == 1);
}

TEST_CASE("plot parameter names match by unique prefix with letters compared without case",
          "[cap:plot-output][req:Plot parameters]") {
  plot::Params p;
  REQUIRE(p.set("PS_Width", "700").ok());
  CHECK(p.ps_width == 700);
  REQUIRE(p.set("ps_labelf", "/Times").ok());
  CHECK(p.ps_label_font == "/Times");
  REQUIRE(p.set("show", "f").ok());  // the value is a prefix too
  CHECK_FALSE(p.show_cell_names);
  REQUIRE(p.set("ps_bound", "TRUE").ok());
  CHECK(p.ps_boundary);
  const auto ambiguous = p.set("ps_cellid", "3");
  REQUIRE_FALSE(ambiguous.ok());
  CHECK(plot::is_unknown_parameter(ambiguous.error()));
  CHECK(ambiguous.error().text == "\"ps_cellid\" isn't a valid plot parameter.");
}

TEST_CASE("the HP/Versatec parameters are unknown", "[cap:plot-output][req:Plot parameters]") {
  plot::Params p;
  for (const char* name : {"plottype", "dotsperinch", "pnmplotRTL", "spoolcommand", "width"}) {
    const auto r = p.set(name, "1");
    REQUIRE_FALSE(r.ok());
    CHECK(plot::is_unknown_parameter(r.error()));
    CHECK(r.error().text == "\"" + std::string{name} + "\" isn't a valid plot parameter.");
  }
}

TEST_CASE("plot parameter integers follow Magic's StrIsInt and atoi", "[cap:plot-output][req:Plot parameters]") {
  plot::Params p;
  REQUIRE(p.set("ps_margin", "+5").ok());
  CHECK(p.ps_margin == 5);
  REQUIRE(p.set("ps_width", "1000").ok());
  CHECK(listing(p).find("    PS_width:       1000 (13.889 in)\n") != std::string::npos);
}
