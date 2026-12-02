# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of schem/lvs (schematic-driven LVS and its cross-probing; M9 R9,
# openspec/changes/m9-lvs-simulation task 16.3). Owner: SCHEM (M9 R9). Every
# *_test.cpp here is compiled into hefesto_schem_lvs_tests.

hefesto_add_area_tests(schem_lvs DATA_DIR schem/lvs)
