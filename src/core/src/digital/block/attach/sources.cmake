# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/block/attach (attachments, DEF inspection, detach),
# included by digital/sources.cmake.
# Owner: PLACE workstream (tasks 4.6, 4.8 of round 1).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/attach.cpp
  # PLACE (task 4.6): digital::detach, declared in attach.hpp, lives beside the representations.
  ${CMAKE_CURRENT_LIST_DIR}/../rep/detach.cpp)
