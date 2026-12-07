# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# PLUGIN-SDK-02 (capability plugin-sdk, Requirement "Header guarantees", compile part): compiles the header
# probes with one C and one C++ compiler at -Wall -Wextra -pedantic -Werror; any diagnostic fails.
#   cmake -DCC=<c compiler> -DCXX=<c++ compiler> -DINCLUDES=<dir;dir> -DSOURCES=<dir> -DOUT=<dir>
#         [-DSYSROOT=<sdk>] -P header_matrix.cmake

set(_flags -Wall -Wextra -pedantic -Werror)
set(_inc "")
foreach(_dir IN LISTS INCLUDES)
  list(APPEND _inc "-I${_dir}")
endforeach()
if(SYSROOT)
  list(APPEND _inc -isysroot "${SYSROOT}")
endif()
file(MAKE_DIRECTORY "${OUT}")

function(_compile name compiler)
  execute_process(COMMAND "${compiler}" ${ARGN} ${_flags} ${_inc} -c -o "${OUT}/${name}.o"
                  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  if(NOT _status EQUAL 0 OR NOT "${_out}${_err}" STREQUAL "")
    message(FATAL_ERROR "${name}: ${compiler} ${ARGN}\n${_out}${_err}")
  endif()
  message(STATUS "${name}: ${compiler}: no diagnostic")
endfunction()

if(CC)
  _compile(plugin_h_c11 "${CC}" -std=c11 -x c "${SOURCES}/plugin_h.c")
endif()
# A toolchain that cannot compile its own standard headers against this SDK (Homebrew GCC whose fixed
# includes were made for a newer macOS SDK than the runner's Xcode, "_bounds.h: No such file") says nothing
# about plugin.hpp: the C++ rows are skipped with the reason, and the test reports SKIP.
function(_toolchain_works out compiler)
  file(WRITE "${OUT}/probe.cpp" "#include <cstdio>\n#include <iterator>\nint main() { return 0; }\n")
  execute_process(COMMAND "${compiler}" -std=c++20 ${_inc} -c -o "${OUT}/probe.o" "${OUT}/probe.cpp"
                  RESULT_VARIABLE _status OUTPUT_QUIET ERROR_VARIABLE _err)
  set(${out} "${_status}" PARENT_SCOPE)
  set(${out}_err "${_err}" PARENT_SCOPE)
endfunction()

if(CXX)
  _toolchain_works(_probe "${CXX}")
  if(NOT _probe EQUAL 0)
    message(STATUS "SKIP-TOOLCHAIN: ${CXX} cannot compile <cstdio> with this SDK; C++ rows skipped\n${_probe_err}")
    set(CXX "")
  endif()
endif()
if(CXX)
  _compile(plugin_h_cxx20 "${CXX}" -std=c++20 -x c++ "${SOURCES}/plugin_h.cpp")
  _compile(plugin_hpp_exceptions "${CXX}" -std=c++20 -x c++ "${SOURCES}/plugin_hpp.cpp")
  _compile(plugin_hpp_no_exceptions "${CXX}" -std=c++20 -fno-exceptions -x c++ "${SOURCES}/plugin_hpp.cpp")
  _compile(plugin_hpp_no_rtti "${CXX}" -std=c++20 -fno-rtti -x c++ "${SOURCES}/plugin_hpp.cpp")
endif()
