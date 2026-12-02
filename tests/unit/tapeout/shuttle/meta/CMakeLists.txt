# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/shuttle/meta (info.yaml YAML subset and Tiny Tapeout
# metadata). Owner: META (openspec/changes/m13-tapeout-shuttle/design.md D3).
# Every *_test.cpp here is compiled into hefesto_tapeout_shuttle_meta_tests.

hefesto_add_area_tests(tapeout_shuttle_meta DATA_DIR tapeout/shuttle/meta)
