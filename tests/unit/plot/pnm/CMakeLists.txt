# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of plot/pnm. Owner: PNM (openspec/changes/m10-plot-route/design.md
# D3). Every *_test.cpp here is compiled into hefesto_plot_pnm_tests;
# extra libraries or definitions go below.

hefesto_add_area_tests(plot_pnm DATA_DIR plot/pnm)

# The plan, kernel and raster tests include the writer's private header
# (src/core/src/plot/pnm/raster.hpp, namespace hefesto::plot::pnm_detail).
target_include_directories(hefesto_plot_pnm_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/core/src")
