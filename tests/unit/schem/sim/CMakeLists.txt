# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of schem/sim. Owner: SIMINT (openspec/changes/m8-schematic/design.md
# D3). Every *_test.cpp here is compiled into hefesto_schem_sim_tests;
# extra libraries or definitions go below.

hefesto_add_area_tests(schem_sim DATA_DIR schem/sim)
if(TARGET hefesto_schem_sim_tests)
  # The deck tests use DEVLIB's netlist_support.hpp, which includes nlohmann/json.
  target_link_libraries(hefesto_schem_sim_tests PRIVATE nlohmann_json::nlohmann_json)
  # M9 R5: simulate_test.cpp uses sim/deck's internal schematic_source.hpp.
  target_include_directories(hefesto_schem_sim_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/core/src")
endif()

# [cap:schematic-simulation-integration][req:Results interchange with xschem]
# (M9 R13): the `xschem` console lines reach stderr without a `schematic`
# command before them (SCHEM-SIM-08).
if(TARGET hefesto-cli)
  set(name "hefesto-cli: xschem console lines without a schematic command")
  add_test(NAME "${name}"
           COMMAND "${CMAKE_COMMAND}" -DCLI=$<TARGET_FILE:hefesto-cli>
                   "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli_xschem_console"
                   -P "${CMAKE_CURRENT_SOURCE_DIR}/cli_xschem_console.cmake")
  set_tests_properties("${name}" PROPERTIES LABELS "unit;cli;schem")
endif()
