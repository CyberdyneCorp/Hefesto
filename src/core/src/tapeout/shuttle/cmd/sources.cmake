# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# tapeout/shuttle/cmd: the `shuttle` command and hefesto-cli --shuttle
# (openspec/changes/m13-tapeout-shuttle/design.md D10). Owner: CMD (created
# by SCAFFOLD with stubs answering CORE-NOTIMPL-011).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/commands.cpp)
