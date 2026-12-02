# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/shuttle/scaffold. Owner: SCAFFOLD
# (openspec/changes/m13-tapeout-shuttle/design.md D3). Every *_test.cpp here
# is compiled into hefesto_tapeout_shuttle_scaffold_tests; extra libraries or
# definitions go below.

hefesto_add_area_tests(tapeout_shuttle_scaffold DATA_DIR tapeout/shuttle/scaffold)
