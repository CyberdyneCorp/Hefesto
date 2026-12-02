// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Replay hooks of the sky130 golden cases TAPEOUT-SEAL-01..04 and -15
// (design D14, tasks.md 5.3). Their expected outputs are captured in CI by
// golden-capture.yml (task 2.4, gate G1-SKY); until a case's expected
// folder is on main the hook is skipped as pending.
// Owner: SKY.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "sealring_fixture.hpp"

namespace {

// The case folder's expected outputs, if captured.
bool captured(std::string_view id) {
  const std::filesystem::path expected =
      std::filesystem::path{HEFESTO_SOURCE_DIR} / "tests/golden/TAPEOUT/cases" / std::string{id} / "expected";
  std::error_code ec;
  return std::filesystem::is_directory(expected, ec);
}

void pending_replay(std::string_view id) {
  if (!captured(id)) {
    SKIP(std::string{id} + " is pending: its expected outputs are captured by golden-capture.yml (gate G1-SKY)");
  }
  // Captured: the replay compares the GDS (stream_geometry, stream_hierarchy,
  // dates ignored) and the .mag texts (mag_backup) through tools/golden;
  // it is wired when the captures land (tasks.md 5.3).
  SKIP(std::string{id} + " is captured; its replay runs in tools/golden (golden-replay), not in this unit test yet");
}

}  // namespace

TEST_CASE("TAPEOUT-SEAL-01 replay (1000 x 1000)", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  pending_replay("TAPEOUT-SEAL-01");
}

TEST_CASE("TAPEOUT-SEAL-02 replay (2932 x 3532 -outer)", "[cap:tapeout-seal-ring][req:sky130 seal ring dimensions]") {
  pending_replay("TAPEOUT-SEAL-02");
}

TEST_CASE("TAPEOUT-SEAL-03 replay (1000.0049 -exact)", "[cap:tapeout-seal-ring][req:sky130 seal ring dimensions]") {
  pending_replay("TAPEOUT-SEAL-03");
}

TEST_CASE("TAPEOUT-SEAL-04 replay (existing outputs)", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  pending_replay("TAPEOUT-SEAL-04");
}

TEST_CASE("TAPEOUT-SEAL-15 replay (sky130B)", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  pending_replay("TAPEOUT-SEAL-15");
}
