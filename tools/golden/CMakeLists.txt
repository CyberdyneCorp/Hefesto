# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Golden compatibility tests (capability hefesto-testing-strategy, requirement
# "Golden compatibility suite"). Registers CTest tests that replay captured
# cases in tests/golden/<AREA>/cases/ through hefesto-cli (label "golden") and
# the comparator/pipeline unit tests (label "golden-tools").
# Owner: workstream "Golden capture" (design.md D2). Workflow: README.md.

# 3.11: the tools read TOML with the standard-library tomllib.
find_package(Python3 3.11 COMPONENTS Interpreter)
if(NOT Python3_FOUND)
  message(STATUS "Hefesto: Python 3.11+ not found; golden tests are not registered")
  return()
endif()

set(_golden_env "PYTHONDONTWRITEBYTECODE=1")

add_test(NAME golden-tools.unit
  COMMAND Python3::Interpreter -m unittest discover -s tests -t . -v
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(golden-tools.unit PROPERTIES LABELS golden-tools ENVIRONMENT "${_golden_env}")

# Every case manifest must validate, captured or not.
file(GLOB _golden_cases CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/golden/*/cases/*/case.toml)
list(TRANSFORM _golden_cases REPLACE "/case.toml$" "")
if(_golden_cases)
  add_test(NAME golden-tools.validate-cases
    COMMAND Python3::Interpreter capture.py --check ${_golden_cases}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  set_tests_properties(golden-tools.validate-cases PROPERTIES LABELS golden-tools ENVIRONMENT "${_golden_env}")
endif()

if(NOT TARGET hefesto-cli)
  message(STATUS "Hefesto: hefesto-cli not built; golden replay tests are not registered")
  return()
endif()

# External-command cases (m7-extraction design D15, goldenlib/external_command.py) replay
# hefesto-extcheck; without the target replay.py looks next to hefesto-cli and skips the case.
set(_golden_extcheck "")
if(TARGET hefesto-extcheck)
  set(_golden_extcheck --hefesto-extcheck $<TARGET_FILE:hefesto-extcheck>)
endif()

# One test per captured case. Re-run CMake after adding a case.
file(GLOB _golden_manifests CONFIGURE_DEPENDS
  ${PROJECT_SOURCE_DIR}/tests/golden/*/cases/*/expected/provenance.json)
foreach(_manifest IN LISTS _golden_manifests)
  get_filename_component(_case_dir "${_manifest}" DIRECTORY)
  get_filename_component(_case_dir "${_case_dir}" DIRECTORY)
  get_filename_component(_case_id "${_case_dir}" NAME)
  # A manifest with `slow = true` (standard-cell corpus, m3-drc design D14) is labelled
  # golden-slow instead: it runs in the golden job, not in the per-leg unit run.
  # A manifest with `gds_rt = true` (the library GDS round trips, m5-mask-gds-cif design D19)
  # is labelled golden-gds-rt and replayed with --include-gds-rt (perf.yml gds-roundtrip).
  file(STRINGS "${_case_dir}/case.toml" _golden_slow REGEX "^slow = true$")
  file(STRINGS "${_case_dir}/case.toml" _golden_gds_rt REGEX "^gds_rt = true$")
  set(_golden_label golden)
  set(_golden_extra)
  if(_golden_gds_rt)
    set(_golden_label golden-gds-rt)
    set(_golden_extra --include-gds-rt)
  elseif(_golden_slow)
    set(_golden_label golden-slow)
  endif()
  add_test(NAME golden.${_case_id}
    COMMAND Python3::Interpreter replay.py --hefesto-cli $<TARGET_FILE:hefesto-cli>
            ${_golden_extcheck} --skip-code 77 ${_golden_extra} ${_case_dir}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  # 77 (reported as Skipped): the case needs a command this hefesto-cli lacks, or it is a documented
  # deviation (tests/golden/deviations.toml, goldenlib/deviations.py).
  set_tests_properties(golden.${_case_id} PROPERTIES
    LABELS ${_golden_label} SKIP_RETURN_CODE 77 ENVIRONMENT "${_golden_env}")
endforeach()

# m13-plugins gate G1: the Magic-referenced PLUGIN cases load their plugins from input/plugins,
# staged from the build's plugin roots (plugins/samples/CMakeLists.txt HEFESTO_PLUGIN_SAMPLES_ROOT,
# tests/unit/plugin/fixtures/CMakeLists.txt HEFESTO_PLUGIN_FIXTURE_ROOT) before their replays. Without
# HEFESTO_BUILD_PLUGIN_SAMPLES nothing is staged and the replays skip (requires_commands).
file(GLOB _golden_plugin_manifests CONFIGURE_DEPENDS
  ${PROJECT_SOURCE_DIR}/tests/golden/PLUGIN/cases/*/expected/provenance.json)
if(_golden_plugin_manifests)
  add_test(NAME golden-plugin.stage
    COMMAND Python3::Interpreter authoring/plugin_cases.py --if-built
            --stage ${CMAKE_BINARY_DIR}/plugins/samples ${CMAKE_BINARY_DIR}/plugins/fixtures/viafix
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  set_tests_properties(golden-plugin.stage PROPERTIES
    LABELS golden FIXTURES_SETUP golden_plugins_staged ENVIRONMENT "${_golden_env}")
  foreach(_manifest IN LISTS _golden_plugin_manifests)
    get_filename_component(_case_dir "${_manifest}" DIRECTORY)
    get_filename_component(_case_dir "${_case_dir}" DIRECTORY)
    get_filename_component(_case_id "${_case_dir}" NAME)
    set_tests_properties(golden.${_case_id} PROPERTIES FIXTURES_REQUIRED golden_plugins_staged)
  endforeach()
endif()

# The hand-oracle DIGITAL cases (m10-digital-flow task 6.1, tools/golden/digital_replay.py):
# the cli steps of tests/golden/DIGITAL/cases/*/expected/hand/oracle.json; 77 (Skipped) while
# `block` is missing or answers CORE-NOTIMPL-012, or the oracles' sky130A pin is not in the PDK
# cache (.cache/pdks, scripts/fetch_pdk.py sky130).
add_test(NAME golden-digital.replay
  COMMAND Python3::Interpreter digital_replay.py --hefesto-cli $<TARGET_FILE:hefesto-cli>
          --pdk-root ${PROJECT_SOURCE_DIR}/.cache/pdks
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(golden-digital.replay PROPERTIES
  LABELS golden SKIP_RETURN_CODE 77 ENVIRONMENT "${_golden_env}")
# The MCP transcripts, script-parity, safety and end-to-end cases (openspec/changes/m11-agent-mcp-server
# design D16, task 14.3), replayed through `hefesto-cli mcp` by the scripted client (mcp_client/replay.py).
# 77 (Skipped) while this hefesto-cli has no `mcp` subcommand, or when a case's PDK inputs are missing;
# once src/cli/mcp_command.cpp exists, a hefesto-cli without `mcp` fails (--require-mcp).
set(_golden_mcp_require)
if(EXISTS ${PROJECT_SOURCE_DIR}/src/cli/mcp_command.cpp)
  set(_golden_mcp_require --require-mcp)
endif()
add_test(NAME golden-mcp.replay
  COMMAND Python3::Interpreter -m mcp_client --hefesto-cli $<TARGET_FILE:hefesto-cli>
          --skip-code 77 ${_golden_mcp_require}
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(golden-mcp.replay PROPERTIES
  LABELS golden SKIP_RETURN_CODE 77 TIMEOUT 3600 ENVIRONMENT "${_golden_env}")
