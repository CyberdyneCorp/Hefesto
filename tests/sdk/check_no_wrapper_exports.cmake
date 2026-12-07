# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Task 4.1 (capability plugin-api, Requirement "Header-only C++20 wrapper"): a library built from a translation
# unit that includes hefesto/plugin.hpp, with the compiler's default visibility and no export list, exports no
# hf:: symbol; its one plugin symbol is hf_plugin_entry.
#   cmake -DLIBRARY=<file> -DNM=<nm> -DAPPLE=<bool> -P check_no_wrapper_exports.cmake

if(APPLE)
  set(_args -gU)
  set(_entry _hf_plugin_entry)
else()
  set(_args -D --defined-only)
  set(_entry hf_plugin_entry)
endif()
execute_process(COMMAND "${NM}" ${_args} "${LIBRARY}" OUTPUT_VARIABLE _raw RESULT_VARIABLE _status ERROR_VARIABLE _err)
if(NOT _status EQUAL 0)
  message(FATAL_ERROR "${NM} ${_args} ${LIBRARY} failed: ${_err}")
endif()
# Demangle with c++filt (Apple's nm has no -C); without it, match the Itanium form of namespace hf ("2hf").
find_program(_cxxfilt NAMES c++filt llvm-cxxfilt)
set(_demangled "${_raw}")
if(_cxxfilt)
  file(WRITE "${LIBRARY}.symbols.txt" "${_raw}")
  execute_process(COMMAND "${_cxxfilt}" INPUT_FILE "${LIBRARY}.symbols.txt" OUTPUT_VARIABLE _demangled)
  # A symbol of the wrapper is one whose own name is in namespace hf: "hf::f(...)", "R hf::f<T>(...)" (a
  # function template's demangled name starts with its return type) or "vtable for hf::X". A standard-library
  # template instantiated on an hf type, such as "void std::_Destroy_aux<false>::__destroy<hf::Value*>(...)"
  # (GCC 11 exports it weak), is the library's code, not the wrapper's.
  string(REPLACE ";" "\\;" _demangled "${_demangled}")
  string(REPLACE "\n" ";" _lines "${_demangled}")
  set(_wrapper "")
  foreach(_line IN LISTS _lines)
    string(REGEX REPLACE "^[0-9a-fA-F]* *[A-Za-z] " "" _name "${_line}")
    if(_name MATCHES "^(hf::|[^ ]+ hf::|.* for hf::)")
      list(APPEND _wrapper "${_line}")
    endif()
  endforeach()
else()
  string(REGEX MATCHALL "[^\n]*2hf[0-9][^\n]*" _wrapper "${_raw}")
endif()
if(_wrapper)
  string(REPLACE ";" "\n  " _wrapper "${_wrapper}")
  message(FATAL_ERROR "wrapper symbols exported from ${LIBRARY}:\n  ${_wrapper}")
endif()
if(NOT _raw MATCHES "[ \t]${_entry}(\n|$)")
  message(FATAL_ERROR "${LIBRARY} does not export ${_entry}")
endif()
message(STATUS "no hf:: symbol exported from ${LIBRARY}")
