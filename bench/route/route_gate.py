#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Gate on the callgrind instructions of each maze-route workload (m10-plot-route design D21, task 14.2).

`hefesto-performance` "Plot and maze-route throughput", Maze route: each routed
LEG-MZ case and the 20-net `mazeroute` workload of bench/route/route_bench.py,
Hefesto's op minus base at or below Magic 8.3.694's count on the x86_64
runner, then at its baseline (bench/route/baseline.json) + 2 %. The gate is
bench/plot/plot_gate.py's (``gate_main``).

  python3 bench/route/route_gate.py route-bench [--workload LEG-MZ-03 ...] [--record RUN --commit SHA]

Exit status: 0 when every workload is within its gate, 1 when one is above it,
2 when a count needed for a gate is missing. Used by the route-bench job of
.github/workflows/perf.yml.
"""

from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "plot"))

import plot_gate  # noqa: E402
import route_bench  # noqa: E402


def main(argv: list[str]) -> int:
    return plot_gate.gate_main("route_gate", route_bench.CALLGRIND_WORKLOADS, HERE / "baseline.json", argv)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
