# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Tests of the worker service (hefesto-architecture "Long-lived worker
# processes") and of hefesto-simd through it (simulation-engine-embedding).
# Owner: PLATFORM (openspec/changes/m9-lvs-simulation task 5.3), SIMD (the
# hefesto-simd tests, task 5.4).
#
#   hefesto_test_worker   a worker that echoes, exits, crashes and hangs
#   hefesto_fake_adapter  a hefesto_engine_v1 stand-in that hefesto-simd loads
#                         with --adapter (no ngspice)
#   hefesto_platform_tests  the tests; the ngspice ones only when the real
#                         plugin is built (HEFESTO_BUILD_NGSPICE=ON)

add_executable(hefesto_test_worker test_worker.cpp)
hefesto_set_warnings(hefesto_test_worker)

add_library(hefesto_fake_adapter MODULE fake_adapter.cpp)
set_target_properties(hefesto_fake_adapter PROPERTIES CXX_VISIBILITY_PRESET hidden)
target_include_directories(hefesto_fake_adapter PRIVATE "${PROJECT_SOURCE_DIR}/src/simd")
target_link_libraries(hefesto_fake_adapter PRIVATE Threads::Threads)
hefesto_set_warnings(hefesto_fake_adapter)

# src/simd is added after tests/unit (top-level CMakeLists.txt), so its targets
# are named by condition here; generator expressions resolve them later.
set(_have_simd OFF)
if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(_have_simd ON)
endif()
set(_platform_sources worker_host_test.cpp)
if(_have_simd)
  list(APPEND _platform_sources worker_host_simd_test.cpp)
endif()
if(_have_simd AND HEFESTO_BUILD_NGSPICE)
  list(APPEND _platform_sources worker_host_ngspice_test.cpp worker_host_ngspice_native_test.cpp)
  if(HEFESTO_DEVELOPER_BUILD)
    list(APPEND _platform_sources worker_host_devhost_test.cpp)
  endif()
endif()
if(_have_simd)
  # FrameBatch (hefesto-simd) against FrameReader (the worker host), over a pipe.
  list(APPEND _platform_sources frame_io_test.cpp "${PROJECT_SOURCE_DIR}/src/simd/ipc/frame_io.cpp")
endif()
hefesto_add_unit_test(hefesto_platform_tests SOURCES ${_platform_sources} LIBS hefesto_cli_lib)
if(_have_simd)
  target_include_directories(hefesto_platform_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/simd")
endif()
add_dependencies(hefesto_platform_tests hefesto_test_worker hefesto_fake_adapter)
target_compile_definitions(hefesto_platform_tests PRIVATE
  HEFESTO_TEST_WORKER="$<TARGET_FILE:hefesto_test_worker>"
  HEFESTO_FAKE_ADAPTER="$<TARGET_FILE:hefesto_fake_adapter>")
if(_have_simd)
  add_dependencies(hefesto_platform_tests hefesto-simd)
  target_compile_definitions(hefesto_platform_tests PRIVATE HEFESTO_SIMD="$<TARGET_FILE:hefesto-simd>")
endif()
if(_have_simd AND HEFESTO_BUILD_NGSPICE)
  add_dependencies(hefesto_platform_tests hefesto-ngspice-adapter)
  target_compile_definitions(hefesto_platform_tests PRIVATE
    HEFESTO_NGSPICE_ADAPTER="$<TARGET_FILE:hefesto-ngspice-adapter>"
    HEFESTO_NGSPICE_LIBRARY="$<TARGET_SONAME_FILE:ngspice-hefesto>"
    HEFESTO_NGSPICE_MANIFEST="$<TARGET_PROPERTY:ngspice-hefesto,BINARY_DIR>/ngspice-manifest.json"
    HEFESTO_NGSPICE_PIN="${PROJECT_SOURCE_DIR}/third_party/ngspice/pin.json")
  # worker_host_ngspice_native_test.cpp (M9 R11): the manifest and pin are JSON.
  add_dependencies(hefesto_platform_tests ngspice_hefesto_manifest)
  target_link_libraries(hefesto_platform_tests PRIVATE nlohmann_json::nlohmann_json ${CMAKE_DL_LIBS})
  if(HEFESTO_DEVELOPER_BUILD)
    target_link_libraries(hefesto_platform_tests PRIVATE hefesto_simd_devhost)
  endif()
endif()

# LocalFileSystem read errors with the OS reason (m7-extraction task 10.6):
# core only, so it builds without the worker and simd targets.
hefesto_add_unit_test(hefesto_platform_fs_tests SOURCES file_system_test.cpp LIBS hefesto::core)

# m10-diff-collab tasks 6.1, 6.2, 8.1 (GIT, SYNC): the POSIX process limits,
# the git service with the installed git, and the file-versions service.
hefesto_add_unit_test(hefesto_platform_collab_tests
  SOURCES file_versions_test.cpp git_service_test.cpp process_runner_test.cpp
  LIBS hefesto::platform_posix)

# The probe of golden case COLLAB-GIT-03 (HEFESTO_GIT_LOG_PROBE in its
# steps.sh; m10-diff-collab task 10.4): prints a file's history as the
# desktop's git service reads it. scripts/collab_git_cases.py runs it.
add_executable(hefesto_git_log_probe git_log_probe.cpp)
target_link_libraries(hefesto_git_log_probe PRIVATE hefesto::core hefesto::platform_posix)
hefesto_set_warnings(hefesto_git_log_probe)
