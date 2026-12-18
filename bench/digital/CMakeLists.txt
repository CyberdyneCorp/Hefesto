# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Digital-flow benchmark (openspec/changes/m10-digital-flow design D18, task
# 15.1). Core only: the workloads hefesto-cli cannot reach on its own, each
# timed in-process and reported as JSON (bench/digital/digital_bench.py runs
# them, bench/digital/digital_gate.py gates the report):
#   metrics      read_metrics_json of a generated final/metrics.json
#   magic-drc    read_magic_drc of a generated drc.magic.rpt
#   antenna      read_antenna of a generated antenna.rpt
#   log          LogView::open and the first page of a generated flow.log
#   mapping      map_violations of a generated drc.magic.rpt
#   runs         list_runs of a design with generated run folders
#   project-open open_project_blocks of a project with stored blocks
#   watch        RunWatcher::poll every 250 ms on a run the fake librelane grows
#   build/<preset>/bench/digital/hefesto-bench-digital --workload metrics --input FILE --json OUT
#
# Built only when the benchmark is enabled: perf.yml's digital-bench job configures
# with -DCMAKE_PROJECT_Hefesto_INCLUDE=bench/digital/enable.cmake (no option in the
# top-level CMakeLists.txt yet; the one-line option is an integration item).
# Owner: PERF (design D3).

# Sources by absolute path: this file is also included from the top-level
# directory (enable.cmake).
set(_hefesto_bench_digital_dir "${CMAKE_CURRENT_LIST_DIR}")
add_executable(hefesto-bench-digital
  "${_hefesto_bench_digital_dir}/main.cpp"
  "${_hefesto_bench_digital_dir}/watch.cpp"
  "${_hefesto_bench_digital_dir}/workloads.cpp")
set_target_properties(hefesto-bench-digital PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bench/digital")
target_link_libraries(hefesto-bench-digital
  PRIVATE
    hefesto::core
    nlohmann_json::nlohmann_json)
hefesto_set_warnings(hefesto-bench-digital)
