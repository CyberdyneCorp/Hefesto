# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/shuttle/profile (program profiles: reader, validator,
# diff, Tiny Tapeout template selection, sources, registry, built-in data).
# Owner: PROFILE (openspec/changes/m13-tapeout-shuttle/design.md D3). Every
# *_test.cpp here is compiled into hefesto_tapeout_shuttle_profile_tests.

hefesto_add_area_tests(tapeout_shuttle_profile DATA_DIR tapeout/shuttle/profile)
