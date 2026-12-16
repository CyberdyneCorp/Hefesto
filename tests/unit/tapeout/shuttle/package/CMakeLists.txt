# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/shuttle/package. Owner: PACKAGE
# (openspec/changes/m13-tapeout-shuttle/design.md D3). Every *_test.cpp here
# is compiled into hefesto_tapeout_shuttle_package_tests; the unzip helper
# of package_fixture.hpp needs zlib.

hefesto_add_area_tests(tapeout_shuttle_package DATA_DIR tapeout/shuttle/package)
target_link_libraries(hefesto_tapeout_shuttle_package_tests PRIVATE hefesto::zlib)
