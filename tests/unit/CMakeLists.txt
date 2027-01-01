# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests (Catch2 v3). Shared file owned by INTEGRATION
# (openspec/changes/m1-core-viewer/design.md D2); each area adds tests in its
# own subdirectory and never edits this file:
#   core/    INTEGRATION (M0 core)          (always)
#   cli/     PDK (M1 CLI commands)          (when hefesto-cli is built)
#   net/     INTEGRATION (HTTPS Fetcher)    (when hefesto::platform_net is built)
#   tech/    TECH                           (always)
#   db/      MODEL                          (always)
#   cell/    CELL                           (always)
#   display/ view/  VIEWER                  (always)
#   pdk/ app/       PDK                     (always)
#   undo/    UNDO (M2)                      (always)
#   select/ connect/  SELECT (M2)           (always)
#   ui/      DISPATCH (M2)                  (always)
#   wiring/  WIRE (M2)                      (always)
#   drc/     INTEGRATION (M3 shared tests); drc/rules/ RULES, drc/check/
#            CHECK, drc/engine/ ENGINE, drc/commands/ COMMANDS   (always)
#   hints/   HINTS (M3)                     (always)
#   script/  INTEGRATION (M4 shared tests); script/tcl/ TCL, script/binding/
#            BINDING, script/pdk/ PDKINT    (always)
#   pcell/   pcell/framework/, pcell/native/ PCELL (M4)   (always)
#   tools/   TOOLS (M4)                     (always)
#   gui/     GUIMGR (M4)                    (always)
#   mask/ gds/ cif/  INTEGRATION (M5 shared tests); each subdirectory is
#            owned by its workstream (openspec/changes/archive/2026-11-24-m5-mask-gds-cif
#            design.md D1/D2)              (always)
#   lef/ def/ oasis/ extract/  INTEGRATION (M6 shared tests); each
#            subdirectory is owned by its workstream; extflat/ EXTSUB
#            (openspec/changes/archive/2026-11-22-m6-lef-def-oasis design.md D1/D2)   (always)
#   schem/   SCAFFOLD (M8 shared tests); each subdirectory is owned by its
#            workstream (openspec/changes/m8-schematic design.md D3)   (always)
#   view3d/  SCAFFOLD (M10 shared tests); each subdirectory is owned by its
#            workstream (openspec/changes/m10-3d-view design.md D2/D3)   (always)
#   netlist/ extresist/  INTEGRATION (M7 shared tests); each subdirectory is
#            owned by its workstream; antenna/ ANTENNA; extract/ gains the M7
#            subdirectories (openspec/changes/archive/2026-11-30-m7-extraction design.md D2/D3)
#            (always)
#   lvs/ sim/  SCAFFOLD (M9 shared tests); each subdirectory is owned by its
#            workstream (openspec/changes/m9-lvs-simulation design.md D3)
#            (always)
#   plot/ route/  SCAFFOLD (M10 plot/route shared tests); each subdirectory
#            is owned by its workstream (openspec/changes/m10-plot-route
#            design.md D3)                  (always)
#   tapeout/ SCAFFOLD (M13 shared tests of the four tapeout changes); each
#            change owns its subdirectory (openspec/changes/m13-tapeout-signoff
#            design.md D3)                  (always)
#   collab/  DIFF (m10-diff-collab shared tests; openspec/changes/m10-diff-collab
#            design.md D3)                  (always)
#   render/  VIEWER                        (desktop builds, if present)
#   shell/   SHELL                          (desktop builds, if present)
#   common/  INTEGRATION: header-only helpers shared by the area tests
# Each M1 area directory builds one executable hefesto_<area>_tests from every
# *_test.cpp in it (glob), so adding a test file needs no CMake edit.
#
# Tests name the capability and requirement they cover in Catch2 tags, for the
# traceability report (capability hefesto-testing-strategy):
#   TEST_CASE("bucket of short key",
#             "[cap:hefesto-output-determinism][req:Magic string hash table]")

include(Catch)

