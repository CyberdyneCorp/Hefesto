# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of ops/update (manifest, signature line, key ring, policy,
# install plans), included by ops/sources.cmake. The key ring is embedded
# at configure time (Q-TAPEOUT-137): the release keys of
# assets/ops/release-keys.json, and the TEST ONLY public key of
# tests/data/ops/keys/test-ed25519.pub only when HEFESTO_OPS_TEST_KEYS=ON
# (package.yml asserts that no packaged binary contains it).
#
# Owner: UPDATE.

set(_ops_generated "${CMAKE_CURRENT_BINARY_DIR}/ops_generated")
set(_ops_release_keys "${PROJECT_SOURCE_DIR}/assets/ops/release-keys.json")
set(_ops_test_key "${PROJECT_SOURCE_DIR}/tests/data/ops/keys/test-ed25519.pub")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_ops_release_keys}" "${_ops_test_key}")

file(READ "${_ops_release_keys}" HEFESTO_OPS_RELEASE_KEYS_JSON)
set(HEFESTO_OPS_TEST_KEY_ID "")
set(HEFESTO_OPS_TEST_KEY_HEX "")
set(HEFESTO_OPS_TEST_KEYS_VALUE false)
if(HEFESTO_OPS_TEST_KEYS)
  file(STRINGS "${_ops_test_key}" _ops_test_key_line LIMIT_COUNT 1 REGEX "^[A-Za-z0-9._-]+ [0-9a-f]+$")
  if(NOT _ops_test_key_line MATCHES "^([A-Za-z0-9._-]+) ([0-9a-f][0-9a-f]*)$")
    message(FATAL_ERROR "tests/data/ops/keys/test-ed25519.pub is not `<key id> <64 hex digits>`")
  endif()
  set(HEFESTO_OPS_TEST_KEY_ID "${CMAKE_MATCH_1}")
  set(HEFESTO_OPS_TEST_KEY_HEX "${CMAKE_MATCH_2}")
  string(LENGTH "${HEFESTO_OPS_TEST_KEY_HEX}" _ops_test_key_length)
  if(NOT _ops_test_key_length EQUAL 64)
    # A wrong length would otherwise drop the key from the ring silently.
    message(FATAL_ERROR "tests/data/ops/keys/test-ed25519.pub: the key is ${_ops_test_key_length} hex digits, not 64")
  endif()
  set(HEFESTO_OPS_TEST_KEYS_VALUE true)
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/keys.inc.in" "${_ops_generated}/hefesto_ops_keys.inc" @ONLY)
target_include_directories(hefesto_core PRIVATE "${_ops_generated}")

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/manifest.cpp
  ${CMAKE_CURRENT_LIST_DIR}/policy.cpp
  ${CMAKE_CURRENT_LIST_DIR}/semver.cpp)
