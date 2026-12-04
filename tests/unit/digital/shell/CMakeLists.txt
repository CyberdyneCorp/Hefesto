# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# View-model tests of the digital-flow desktop screens (tests/unit/digital/shell/;
# openspec/changes/m10-digital-flow tasks 7.2, 7.3). Owner: SHELL. The Blocks
# panel and inspector, the Import Block sheet and the digital job host, the
# Place Block dialog, the Supply panel, the halo overlay and the Digital menu,
# headless over a fake DigitalBlockService. Desktop builds only (the view
# models live in hefesto_shell_desktop).

if(TARGET hefesto_shell_desktop)
  hefesto_add_unit_test(hefesto_digital_shell_tests
    SOURCES
      digital_blocks_test.cpp
      digital_import_test.cpp
      digital_place_supply_test.cpp
    LIBS
      hefesto::shell_desktop)
endif()
