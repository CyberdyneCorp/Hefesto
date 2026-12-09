# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto_platform_ops: the operations services the core must not contain
# (openspec/changes/m13-operations design D3, D4, Q-TAPEOUT-125): the
# async-signal-safe crash handler and module table (crash/, CRASH), the
# system probes (sysreq/, SYSREQ, round 2), the bundle installer (update/,
# UPDATE, round 2) and the start-up wiring of the crypto service. Linked by
# hefesto-cli (below), the desktop (SHELL) and later hefesto-simd; never by
# the core. Linux and macOS only. Added by the root CMakeLists.txt.
#
# Every .cpp file under src/ is compiled (glob), so each workstream adds files
# in its own subdirectory without editing this file.
#
# Owner: SCAFFOLD.

if(TARGET hefesto_platform_ops)
  return()
endif()

file(GLOB_RECURSE _platform_ops_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
list(SORT _platform_ops_sources)
add_library(hefesto_platform_ops STATIC ${_platform_ops_sources})
add_library(hefesto::platform_ops ALIAS hefesto_platform_ops)
target_include_directories(hefesto_platform_ops PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(hefesto_platform_ops PUBLIC hefesto::core ${CMAKE_DL_LIBS})
hefesto_set_warnings(hefesto_platform_ops)

# The Ed25519 and SHA-256 service (Q-TAPEOUT-154), when this tree has it.
if(TARGET hefesto_platform_crypto)
  target_link_libraries(hefesto_platform_ops PUBLIC hefesto_platform_crypto)
  target_compile_definitions(hefesto_platform_ops PRIVATE HEFESTO_OPS_HAVE_PLATFORM_CRYPTO=1)
endif()

# hefesto-cli installs the services at start-up (src/cli/main.cpp); linked
# here so the CLI's CMake file needs no edit.
if(TARGET hefesto_cli_lib)
  target_link_libraries(hefesto_cli_lib PUBLIC hefesto_platform_ops)
endif()