# hefesto_add_unit_test(<name> SOURCES <files...> [LIBS <targets...>])
#   Creates a Catch2 test executable linked to Catch2WithMain and LIBS, applies
#   Hefesto warnings, and registers each TEST_CASE with CTest (label "unit").
#   Discovery happens when ctest runs, so building never executes tests.
function(hefesto_add_unit_test name)
  cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "SOURCES;LIBS")
  if(NOT ARG_SOURCES)
    message(FATAL_ERROR "hefesto_add_unit_test(${name}): SOURCES is required")
  endif()
  add_executable(${name} ${ARG_SOURCES})
  target_link_libraries(${name} PRIVATE Catch2::Catch2WithMain ${ARG_LIBS})
  hefesto_set_warnings(${name})
  catch_discover_tests(${name}
    TEST_PREFIX "${name}: "
    DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS unit)
endfunction()

add_subdirectory(core)

# hefesto_add_area_tests(<area> [DATA_DIR <dir>])
#   One Catch2 executable hefesto_<area>_tests from the *_test.cpp files of
#   the current directory, linked to hefesto::core, with HEFESTO_SOURCE_DIR
#   and HEFESTO_TEST_DATA_DIR (tests/data/<dir>, default tests/data/<area>)
#   defined for fixtures. The M3 drc subdirectories use e.g.
#   hefesto_add_area_tests(drc_rules DATA_DIR drc/rules). A directory without
#   tests yet builds nothing (the M5 scaffold creates the M5 test directories
#   before their workstreams add tests; openspec/changes/archive/2026-11-24-m5-mask-gds-cif D1).
function(hefesto_add_area_tests area)
  cmake_parse_arguments(PARSE_ARGV 1 ARG "" "DATA_DIR" "")
  if(NOT ARG_DATA_DIR)
    set(ARG_DATA_DIR "${area}")
  endif()
  file(GLOB _sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")
  if(NOT _sources)
    return()
  endif()
  hefesto_add_unit_test(hefesto_${area}_tests SOURCES ${_sources} LIBS hefesto::core)
  target_compile_definitions(hefesto_${area}_tests PRIVATE
    HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    HEFESTO_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data/${ARG_DATA_DIR}")
  # common/: shared test helpers (reference_data.hpp: pinned PDK and Magic data).
  target_include_directories(hefesto_${area}_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit/common")
endfunction()

foreach(_area IN ITEMS tech db cell display view pdk app undo select connect ui wiring drc hints
                      script pcell tools gui mask gds cif lef def oasis extflat extract schem view3d
                      netlist extresist antenna lvs sim plot route tapeout digital mcp ops reliability collab plow)
  add_subdirectory(${_area})
endforeach()
add_subdirectory(plugin)  # m13-plugins (design D3): one executable from plugin/<module>/*_test.cpp

if(TARGET hefesto-cli)
  add_subdirectory(cli)
endif()

if(TARGET hefesto_platform_net)
  add_subdirectory(net)  # INTEGRATION: the HTTPS Fetcher (URLSession, libcurl)
endif()

if(TARGET hefesto_platform_crypto)
  add_subdirectory(platform/crypto)  # CRYPTO (m13-operations 3.3): Ed25519 and SHA-256
endif()

if(HEFESTO_BUILD_DESKTOP)
  foreach(_area IN ITEMS render shell)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_area}/CMakeLists.txt")
      add_subdirectory(${_area})
    endif()
  endforeach()
elseif(TARGET hefesto_shell_schematic_models)
  add_subdirectory(shell/schematic_models)  # M8 task 13.2: the schematic view-model tests without Vulkan
  add_subdirectory(shell/fill_models)       # M13 fill task 10.2: the Fill & Density view-model tests
  add_subdirectory(shell/collab_models)  # M10 diff-collab: the compare and conflict view-model tests without Vulkan
endif()

# platform/: PLATFORM and SIMD (m9-lvs-simulation tasks 5.3, 5.4): the POSIX
# worker host of hefesto-cli and hefesto-simd through it.
if(TARGET hefesto_cli_lib)
  add_subdirectory(platform)
endif()

# Desktop Beta end-to-end tests (m9-lvs-simulation task 20.2, Q-SIM-27): tests/e2e/beta.
add_subdirectory(${PROJECT_SOURCE_DIR}/tests/e2e/beta ${CMAKE_BINARY_DIR}/tests/e2e/beta)

# security/: the M9 security review (m9-lvs-simulation task 18.1, design D22).
add_subdirectory(security)
