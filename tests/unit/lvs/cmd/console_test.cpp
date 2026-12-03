// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs-command "netgen command namespace", M9 R9: the explicit LVS console
// mode's banner in both netgen-compat modes and its stdout/stderr routing.
// hefesto-cli's `--netgen` run (banner, no result echo, `exit <n>`) is the
// ctest of cli_lvs_netgen.cmake.
//
// Owner: LVSCMD.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/console.hpp"

namespace {

namespace diag = hefesto::diag;
namespace lvs = hefesto::lvs;

}  // namespace

TEST_CASE("Console banner with netgen-compat ON", "[cap:lvs-command][req:netgen command namespace]") {
  const auto lines = lvs::console_banner(true, "Fri Nov 27 19:10:16 UTC 2026", "0.9.0");
  CHECK(lines == std::vector<std::string>{
                     "Netgen 1.5.327 compiled on Fri Nov 27 19:10:16 UTC 2026",
                     "Warning: netgen command 'format' use fully-qualified name '::netgen::format'",
                     "Warning: netgen command 'global' use fully-qualified name '::netgen::global'"});
}

TEST_CASE("Console banner with netgen-compat OFF", "[cap:lvs-command][req:netgen command namespace]") {
  const auto lines = lvs::console_banner(false, "Fri Nov 27 19:10:16 UTC 2026", "0.9.0");
  CHECK(lines == std::vector<std::string>{"Hefesto 0.9.0 LVS console (netgen 1.5.327 commands)"});
}

TEST_CASE("The console prints output on stdout and problems on stderr",
          "[cap:lvs-command][req:netgen command namespace]") {
  auto line = diag::make(lvs::cmd_codes::kOutput, "LVS Done.");
  CHECK(lvs::console_stream(line) == lvs::ConsoleStream::out);
  CHECK(lvs::console_line(line) == "LVS Done.");
  line.severity = diag::Severity::warning;
  CHECK(lvs::console_stream(line) == lvs::ConsoleStream::err);
  const auto error = diag::make(lvs::cmd_codes::kNoCell, "Cannot find cell x in file a.spice");
  CHECK(lvs::console_stream(error) == lvs::ConsoleStream::err);
  CHECK(lvs::console_line(error) == "Cannot find cell x in file a.spice");
}

TEST_CASE("Undefined-cell warnings go to stdout only with netgen-compat ON",
          "[cap:lvs-command][req:netgen command namespace]") {
  const auto warning = diag::make("LVS-READ-016", "Call to undefined subcircuit cdev");
  CHECK(lvs::console_stream(warning, true) == lvs::ConsoleStream::out);
  CHECK(lvs::console_stream(warning, false) == lvs::ConsoleStream::err);
}
