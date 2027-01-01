# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Hefesto: a C++20 VLSI layout tool, data-compatible with Magic VLSI.
# Ownership of this file and of cmake/: openspec/changes/m0-foundations/design.md (D2).

cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR
    "In-source builds are not supported. Use a preset, e.g. "
    "`cmake --preset macos-debug`, or `cmake -S . -B build/<name>`.")
endif()

project(Hefesto
  VERSION 0.0.1
  DESCRIPTION "VLSI layout tool, data-compatible with Magic VLSI"
  HOMEPAGE_URL "https://github.com/CyberdyneCorp/Hefesto"
  LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# --- Options --------------------------------------------------------------

set(HEFESTO_IS_IOS OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(HEFESTO_IS_IOS ON)
endif()

# The desktop shell needs Vulkan (MoltenVK on macOS). Default it ON only when
# a Vulkan SDK is found, so core + CLI always configure on a bare machine.
if(NOT DEFINED HEFESTO_BUILD_DESKTOP AND NOT HEFESTO_IS_IOS)
  find_package(Vulkan QUIET)
  if(Vulkan_FOUND)
    set(_hefesto_desktop_default ON)
  else()
    set(_hefesto_desktop_default OFF)
    message(STATUS "Hefesto: Vulkan SDK not found; HEFESTO_BUILD_DESKTOP defaults to OFF "
                   "(core, CLI and tests are still built)")
  endif()
else()
  set(_hefesto_desktop_default OFF)
endif()

option(HEFESTO_BUILD_DESKTOP "Build the Vulkan renderer and the Raven desktop shell" ${_hefesto_desktop_default})
option(HEFESTO_BUILD_TESTS "Build unit tests and register golden tests" ON)
option(HEFESTO_BUILD_FUZZ "Build libFuzzer targets (Clang with libFuzzer only)" OFF)
option(HEFESTO_BUILD_BENCH "Build the canvas benchmark (requires HEFESTO_BUILD_DESKTOP)" OFF)
option(HEFESTO_BUILD_VIEW3D_BENCH "Build the 3D mesh benchmark bench/view3d (core only)" OFF)
option(HEFESTO_BUILD_SCHEM_BENCH "Build the schematic benchmark bench/schem (core only)" OFF)
option(HEFESTO_WARNINGS_AS_ERRORS "Treat compiler warnings in first-party code as errors" OFF)
option(HEFESTO_TEST_DESKTOP_WINDOW
  "Register desktop smoke tests that open a window through Raven (needs a display; CI X11/Wayland legs)" OFF)
set(HEFESTO_SANITIZERS "" CACHE STRING
  "Comma-separated list passed to -fsanitize= for every target (e.g. address,undefined)")
# CI disk footprint (linux-asan leg): every test and fuzz executable links the
# core, so a static core puts a full instrumented copy of it into each of ~290
# executables. ON builds hefesto_core as one shared library that they all load.
# A test-build option only: never for packaging or a release tree.
option(HEFESTO_SHARED_CORE "Build hefesto_core as a shared library (test builds only; CI linux-asan)" OFF)
# M13 operations (openspec/changes/m13-operations design D7, D11;
# Q-TAPEOUT-135, -137): test builds accept only loopback endpoints and may
# embed the TEST ONLY update key; both are ON in the test presets and never
# in packaging. The endpoint defaults are empty except in the release job.
option(HEFESTO_OPS_TEST "Operations test build: endpoints must be loopback hosts" OFF)
option(HEFESTO_OPS_TEST_KEYS "Embed the TEST ONLY update key (tests/data/ops/keys) in the key ring" OFF)
set(HEFESTO_OPS_CRASH_URL "" CACHE STRING "Compiled default of ops.crash-endpoint (release builds only)")
set(HEFESTO_OPS_TELEMETRY_URL "" CACHE STRING "Compiled default of ops.telemetry-endpoint (release builds only)")
set(HEFESTO_UPDATE_FEED_URL "" CACHE STRING "Compiled default of updates.feed-url (release builds only)")
option(HEFESTO_PACKAGING
  "Release packaging build: also build the packaging-only dependencies (Vulkan-Loader for the macOS bundle; packaging/)" OFF)

if(HEFESTO_IS_IOS AND HEFESTO_BUILD_DESKTOP)
  message(WARNING "Hefesto: the desktop shell is not available on iOS; forcing HEFESTO_BUILD_DESKTOP=OFF")
  set(HEFESTO_BUILD_DESKTOP OFF CACHE BOOL "" FORCE)
endif()

if(HEFESTO_SHARED_CORE AND (HEFESTO_PACKAGING OR HEFESTO_IS_IOS OR WIN32))
  message(FATAL_ERROR "HEFESTO_SHARED_CORE is for test builds on Linux and macOS, not packaging, iPadOS or Windows")
endif()

if(HEFESTO_BUILD_DESKTOP)
  find_package(Vulkan REQUIRED)
endif()

if(HEFESTO_BUILD_BENCH AND NOT HEFESTO_BUILD_DESKTOP)
  message(WARNING "Hefesto: HEFESTO_BUILD_BENCH needs HEFESTO_BUILD_DESKTOP; the canvas benchmark is skipped")
endif()

# --- Toolchain settings and dependencies ---------------------------------

# The macOS HTTPS Fetcher bridges to URLSession in Objective-C++ (src/platform_net).
if(APPLE AND NOT HEFESTO_IS_IOS)
  enable_language(OBJCXX)
endif()
# The macOS crypto service bridges to CryptoKit in Swift (src/platform_crypto).
if(APPLE AND NOT HEFESTO_IS_IOS)
  enable_language(Swift)
  # Executables that link the bridge keep the C++ linker (its objects autolink the Swift libraries).
  set(CMAKE_Swift_LINKER_PREFERENCE_PROPAGATES 0)
endif()

include(CompilerWarnings)
include(Sanitizers)
include(Dependencies)
include(Tcl)  # hefesto::tcl, the embedded Tcl 8.6 (M4 design D3)

# --- Areas (each directory is owned by one workstream, see design.md D2) --

add_subdirectory(third_party/eigen)  # hefesto::eigen, Eigen 3.4.0 MPL-2.0-only (m10-reliability D2)
add_subdirectory(src/sdk)  # plugin SDK: hefesto::plugin_abi (hefesto/plugin.h), m13-plugins D3
add_subdirectory(src/core)

if(NOT HEFESTO_IS_IOS)
  add_subdirectory(src/platform_posix)  # POSIX host services for the CLI and desktop
  add_subdirectory(src/platform_net)    # HTTPS Fetcher: URLSession (macOS) or libcurl (Linux)
  add_subdirectory(src/platform_crypto) # Ed25519 and SHA-256: CryptoKit (macOS) or libsodium (Linux)
  add_subdirectory(src/cli)
  add_subdirectory(src/platform_ops)    # crash handler and operations services (m13-operations D3)
  # Install tree: the CLI and the standalone extcheck (m7-extraction D20).
  include(GNUInstallDirs)
  install(TARGETS hefesto-cli hefesto-extcheck RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
else()
  add_subdirectory(tests/ios)  # link probe: the core links on iPadOS; the simulator probes
endif()

if(HEFESTO_BUILD_DESKTOP)
  add_subdirectory(src/render/vulkan)
  add_subdirectory(src/shell/desktop)
elseif(NOT HEFESTO_IS_IOS)
  add_subdirectory(src/shell/desktop/schematic_models)  # M8 task 13.2: Vulkan-free schematic view models
  add_subdirectory(src/shell/desktop/collab_models)  # M10 diff-collab: Vulkan-free compare and conflict view models
endif()

if(HEFESTO_BUILD_TESTS AND NOT HEFESTO_IS_IOS)
  enable_testing()
  add_subdirectory(tests/unit)
  add_subdirectory(tools/golden)
endif()

# libFuzzer targets with HEFESTO_BUILD_FUZZ; otherwise their seed corpora
# are replayed as CTests (tests/fuzz/CMakeLists.txt).
if(HEFESTO_BUILD_FUZZ OR (HEFESTO_BUILD_TESTS AND NOT HEFESTO_IS_IOS))
  add_subdirectory(tests/fuzz)
endif()

if(HEFESTO_BUILD_BENCH AND HEFESTO_BUILD_DESKTOP)
  add_subdirectory(bench/canvas)
  add_subdirectory(bench/mcp/desktop)  # m11-agent-mcp-server task 17.3 (D20 desktop rows)
endif()

if(HEFESTO_BUILD_VIEW3D_BENCH AND NOT HEFESTO_IS_IOS)
  add_subdirectory(bench/view3d)  # PERF, m10-3d-view task 13.1
endif()

# libngspice-hefesto, the simulation engine (NGBUILD, m9-lvs-simulation task 5.1); off by default.
option(HEFESTO_BUILD_NGSPICE "Build libngspice-hefesto from the pinned ngspice and its patch series" OFF)
if(HEFESTO_BUILD_NGSPICE AND NOT HEFESTO_IS_IOS)
  add_subdirectory(third_party/ngspice)
endif()

if(HEFESTO_BUILD_SCHEM_BENCH AND NOT HEFESTO_IS_IOS)
  add_subdirectory(bench/schem)  # PERF, m8-schematic task 14.1
endif()

option(HEFESTO_BUILD_PLUGIN_BENCH "Build the plugin benchmarks bench/plugin (core only)" OFF)
if(HEFESTO_BUILD_PLUGIN_BENCH AND NOT HEFESTO_IS_IOS)
  add_subdirectory(bench/plugin)  # m13-plugins task 4.5 (paint enumeration)
endif()

# hefesto-simd, the simulation worker, and the hefesto-ngspice-adapter plugin
# (SIMD, m9-lvs-simulation task 5.4; the plugin needs HEFESTO_BUILD_NGSPICE).
# HEFESTO_DEVELOPER_BUILD alone builds the in-process developer engine host
# (Q-SIM-22 (a)); scripts/check_engine_boundary.py reads it from CMakeCache.txt.
option(HEFESTO_DEVELOPER_BUILD "Developer build: also build the in-process engine host (never for release)" OFF)
if(NOT HEFESTO_IS_IOS)
  add_subdirectory(src/simd)
endif()

# The plugin SDK samples and SDK tests (SDK, m13-plugins design D6, task 4.3): built through the build-tree
# HefestoPluginSDK package; OFF by default for release builds (the SDK archive ships their sources).
if(CMAKE_BUILD_TYPE STREQUAL "Release" OR HEFESTO_IS_IOS)
  set(_hefesto_plugin_samples_default OFF)
else()
  set(_hefesto_plugin_samples_default ON)
endif()
option(HEFESTO_BUILD_PLUGIN_SAMPLES "Build the plugin SDK samples (plugins/samples) and the SDK tests"
       ${_hefesto_plugin_samples_default})
if(HEFESTO_BUILD_PLUGIN_SAMPLES AND TARGET hefesto_plugin_abi AND NOT HEFESTO_IS_IOS)
  add_subdirectory(plugins/samples)
  if(HEFESTO_BUILD_TESTS)
    add_subdirectory(tests/sdk)
  endif()
endif()

message(STATUS "Hefesto ${PROJECT_VERSION}: desktop=${HEFESTO_BUILD_DESKTOP} tests=${HEFESTO_BUILD_TESTS} "
               "fuzz=${HEFESTO_BUILD_FUZZ} bench=${HEFESTO_BUILD_BENCH} sanitizers='${HEFESTO_SANITIZERS}'")
