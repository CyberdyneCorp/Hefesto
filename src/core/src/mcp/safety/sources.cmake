# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# mcp/safety: opt-in, grant, start checks, path sandboxing, audit log and
# provenance (m11-agent-mcp-server design D12). Owner: SAFETY.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/audit_log.cpp
  ${CMAKE_CURRENT_LIST_DIR}/optin.cpp
  ${CMAKE_CURRENT_LIST_DIR}/paths.cpp
  ${CMAKE_CURRENT_LIST_DIR}/provenance.cpp)
