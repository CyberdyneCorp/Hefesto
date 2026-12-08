# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of hefesto::platform_crypto (CryptoKit on macOS, libsodium on
# Linux): RFC 8032 vectors, flipped bits, SHA-256 digests. Owner: CRYPTO
# (openspec/changes/m13-operations task 3.3).

hefesto_add_unit_test(hefesto_platform_crypto_tests
  SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/signature_test.cpp
  LIBS hefesto::platform_crypto)
target_include_directories(hefesto_platform_crypto_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
