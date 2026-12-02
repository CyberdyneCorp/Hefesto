// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Name matching of bytes above 0x7F (capability lvs-netlist-input; R6-2,
// approved 2026-12-01). Written from the spec text and the decision table
// only (netgen clean room, Q-LVS-30).
//
// Owner: LVSREAD.

#include <catch2/catch_test_macros.hpp>

#include "hefesto/lvs/net/names.hpp"
#include "read_fixture.hpp"

namespace lvs = hefesto::lvs;
using lvs_test::Reading;

namespace {

// R6-2 (A): the fold table maps only `a`-`z` and the brackets (Q-LVS-3), so
// bytes above 0x7F compare as bytes in both modes; NG-NAME-03's pairing of
// `n\xc3\xa9t1` with `N\xc3\x89T1` is a decision deviation (lvs_cases.py
// COMP_DECIDED).
void high_bytes_compare_as_bytes(bool compat) {
  Reading r;
  r.options.netgen_compat = compat;
  REQUIRE(r.read(".subckt top n\xC3\xA9t1\n.ends\n").ok());
  const auto& top = r.cell("top");
  CHECK(top.find_net("N\xC3\xA9T1") != lvs::kNoNet);  // the ASCII letters fold
  CHECK(top.find_net("N\xC3\x89T1") == lvs::kNoNet);  // 0xA9 and 0x89 differ
  CHECK_FALSE(lvs::names_equal("n\xC3\xA9t1", "N\xC3\x89T1", true));
  for (unsigned byte = 0x80; byte <= 0xFF; ++byte) {
    CHECK(lvs::fold_name_byte(static_cast<unsigned char>(byte)) == byte);
  }
}

}  // namespace

TEST_CASE("R6-2: bytes above 0x7F are compared as bytes, netgen-compat ON (NG-NAME-03 deviation)",
          "[cap:lvs-netlist-input][req:Name matching and case sensitivity]") {
  high_bytes_compare_as_bytes(true);
}

TEST_CASE("R6-2: bytes above 0x7F are compared as bytes, netgen-compat OFF",
          "[cap:lvs-netlist-input][req:Name matching and case sensitivity]") {
  high_bytes_compare_as_bytes(false);
}
