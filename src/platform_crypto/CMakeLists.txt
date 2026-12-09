# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto_platform_crypto: Ed25519 verification and SHA-256
# (hefesto/platform/signature.hpp; Q-TAPEOUT-154, m13-operations design D4
# and D7; capability hefesto-licensing, requirement "Third-party libraries
# for cryptography, networking and data formats"). CryptoKit on macOS (a
# Swift bridge with @_cdecl exports; the root CMakeLists.txt enables Swift
# on Apple) and the pinned static libsodium (hefesto::sodium,
# cmake/Dependencies.cmake) on Linux. The macOS build contains no libsodium.
#
# Targets:
#   hefesto::platform_crypto_headers  the header only (the core may use it)
#   hefesto::platform_crypto          the implementation (executables, tests)
#
# Shared by m13-operations (update manifests) and m13-plugins (plugin
# packages). Owner: CRYPTO (openspec/changes/m13-operations, tasks 3.1-3.3).
if(TARGET hefesto_platform_crypto)
  return()
endif()

add_library(hefesto_platform_crypto_headers INTERFACE)
add_library(hefesto::platform_crypto_headers ALIAS hefesto_platform_crypto_headers)
target_include_directories(hefesto_platform_crypto_headers INTERFACE "${CMAKE_CURRENT_LIST_DIR}/include")
target_compile_features(hefesto_platform_crypto_headers INTERFACE cxx_std_20)

if(APPLE)
  # Directory-wide C/C++ options (HEFESTO_SANITIZERS adds -fsanitize=...) are
  # not swiftc options: limit them to the C family here.
  get_property(_hefesto_crypto_opts DIRECTORY PROPERTY COMPILE_OPTIONS)
  if(_hefesto_crypto_opts)
    list(TRANSFORM _hefesto_crypto_opts PREPEND "$<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:")
    list(TRANSFORM _hefesto_crypto_opts APPEND ">")
    set_property(DIRECTORY PROPERTY COMPILE_OPTIONS "${_hefesto_crypto_opts}")
  endif()

  add_library(hefesto_platform_crypto STATIC
    ${CMAKE_CURRENT_LIST_DIR}/src/signature_cryptokit.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/cryptokit_bridge.swift)
  target_compile_options(hefesto_platform_crypto PRIVATE
    $<$<AND:$<COMPILE_LANGUAGE:Swift>,$<BOOL:${HEFESTO_WARNINGS_AS_ERRORS}>>:-warnings-as-errors>)
  # swiftc does not read CMAKE_OSX_DEPLOYMENT_TARGET: name the target triple.
  if(CMAKE_OSX_DEPLOYMENT_TARGET)
    set(_hefesto_swift_arch "${CMAKE_OSX_ARCHITECTURES}")
    if(NOT _hefesto_swift_arch)
      set(_hefesto_swift_arch "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    target_compile_options(hefesto_platform_crypto PRIVATE
      "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-target ${_hefesto_swift_arch}-apple-macosx${CMAKE_OSX_DEPLOYMENT_TARGET}>")
  endif()
  # The Swift objects autolink swiftCore, CryptoKit and Foundation; the C++
  # linker needs the Swift library folders of the SDK and of the toolchain.
  execute_process(COMMAND xcrun --find swiftc OUTPUT_VARIABLE _hefesto_swiftc
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT _hefesto_swiftc)
    set(_hefesto_swiftc "${CMAKE_Swift_COMPILER}")
  endif()
  get_filename_component(_hefesto_swift_bin "${_hefesto_swiftc}" DIRECTORY)
  foreach(_dir IN ITEMS "${CMAKE_OSX_SYSROOT}/usr/lib/swift" "${_hefesto_swift_bin}/../lib/swift/macosx")
    if(IS_DIRECTORY "${_dir}")
      target_link_directories(hefesto_platform_crypto INTERFACE "${_dir}")
    endif()
  endforeach()
  target_link_libraries(hefesto_platform_crypto PRIVATE "-framework CryptoKit" "-framework Foundation")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_library(hefesto_platform_crypto STATIC ${CMAKE_CURRENT_LIST_DIR}/src/signature_sodium.cpp)
  target_link_libraries(hefesto_platform_crypto PRIVATE hefesto::sodium)
else()
  message(FATAL_ERROR "hefesto_platform_crypto: only macOS (CryptoKit) and Linux (libsodium) are supported")
endif()

add_library(hefesto::platform_crypto ALIAS hefesto_platform_crypto)
target_link_libraries(hefesto_platform_crypto PUBLIC hefesto::platform_crypto_headers)
hefesto_set_warnings(hefesto_platform_crypto)
