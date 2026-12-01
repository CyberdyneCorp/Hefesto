# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of route/iroute. Owner: IROUTE (openspec/changes/m10-plot-route/design.md
# D3). Every *_test.cpp here is compiled into hefesto_route_iroute_tests;
# extra libraries or definitions go below.

hefesto_add_area_tests(route_iroute DATA_DIR route/iroute)

# route_test.cpp reads the private parts of `iroute route` (src/core/src/route/iroute/route.hpp).
target_include_directories(hefesto_route_iroute_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/core/src")
