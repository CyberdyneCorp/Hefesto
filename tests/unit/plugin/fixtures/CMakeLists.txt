# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Fixture plugins of the plugin tests (openspec/changes/m13-plugins task 10.4; owner SAMPLES). Each fixture is
# built twice through the SDK's own CMake package:
#   plugin_fixture_<name>          MODULE, staged in installed form under
#                                  ${HEFESTO_PLUGIN_FIXTURE_ROOT}/<name>/<id>/<version>/ (one plugin root per
#                                  fixture, for `hefesto-cli --developer-mode --plugin-path <root>`); target
#                                  properties HEFESTO_PLUGIN_ROOT (the <id>/<version> directory),
#                                  HEFESTO_PLUGIN_ID and HEFESTO_PLUGIN_VERSION; CTest <target>_check_exports.
#   plugin_fixture_<name>_builtin  STATIC, compiled with -DHF_BUILTIN_PREFIX=<prefix>: link it and call
#                                  hf_plugin_entry_<prefix> for an in-process test without a loader.
# The table of fixtures and what each is for is in README.md.

if(NOT COMMAND hefesto_add_plugin)
  find_package(HefestoPluginSDK 1.0 REQUIRED CONFIG PATHS "${HEFESTO_PLUGIN_SDK_BUILD_CONFIG_DIR}" NO_DEFAULT_PATH)
endif()

set(HEFESTO_PLUGIN_FIXTURE_ROOT "${CMAKE_BINARY_DIR}/plugins/fixtures" CACHE INTERNAL
    "Parent of the fixture plugin roots (one root per fixture)")

# hefesto_add_plugin_fixture(<name> PREFIX <prefix> OUTPUT_NAME <lib> SOURCES <file>...)
function(hefesto_add_plugin_fixture name)
  cmake_parse_arguments(PARSE_ARGV 1 ARG "" "PREFIX;OUTPUT_NAME" "SOURCES")
  set(_target plugin_fixture_${name})
  hefesto_add_plugin(${_target} OUTPUT_NAME ${ARG_OUTPUT_NAME} MANIFEST ${name}/plugin.json SOURCES ${ARG_SOURCES}
                     STAGING_DIR "${HEFESTO_PLUGIN_FIXTURE_ROOT}/${name}")
  add_library(${_target}_builtin STATIC ${ARG_SOURCES})
  target_link_libraries(${_target}_builtin PUBLIC Hefesto::PluginSDK)
  target_compile_definitions(${_target}_builtin PRIVATE HF_BUILTIN_PREFIX=${ARG_PREFIX})
  set_target_properties(${_target}_builtin PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON
                                                      CXX_VISIBILITY_PRESET hidden C_VISIBILITY_PRESET hidden)
  foreach(_t IN ITEMS ${_target} ${_target}_builtin)
    if(COMMAND hefesto_set_warnings)
      hefesto_set_warnings(${_t})
    endif()
    target_compile_options(${_t} PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wall -Wextra -Wpedantic>
                                         $<$<AND:$<COMPILE_LANGUAGE:C>,$<BOOL:${HEFESTO_WARNINGS_AS_ERRORS}>>:-Werror>)
  endforeach()
endfunction()

hefesto_add_plugin_fixture(viafix PREFIX viafix OUTPUT_NAME viafix SOURCES viafix/viafix.cpp)
hefesto_add_plugin_fixture(throwing PREFIX thrower OUTPUT_NAME thrower SOURCES throwing/throwing.cpp)
hefesto_add_plugin_fixture(undeclared PREFIX undecl OUTPUT_NAME undecl SOURCES undeclared/undeclared.c)
hefesto_add_plugin_fixture(many_commands PREFIX many OUTPUT_NAME manycmds SOURCES many_commands/many_commands.c)
hefesto_add_plugin_fixture(bad_status PREFIX badstatus OUTPUT_NAME badstatus SOURCES bad_status/bad_status.c)
hefesto_add_plugin_fixture(foreign_build_id PREFIX foreign OUTPUT_NAME foreign
                           SOURCES foreign_build_id/foreign_build_id.c)
# Round 2 (RUNTIME, tasks 3.5, 12.2, 12.4): a NULL dereference in a handler (PLUGIN-FLT-01, run in a child
# hefesto-cli), a 3 s handler and a task (PLUGIN-THR-02), and a caller of the deprecated test function
# (PLUGIN-VER-03).
hefesto_add_plugin_fixture(crash PREFIX nullcrash OUTPUT_NAME crash SOURCES crash/crash.c)
hefesto_add_plugin_fixture(slow PREFIX slow OUTPUT_NAME slow SOURCES slow/slow.cpp)
hefesto_add_plugin_fixture(deprecated_caller PREFIX deprcall OUTPUT_NAME deprcall
                           SOURCES deprecated_caller/deprecated_caller.c)

# foreign_dep: links libgeom, built into planted/ (outside the plugin's bin/<platform>/) with no run path, so
# the dependency is neither plugin-local nor on the system allow list.
add_library(plugin_fixture_geom SHARED foreign_dep/geom.c)
set_target_properties(plugin_fixture_geom PROPERTIES
  OUTPUT_NAME geom
  LIBRARY_OUTPUT_DIRECTORY "${HEFESTO_PLUGIN_FIXTURE_ROOT}/planted"
  C_VISIBILITY_PRESET hidden
  NO_SONAME OFF
  INSTALL_NAME_DIR "@rpath")
hefesto_add_plugin_fixture(foreign_dep PREFIX foreigndep OUTPUT_NAME foreigndep SOURCES foreign_dep/foreign_dep.c)
foreach(_t IN ITEMS plugin_fixture_foreign_dep plugin_fixture_foreign_dep_builtin)
  target_link_libraries(${_t} PRIVATE plugin_fixture_geom)
endforeach()
set_target_properties(plugin_fixture_foreign_dep PROPERTIES SKIP_BUILD_RPATH ON)
