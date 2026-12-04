# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/supply (supply maps and check, PDN_MACRO_CONNECTIONS, straps),
# included by digital/sources.cmake.
# Owner: PLACE.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/supply.cpp
  ${CMAKE_CURRENT_LIST_DIR}/pdn_detail.cpp
  ${CMAKE_CURRENT_LIST_DIR}/check_detail.cpp
  ${CMAKE_CURRENT_LIST_DIR}/strap_detail.cpp)
