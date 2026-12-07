# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The <target>_check_exports test of hefesto_add_plugin (m13-plugins design D6; PLUGIN-ABI-01, PLUGIN-SDK-01):
# fails unless the plugin library exports exactly `hf_plugin_entry`.
#   cmake -DLIBRARY=<file> -DNM=<nm> -DAPPLE=<bool> -P HefestoCheckExports.cmake

if(NOT LIBRARY OR NOT EXISTS "${LIBRARY}")
  message(FATAL_ERROR "check_exports: library '${LIBRARY}' not found")
endif()
if(NOT NM)
  set(NM nm)
endif()
if(APPLE)
  set(_args -gU)              # external, defined
  set(_entry _hf_plugin_entry)
else()
  set(_args -D --defined-only)
  set(_entry hf_plugin_entry)
endif()
execute_process(COMMAND "${NM}" ${_args} "${LIBRARY}" OUTPUT_VARIABLE _out ERROR_VARIABLE _err
                RESULT_VARIABLE _status)
if(NOT _status EQUAL 0)
  message(FATAL_ERROR "check_exports: ${NM} ${_args} ${LIBRARY} failed (${_status}): ${_err}")
endif()
string(REPLACE "\n" ";" _lines "${_out}")
set(_symbols "")
foreach(_line IN LISTS _lines)
  # "<address> <type> <name>"; absolute (A) entries are version nodes or linker-defined, not code.
  if(_line MATCHES "^[0-9a-fA-F]* *([A-Za-z]) (.+)$")
    if(NOT CMAKE_MATCH_1 STREQUAL "A")
      list(APPEND _symbols "${CMAKE_MATCH_2}")
    endif()
  endif()
endforeach()
if(NOT _symbols STREQUAL "${_entry}")
  message(FATAL_ERROR "check_exports: ${LIBRARY} exports [${_symbols}]; expected exactly ${_entry}")
endif()
message(STATUS "check_exports: ${LIBRARY} exports only ${_entry}")
