# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of mcp/tools/image (the image tools, task 13.5) and their
# catalogue specs, included by src/core/src/mcp/tools/sources.cmake.
# Owner: RUN-RES (m11-agent-mcp-server round 2).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/../catalogue/image.cpp
  ${CMAKE_CURRENT_LIST_DIR}/image_tools.cpp
  ${CMAKE_CURRENT_LIST_DIR}/png.cpp)
