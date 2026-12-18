# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Plugin benchmarks (openspec/changes/m13-plugins design D23). Core only.
#   hefesto-bench-plugin-paint: paint enumeration of 10^7 tiles through the
#   core's plane walk, the C ABI and hf::PaintIter (task 4.5, Q-PLUGIN-1);
#   build/<preset>/bench/plugin/hefesto-bench-plugin-paint [--tiles N] [--gate]
# Owner: IO (paint_enum.cpp); later D23 benchmarks are added by PERF.

add_executable(hefesto-bench-plugin-paint paint_enum.cpp)
target_link_libraries(hefesto-bench-plugin-paint PRIVATE hefesto::core hefesto::plugin_abi)
hefesto_set_warnings(hefesto-bench-plugin-paint)

# hefesto-bench-plugin-breadcrumb: one breadcrumb open+close per callback, <= 50 ns (task 12.4, design D23);
#   build/<preset>/bench/plugin/hefesto-bench-plugin-breadcrumb [--calls N] [--gate]
add_executable(hefesto-bench-plugin-breadcrumb breadcrumb_write.cpp)
target_link_libraries(hefesto-bench-plugin-breadcrumb PRIVATE hefesto::core)
hefesto_set_warnings(hefesto-bench-plugin-breadcrumb)
