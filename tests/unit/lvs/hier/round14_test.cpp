// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R14 (task 10.1): the proxy net name of a new instance pin (R14-LVS-3;
// NG-PIN-10). comp.json's compared values (R14-LVS-4) are tested in
// tests/unit/lvs/cmd/console_r14_test.cpp. Written from the lvs-* specs, the
// decision rows and the committed captures only (LVS implementation team,
// no netgen reader).
//
// Owner: LVSHIER (tests).

#include <catch2/catch_test_macros.hpp>

#include "hier_fixture.hpp"

using lvs_hier_test::contains;
using lvs_hier_test::log_of;
using lvs_hier_test::run;
namespace lvs = hefesto::lvs;

TEST_CASE("R14-LVS-3: a proxy pin's parent net is named after the pin's position (NG-PIN-10)",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  // sub has three ports, so the proxy is each instance's fourth pin: its new
  // parent net is dummy_4, not dummy_3 (the parent's net count before it).
  for (const bool compat : {true, false}) {
    lvs::RunOptions options;
    options.netgen_compat = compat;
    options.prohibited1 = {"sub"};
    options.prohibited2 = {"sub"};
    const auto result = run(".subckt sub A B Y\nR1 A Y 1k\nR2 B Y 2k\n.ends\n.subckt top a b y\nX1 a b y sub\n.ends\n",
                            ".subckt sub Y C A\nR1 A Y 1k\nR2 C Y 2k\nR3 A C 3k\n.ends\n"
                            ".subckt top a b y\nX1 y b a sub\n.ends\n",
                            options);
    const auto log = log_of(result);
    CHECK(contains(log, "node is dummy_4)"));
    CHECK_FALSE(contains(log, "dummy_3"));
  }
}
