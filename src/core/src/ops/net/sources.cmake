# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of ops/net (endpoints, endpoint policy; NET adds the upload
# scheduler in round 2), included by ops/sources.cmake. The compiled
# endpoint defaults come from the cache variables HEFESTO_OPS_CRASH_URL,
# HEFESTO_OPS_TELEMETRY_URL and HEFESTO_UPDATE_FEED_URL (root
# CMakeLists.txt; empty except in the release job, Q-TAPEOUT-135) and the
# test-build switch from HEFESTO_OPS_TEST.
#
# Owner: NET (endpoints by the round-1 core workstream).

set(_ops_generated "${CMAKE_CURRENT_BINARY_DIR}/ops_generated")
if(HEFESTO_OPS_TEST)
  set(HEFESTO_OPS_TEST_VALUE true)
else()
  set(HEFESTO_OPS_TEST_VALUE false)
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/endpoints.inc.in" "${_ops_generated}/hefesto_ops_endpoints.inc" @ONLY)
target_include_directories(hefesto_core PRIVATE "${_ops_generated}")

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/endpoints.cpp)
