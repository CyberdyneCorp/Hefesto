# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of extract/file. Owner: EXTNODE (openspec/changes/archive/2026-11-30-m7-extraction/design.md D2/D3).
# Every *_test.cpp here is compiled into hefesto_extract_file_tests;
# extra libraries or definitions go below.

hefesto_add_area_tests(extract_file DATA_DIR extract/file)
