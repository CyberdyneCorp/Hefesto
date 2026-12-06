# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of ops/templates (template model, reader, registry,
# instantiation), included by ops/sources.cmake. Every .cpp file of this
# folder is compiled (glob), so the PROJECT workstream adds files without
# editing shared CMake.
#
# Owner: PROJECT (stub by SCAFFOLD).

file(GLOB _ops_templates_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")
list(SORT _ops_templates_sources)
target_sources(hefesto_core PRIVATE ${_ops_templates_sources})
