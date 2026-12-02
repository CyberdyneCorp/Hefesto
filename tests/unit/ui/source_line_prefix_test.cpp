// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ui::source_line_prefix (capability router-maze-iroute "iroute behaviour
// with magic-compat off", Q-LEGACY-44, compat per LEG-MZ-11): the command
// word of a sourced line written with Magic's leading `:`. IROUTE's named
// ownership exception (m10-plot-route design D3).
//
// Owner: IROUTE.

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string_view>

#include "hefesto/ui/line.hpp"

#define OFF_REQ "[cap:router-maze-iroute][req:iroute behaviour with magic-compat off]"

using hefesto::ui::source_line_prefix;

TEST_CASE("source_line_prefix with magic-compat on keeps the colon", OFF_REQ) {
  CHECK_FALSE(source_line_prefix(":iroute", true).has_value());
  CHECK_FALSE(source_line_prefix("iroute", true).has_value());
}

TEST_CASE("source_line_prefix with magic-compat off strips one leading colon", OFF_REQ) {
  CHECK(source_line_prefix(":iroute", false) == std::optional<std::string_view>{"iroute"});
  CHECK_FALSE(source_line_prefix("iroute", false).has_value());
  CHECK_FALSE(source_line_prefix(":", false).has_value());
  CHECK_FALSE(source_line_prefix("::iroute", false).has_value());  // a Tcl namespace
  CHECK_FALSE(source_line_prefix("", false).has_value());
}
