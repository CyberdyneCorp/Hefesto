# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of schem/lvs (schematic-driven LVS and its cross-probing; M9 R9,
# openspec/changes/m9-lvs-simulation task 16.3). Owner: SCHEM (M9 R9). Every
# *_test.cpp here is compiled into hefesto_schem_lvs_tests.

hefesto_add_area_tests(schem_lvs DATA_DIR schem/lvs)

# [cap:schematic-simulation-integration][req:Schematic-driven LVS command]
# (M9 R9): hefesto-cli extracts sky130 inv_1 and runs `schematic lvs` against
# SCHEM-LVS-01's inv_1.sch (a match), and against a broken copy (a mismatch);
# cross-probes with `schematic lvs -tolayout`. Prints SKIPPED without the
# sky130 and sky130-xschem sets in .cache/pdks.
if(TARGET hefesto-cli)
  set(_sky130 "${PROJECT_SOURCE_DIR}/.cache/pdks/ciel/sky130/versions/5740c4a81c42f9fe4af5ef2ee258a99151053d28/sky130A")
  set(_xschem "${PROJECT_SOURCE_DIR}/.cache/pdks/xschem/ciel/sky130/versions/5740c4a81c42f9fe4af5ef2ee258a99151053d28/sky130A")
  foreach(_variant IN ITEMS 0 1)
    set(name "hefesto-cli: schematic lvs of sky130 inv_1 (broken ${_variant})")
    add_test(NAME "${name}"
             COMMAND "${CMAKE_COMMAND}" -DCLI=$<TARGET_FILE:hefesto-cli> "-DPDK=${_sky130}" "-DXSCHEM=${_xschem}"
                     "-DCASE=${PROJECT_SOURCE_DIR}/tests/golden/SCHEM/cases/SCHEM-LVS-01/input"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli_schematic_lvs_${_variant}" -DBROKEN=${_variant}
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/cli_schematic_lvs.cmake")
    set_tests_properties("${name}" PROPERTIES LABELS "unit;cli;lvs" SKIP_REGULAR_EXPRESSION "SKIPPED:")
  endforeach()
endif()
