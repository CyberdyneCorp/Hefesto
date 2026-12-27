# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Desktop Beta end-to-end tests (Q-SIM-27; openspec/changes/m9-lvs-simulation task 20.2), per PDK:
# - layout: beta_inv drawn with its own transistors, zero DRC errors with the PDK's Magic tech file,
#   written to GDS;
# - schematic: beta_inv.sch and the FO4 testbench beta_tb.sch drawn with the PDK's xschem symbols,
#   saved and netlisted;
# - simulate (M9 R4): beta_tb.spice run through `sim` with the PDK descriptor's model include; the job
#   must complete with tpd_hl, tpd_lh and tpd (needs the engine, HEFESTO_BUILD_NGSPICE);
# - extract (M9 R4): beta_inv extracted and written by `ext2spice lvs`;
# - lvs (M9 R4): the extracted netlist against beta_inv.spice through `lvs` with the PDK setup file;
# - lvs-sch (M9 R9): `lvs -layout beta_inv beta_inv.sch <PDK>` (extraction and the schematic netlisted in
#   memory) must match;
# - lvs-broken (M9 R9): beta_inv_broken (drain strip cut) against beta_inv.sch must report the mismatch
#   on Y, with its layout cross-probe points on Y's drawn geometry;
# - lvs-broken-sch (task 20.2): the clean beta_inv against a broken beta_inv.sch (pfet drain cut from Y)
#   must report the mismatch on Y, with its schematic cross-probe places on Y in that schematic;
# - lvs-pdkcell (ihp only, task 20.2): the drawn beta_inv against the PDK's own sg13g2_inv_1.sch (the
#   ihp-xschem-sc set) must match;
# - postlayout (M9 R10): the drawn beta_inv as layout DUT with rc parasitics in beta_tb (FO4 load), tpd
#   within 30 % of the schematic run (needs the engine, HEFESTO_BUILD_NGSPICE).
# Each is skipped (exit 77) when its PDK data set (or the engine) is not installed (scripts/fetch_pdk.py).
# Included from tests/unit/CMakeLists.txt.

find_package(Python3 3.10 COMPONENTS Interpreter)
if(NOT Python3_FOUND OR NOT TARGET hefesto-cli)
  return()
endif()

foreach(_beta_pdk IN ITEMS sky130 gf180mcu ihp)
  string(TOUPPER "${_beta_pdk}" _beta_id)
  add_test(NAME e2e.beta.${_beta_pdk}.layout
    COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/run_beta.py
            --cli $<TARGET_FILE:hefesto-cli> --source-dir ${PROJECT_SOURCE_DIR} --pdk ${_beta_pdk}
            --work ${CMAKE_CURRENT_BINARY_DIR}/${_beta_pdk})
  set_tests_properties(e2e.beta.${_beta_pdk}.layout PROPERTIES
    LABELS "e2e;beta;BETA-E2E-${_beta_id}"
    SKIP_RETURN_CODE 77 TIMEOUT 600)
  foreach(_beta_step IN ITEMS schematic simulate extract lvs lvs-sch lvs-broken lvs-broken-sch postlayout)
    add_test(NAME e2e.beta.${_beta_pdk}.${_beta_step}
      COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/run_beta.py
              --cli $<TARGET_FILE:hefesto-cli> --source-dir ${PROJECT_SOURCE_DIR} --pdk ${_beta_pdk}
              --work ${CMAKE_CURRENT_BINARY_DIR}/${_beta_pdk}-${_beta_step} --step ${_beta_step})
    set_tests_properties(e2e.beta.${_beta_pdk}.${_beta_step} PROPERTIES
      LABELS "e2e;beta;BETA-E2E-${_beta_id}"
      SKIP_RETURN_CODE 77 TIMEOUT 900)
  endforeach()
endforeach()

add_test(NAME e2e.beta.ihp.lvs-pdkcell
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/run_beta.py
          --cli $<TARGET_FILE:hefesto-cli> --source-dir ${PROJECT_SOURCE_DIR} --pdk ihp
          --work ${CMAKE_CURRENT_BINARY_DIR}/ihp-lvs-pdkcell --step lvs-pdkcell)
set_tests_properties(e2e.beta.ihp.lvs-pdkcell PROPERTIES
  LABELS "e2e;beta;BETA-E2E-IHP"
  SKIP_RETURN_CODE 77 TIMEOUT 900)
