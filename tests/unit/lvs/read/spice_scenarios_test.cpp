// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The round-3 scenarios of capability lvs-netlist-input that record the
// LVSREAD choices the spec team confirmed (m9-decision-table.md, round 3
// table): warnings counted per file, the inductor's default model, a call
// with too few connections and a missing include (tasks.md 6.2, M9 R6).
//
// Owner: LVSREAD.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <variant>
#include <vector>

#include "hefesto/lvs/read/codes.hpp"
#include "read_fixture.hpp"

using lvs_test::connections;
using lvs_test::instance;
using lvs_test::port_names;
using lvs_test::Reading;
namespace lvs = hefesto::lvs;
namespace codes = hefesto::lvs::read_codes;
using Names = std::vector<std::string>;

TEST_CASE("warnings counted per file", "[cap:lvs-netlist-input][req:SPICE lexical structure]") {
  Reading r;
  r.options.netgen_compat = false;  // R11-LVS-7: the scenario is OFF's
  std::string sub;
  for (int i = 0; i < 101; ++i) {
    sub += "Zbad" + std::to_string(i) + " a b\n";
  }
  r.add_file("/w/sub.spice", sub);
  r.add_file("/w/top.spice", "Zone a b\nZtwo a b\n.include \"sub.spice\"\n");
  REQUIRE(r.read_file("/w/top.spice").ok());
  std::size_t sub_warnings = 0;
  std::size_t top_warnings = 0;
  for (const auto& d : r.sink.snapshot()) {
    if (d.code != codes::kIgnoredCard) {
      continue;
    }
    const auto* at = std::get_if<hefesto::diag::SourceLocation>(&d.location);
    REQUIRE(at != nullptr);
    sub_warnings += at->file == "/w/sub.spice" ? 1U : 0U;
    top_warnings += at->file == "/w/top.spice" ? 1U : 0U;
  }
  CHECK(sub_warnings == 100);
  CHECK(top_warnings == 2);
  CHECK(r.texts(codes::kTooManyWarnings) == Names{"Too many warnings. . . will not report any more."});
  CHECK(r.texts(codes::kSummary) ==
        Names{"File /w/sub.spice read with 101 warnings.", "File /w/top.spice read with 2 warnings."});
}

TEST_CASE("inductor without a model", "[cap:lvs-netlist-input][req:SPICE primitive device cards]") {
  Reading r;
  REQUIRE(r.read("L1 a b 1n\n").ok());
  const auto& model = r.cell("l");
  CHECK(model.device_class == lvs::DeviceClass::inductor);
  CHECK(port_names(model) == Names{"end_a", "end_b"});
  const auto& top = r.cell("in.spice");
  CHECK(connections(top, instance(top, "l:1")) == Names{"a", "b"});
}

TEST_CASE("call with too few connections", "[cap:lvs-netlist-input][req:SPICE subcircuit calls and placeholders]") {
  Reading r;
  r.options.netgen_compat = false;
  REQUIRE(r.read(".subckt inv a y vdd vss\n.ends\nX1 in out inv\n").ok());
  CHECK(r.texts(codes::kParameterMismatch) == Names{"Parameter list mismatch in inv:1: Not enough parameters in call!"});
  const auto& top = r.cell("in.spice");
  CHECK(connections(top, instance(top, "inv:1")) == Names{"in", "out", "-", "-"});
}

TEST_CASE("missing include does not stop the read", "[cap:lvs-netlist-input][req:Globals, includes and parameters]") {
  Reading r;
  r.add_file("/w/top.spice", ".include \"gone.spice\"\n.subckt inv a y\nM1 y a vss vss nfet\n.ends\n");
  REQUIRE(r.read_file("/w/top.spice").ok());
  CHECK(r.texts(codes::kIncludeUnreadable) == Names{"Error in SPICE file include: No file gone.spice"});
  CHECK(r.has_cell("inv"));
}
