# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# mcp/tools: the transport-free tool registry, the call context, results,
# the undo step of a call (m11-agent-mcp-server design D4, D8). The root
# files and args/ are owned by the TOOLS root (CORE workstream); builtin.cpp
# and the subdirectories read/, edit/, run/, image/ by their workstreams,
# included here only once they exist. Never edit this file for those: add
# files to your subdirectory's sources.cmake.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/call_context.cpp
  ${CMAKE_CURRENT_LIST_DIR}/grant.cpp
  ${CMAKE_CURRENT_LIST_DIR}/registry.cpp
  ${CMAKE_CURRENT_LIST_DIR}/tcl_result_text.cpp
  ${CMAKE_CURRENT_LIST_DIR}/tool_result.cpp
  ${CMAKE_CURRENT_LIST_DIR}/undo_step.cpp)

# tcl_result_text.cpp converts through the Tcl binding (Tcl_Obj, tcl.h).
target_link_libraries(hefesto_core PRIVATE hefesto::tcl)

if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/builtin.cpp")
  target_sources(hefesto_core PRIVATE ${CMAKE_CURRENT_LIST_DIR}/builtin.cpp)
endif()

foreach(_mcp_tools_sub IN ITEMS args read edit run image)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_mcp_tools_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_mcp_tools_sub}/sources.cmake")
  endif()
endforeach()
