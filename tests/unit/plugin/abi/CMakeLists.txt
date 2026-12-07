# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The header compile matrix of hefesto/plugin.h (m13-plugins tasks.md 3.1,
# 3.6; PLUGIN-SDK-02's header part): for every C and C++ compiler found on
# the runner, the header compiles as C11 and as C++20 at -Wall -Wextra
# -pedantic -Werror, and a call of an HF_DEPRECATED function fails under
# -Werror. The compilers are the project's own plus gcc/g++ and clang/clang++
# by version where installed (GCC 13/14, Clang 17/18/19), each once by real
# path. Owner: ABI.

set(_plugin_header_includes
  -I${PROJECT_SOURCE_DIR}/src/sdk/include
  -I${CMAKE_BINARY_DIR}/src/sdk/include)

set(_c_compilers "${CMAKE_C_COMPILER}")
set(_cxx_compilers "${CMAKE_CXX_COMPILER}")
foreach(_name IN ITEMS gcc-14 gcc-13 gcc clang-19 clang-18 clang-17 clang)
  find_program(_found_${_name} NAMES ${_name} NO_CACHE)
  if(_found_${_name})
    list(APPEND _c_compilers "${_found_${_name}}")
  endif()
endforeach()
foreach(_name IN ITEMS g++-14 g++-13 g++ clang++-19 clang++-18 clang++-17 clang++)
  find_program(_found_${_name} NAMES ${_name} NO_CACHE)
  if(_found_${_name})
    list(APPEND _cxx_compilers "${_found_${_name}}")
  endif()
endforeach()

# hefesto_plugin_header_tests(<lang> <compilers...>)
function(hefesto_plugin_header_tests lang)
  set(_seen)
  set(_ids)
  foreach(_compiler IN LISTS ARGN)
    if(NOT _compiler)
      continue()
    endif()
    file(REAL_PATH "${_compiler}" _real)
    if(_real IN_LIST _seen)
      continue()
    endif()
    list(APPEND _seen "${_real}")
    # Two compilers with the same file name (Xcode's clang and the
    # /usr/bin/clang shim on macOS) get distinct test names.
    get_filename_component(_name "${_compiler}" NAME)
    set(_id "${_name}")
    set(_n 2)
    while(_id IN_LIST _ids)
      set(_id "${_name}-${_n}")
      math(EXPR _n "${_n} + 1")
    endwhile()
    list(APPEND _ids "${_id}")
    if(lang STREQUAL "c")
      add_test(NAME plugin-header.c11.${_id}
               COMMAND "${_compiler}" -std=c11 -Wall -Wextra -pedantic -Werror -fsyntax-only
                       ${_plugin_header_includes} -x c "${CMAKE_CURRENT_SOURCE_DIR}/header_compile_check.c")
      set_tests_properties(plugin-header.c11.${_id} PROPERTIES LABELS "unit;plugin-header")
    else()
      set(_flags -std=c++20 -Wall -Wextra -pedantic -Werror -Wconversion -Wsign-conversion -Wold-style-cast
                 -fsyntax-only ${_plugin_header_includes} -x c++)
      add_test(NAME plugin-header.cxx20.${_id}
               COMMAND "${_compiler}" ${_flags} "${CMAKE_CURRENT_SOURCE_DIR}/header_compile_check.cpp")
      add_test(NAME plugin-header.deprecated.${_id}
               COMMAND "${_compiler}" ${_flags} -DHF_CHECK_DEPRECATED
                       "${CMAKE_CURRENT_SOURCE_DIR}/header_compile_check.cpp")
      set_tests_properties(plugin-header.cxx20.${_id} plugin-header.deprecated.${_id}
                           PROPERTIES LABELS "unit;plugin-header")
      set_tests_properties(plugin-header.deprecated.${_id} PROPERTIES WILL_FAIL TRUE)
    endif()
  endforeach()
endfunction()

hefesto_plugin_header_tests(c ${_c_compilers})
hefesto_plugin_header_tests(cxx ${_cxx_compilers})
