# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/shuttle (capability tapeout-shuttle-packages;
# openspec/changes/m13-tapeout-shuttle/design.md D3). Owner: SCAFFOLD (this
# file). Each subdirectory is owned by its workstream, added only once it
# exists, and builds its own executable once it has a *_test.cpp:
#   scaffold/  SCAFFOLD  hefesto_tapeout_shuttle_scaffold_tests  (data: tests/data/tapeout/shuttle/scaffold)
#   ports/     SCAFFOLD  hefesto_tapeout_shuttle_ports_tests     (data: tests/data/tapeout/shuttle/ports)
#   cmd/       CMD       hefesto_tapeout_shuttle_cmd_tests       (data: tests/data/tapeout/shuttle/cmd)
#   profile/   PROFILE   hefesto_tapeout_shuttle_profile_tests   (data: tests/data/tapeout/shuttle/profile)
#   meta/      META      hefesto_tapeout_shuttle_meta_tests      (data: tests/data/tapeout/shuttle/meta)
#   package/   PACKAGE   hefesto_tapeout_shuttle_package_tests   (data: tests/data/tapeout/shuttle/package)
# Each leaf calls hefesto_add_area_tests(tapeout_shuttle_<x> DATA_DIR tapeout/shuttle/<x>).

foreach(_shuttle_sub IN ITEMS scaffold ports cmd profile meta package)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_shuttle_sub}/CMakeLists.txt")
    add_subdirectory(${_shuttle_sub})
  endif()
endforeach()
