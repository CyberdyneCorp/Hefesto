# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of sim/cmd. Owner: SIMCMD (openspec/changes/m9-lvs-simulation/design.md
# D3). Every *_test.cpp here is compiled into hefesto_sim_cmd_tests;
# extra libraries or definitions go below.

hefesto_add_area_tests(sim_cmd DATA_DIR sim/cmd)

# job_store_test.cpp reads job.json with nlohmann/json (M9 R7).
target_link_libraries(hefesto_sim_cmd_tests PRIVATE nlohmann_json::nlohmann_json)

# The `osdi` pair of `sim engine` is this build's list of built-in OSDI modules (R14-SIM-1;
# src/core/src/sim/cmd/sources.cmake).
target_compile_definitions(hefesto_sim_cmd_tests PRIVATE "HEFESTO_ENGINE_OSDI=\"${HEFESTO_ENGINE_OSDI_MODULES}\"")
