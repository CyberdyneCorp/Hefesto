#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Gate on the callgrind instructions of each plot workload (m10-plot-route design D21, task 14.1).

`hefesto-performance` "Plot and maze-route throughput": for each workload of
bench/plot/plot_bench.py (``postscript``, ``pnm``), Hefesto's instructions (the
op script's total minus the base script's) must be at or below Magic 8.3.694's
on the x86_64 runner. Once a workload's baseline is recorded in
bench/plot/baseline.json, its gate is that baseline + 2 % and Magic's count is
information. The verdicts are bench/gds/gds_gate.py's and the recording rule is
bench/extract/extract_gate.py's (a workload above Magic's count is never
recorded). bench/route/route_gate.py runs the same gate over the route
workloads (``gate_main``).

Reads the callgrind output files of a profile directory, named
``callgrind.<tool>.<workload>.<base|op>`` (tool hefesto or magic):

  python3 bench/plot/plot_gate.py plot-bench [--baseline bench/plot/baseline.json]
  --record RUN --commit SHA   writes the passing counts at or below Magic's into the baseline file

Exit status: 0 when every workload is within its gate, 1 when one is above it,
2 when a count needed for a gate is missing. Used by the plot-bench job of
.github/workflows/perf.yml.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from harness import load_module  # noqa: E402

GDS_GATE = load_module("hefesto_gds_gate", HERE.parent / "gds" / "gds_gate.py")
EXTRACT_GATE = load_module("hefesto_extract_gate", HERE.parent / "extract" / "extract_gate.py")
WORKLOADS = ("postscript", "pnm")


def parse_args(name: str, workloads: tuple[str, ...], baseline: Path, argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(prog=name, description=f"{name}: callgrind instruction gate, op minus base")
    parser.add_argument("profile_dir", type=Path)
    parser.add_argument("--baseline", type=Path, default=baseline)
    parser.add_argument("--tolerance", type=float, default=GDS_GATE.TOLERANCE)
    parser.add_argument("--workload", action="append", choices=workloads,
                        help="gate only these workloads (repeatable; default all)")
    parser.add_argument("--record", metavar="RUN", help="record the passing counts as baselines (Performance run id)")
    parser.add_argument("--commit", default="", help="with --record: the commit the run measured")
    return parser.parse_args(argv)


def gate_main(name: str, workloads: tuple[str, ...], baseline: Path, argv: list[str]) -> int:
    args = parse_args(name, workloads, baseline, argv)
    judged = EXTRACT_GATE.verdicts(args.profile_dir, GDS_GATE.load_baselines(args.baseline),
                                   args.workload or list(workloads), args.tolerance)
    print(GDS_GATE.report(judged))
    status = GDS_GATE.exit_status(judged)
    if status == 2:
        print(f"{name}: a count needed for a gate is missing (see the table)", file=sys.stderr)
    if args.record and status != 2:
        skipped = EXTRACT_GATE.record(args.baseline, judged, args.record, args.commit)
        print(f"{name}: recorded {len(judged) - len(skipped)} baseline(s) in {args.baseline}"
              + (f"; not recorded (above the gate or above Magic): {', '.join(skipped)}" if skipped else ""))
    return status


def main(argv: list[str]) -> int:
    return gate_main("plot_gate", WORKLOADS, HERE / "baseline.json", argv)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
