# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of the display area. Owner: VIEWER
# (openspec/changes/m1-core-viewer/design.md D2). Every *_test.cpp here is
# compiled into hefesto_display_tests; extra libraries or definitions go below.

hefesto_add_area_tests(display)

# M10 plot/route EXPORT (openspec/changes/m10-plot-route/design.md D10): view export tests.
add_subdirectory(export)
