# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/install (LibreLane installations, the version query,
# the tested set, pdk_hashes.yaml, the login environment), included by
# digital/sources.cmake.
# Owner: RUN.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp
  ${CMAKE_CURRENT_LIST_DIR}/settings.cpp)
