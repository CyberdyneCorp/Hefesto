# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/sealring (capability tapeout-seal-ring;
# openspec/changes/m13-tapeout-sealring/design.md D3). Owner: SCAFFOLD (this
# file); each subdirectory is owned by its workstream (recipe/ RECIPE,
# sky130/ SKY, cmd/ CMD, ...). Every *_test.cpp below this directory, except
# cli/, builds hefesto_tapeout_sealring_tests; cli/ builds
# hefesto_tapeout_sealring_cli_tests against hefesto-cli's library.

file(GLOB_RECURSE _sealring_tests CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")
list(FILTER _sealring_tests EXCLUDE REGEX "/cli/")

# The [m13-tapeout-sealring-scaffold] header check: one translation unit per
# public header that includes only that header.
file(GLOB_RECURSE _sealring_headers CONFIGURE_DEPENDS
     "${PROJECT_SOURCE_DIR}/src/core/include/hefesto/tapeout/sealring/*.hpp")
set(_alone_sources)
foreach(_header IN LISTS _sealring_headers)
  file(RELATIVE_PATH _rel "${PROJECT_SOURCE_DIR}/src/core/include" "${_header}")
  string(MAKE_C_IDENTIFIER "${_rel}" _id)
  set(_tu "${CMAKE_CURRENT_BINARY_DIR}/alone/${_id}.cpp")
  file(GENERATE OUTPUT "${_tu}" CONTENT
"// Generated: ${_rel} compiles on its own.
#include \"${_rel}\"
#include <string>
#include <vector>
std::vector<std::string>& sealring_headers_compiled_alone();
namespace {
[[maybe_unused]] const bool kRegistered = (sealring_headers_compiled_alone().push_back(\"${_rel}\"), true);
}
")
  list(APPEND _alone_sources "${_tu}")
endforeach()

hefesto_add_unit_test(hefesto_tapeout_sealring_tests SOURCES ${_sealring_tests} ${_alone_sources}
                      LIBS hefesto::core)
target_compile_definitions(hefesto_tapeout_sealring_tests PRIVATE
  HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  HEFESTO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(hefesto_tapeout_sealring_tests PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/unit/common" "${CMAKE_CURRENT_SOURCE_DIR}")

if(TARGET hefesto_cli_lib AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cli")
  file(GLOB _sealring_cli_tests CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/cli/*_test.cpp")
  if(_sealring_cli_tests)
    hefesto_add_unit_test(hefesto_tapeout_sealring_cli_tests SOURCES ${_sealring_cli_tests}
                          LIBS hefesto_cli_lib)
    target_compile_definitions(hefesto_tapeout_sealring_cli_tests PRIVATE
      HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
      HEFESTO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(hefesto_tapeout_sealring_cli_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
endif()
