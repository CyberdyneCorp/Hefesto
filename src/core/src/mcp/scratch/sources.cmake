# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# mcp/scratch: headless scratch-mode write redirection (m11-agent-mcp-server
# design D15; the desktop scratch session is round 2). Owner: SCRATCH.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/redirecting_file_system.cpp)
