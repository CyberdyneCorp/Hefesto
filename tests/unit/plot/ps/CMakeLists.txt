# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of plot/ps. Owner: PS (openspec/changes/m10-plot-route/design.md
# D3). Every *_test.cpp here is compiled into hefesto_plot_ps_tests;
# extra libraries or definitions go below.

hefesto_add_area_tests(plot_ps DATA_DIR plot/ps)

if(TARGET hefesto_plot_ps_tests)
  # The writer's private parts (plot/ps/writer.hpp) and the plot command
  # test session (tests/unit/plot/cmd/plot_fixture.hpp).
  target_include_directories(hefesto_plot_ps_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/core/src"
                                                           "${PROJECT_SOURCE_DIR}/tests/unit/plot/cmd")
endif()
