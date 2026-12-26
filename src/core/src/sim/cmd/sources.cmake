# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of sim/cmd (the sim command),
# included by src/core/src/sim/sources.cmake.
# Owner: SIMCMD (openspec/changes/m9-lvs-simulation/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/job_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/job_store.cpp
  ${CMAKE_CURRENT_LIST_DIR}/meas_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/models.cpp
  ${CMAKE_CURRENT_LIST_DIR}/options.cpp
  ${CMAKE_CURRENT_LIST_DIR}/persist.cpp
  ${CMAKE_CURRENT_LIST_DIR}/runset_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/sim_command.cpp
  ${CMAKE_CURRENT_LIST_DIR}/stats_given.cpp
  ${CMAKE_CURRENT_LIST_DIR}/testbench_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/viewer_cmds.cpp)

# `sim engine`'s `osdi` pair (simulation-command "Engine subcommand"; decision row R14-SIM-1): the OSDI modules
# this build compiles into the engine, one per <module>.symbols of HEFESTO_NGSPICE_OSDI_DIR (tools/osdi_static.py
# compile output, as third_party/ngspice/cmake/Registries.cmake registers them), sorted; empty without the engine
# or without the directory.
set(_hefesto_engine_osdi "")
if(HEFESTO_BUILD_NGSPICE AND HEFESTO_NGSPICE_OSDI_DIR)
  file(GLOB _hefesto_osdi_symbols "${HEFESTO_NGSPICE_OSDI_DIR}/*.symbols")
  set(_hefesto_osdi_names "")
  foreach(_symbols IN LISTS _hefesto_osdi_symbols)
    get_filename_component(_module "${_symbols}" NAME_WE)
    list(APPEND _hefesto_osdi_names "${_module}")
  endforeach()
  list(SORT _hefesto_osdi_names)
  list(JOIN _hefesto_osdi_names "," _hefesto_engine_osdi)
endif()
# The unit tests of the pair read the same list (tests/unit/sim/cmd/CMakeLists.txt).
set(HEFESTO_ENGINE_OSDI_MODULES "${_hefesto_engine_osdi}" CACHE INTERNAL "sim engine's built-in OSDI modules")
set_property(SOURCE ${CMAKE_CURRENT_LIST_DIR}/job_cmds.cpp APPEND PROPERTY
             COMPILE_DEFINITIONS "HEFESTO_ENGINE_OSDI=\"${_hefesto_engine_osdi}\"")
