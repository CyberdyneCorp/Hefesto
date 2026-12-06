# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# plugin/loader: NativeLoader interface, ELF and Mach-O dependency readers, static built-in table
# (openspec/changes/m13-plugins design D3). Owner: LOADER; created empty by
# SCAFFOLD. Add this module's files here; never edit plugin/sources.cmake.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp)
