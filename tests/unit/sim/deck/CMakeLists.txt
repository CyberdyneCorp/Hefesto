# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of sim/deck. Owner: SIMDECK (openspec/changes/m9-lvs-simulation/design.md
# D3). Every *_test.cpp here is compiled into hefesto_sim_deck_tests;
# extra libraries or definitions go below.

hefesto_add_area_tests(sim_deck DATA_DIR sim/deck)

# The layout-source tests include sim/deck/layout_dut.hpp (src/core/src).
target_include_directories(hefesto_sim_deck_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/core/src")
