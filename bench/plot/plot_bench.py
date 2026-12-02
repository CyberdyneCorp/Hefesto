#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Plot throughput and memory, Hefesto against Magic (m10-plot-route design D21, task 14.1).

`hefesto-performance` "Plot and maze-route throughput", Plot: two workloads on
the `block` workload of bench/drc/drc_bench.py (every sky130_fd_sc_hd cell
placed once, in rows, root cell ``top``), with the box over the whole block
and every cell expanded (`expand`; unexpanded cells are plotted as outlines):

  postscript  `plot postscript block.ps`;
  pnm         `plot pnm block.pnm 4000` (4000 pixels wide, the default
              `pnmmaxmem` of 65536 KB).

Each tool runs a base script (technology, block, box) and an op script (the
same followed by the plot); bench/plot/harness.py has the conventions. perf.yml's
plot-bench job runs the scripts under callgrind, and bench/plot/plot_gate.py
gates Hefesto's op minus base at or below Magic's count, then at its recorded
baseline (bench/plot/baseline.json) + 2 %.

Without --emit, the scripts are timed (information) and their peak resident
sets measured: the memory of `plot pnm` (op's peak minus base's) must stay
within `pnmmaxmem` + 64 MiB (gated for Hefesto; Magic's is information and
only meaningful with --magic, not --magic-image). Every plot must write its
file.

  python3 bench/plot/plot_bench.py --hefesto-cli build/linux-release/src/cli/hefesto-cli \\
      --magic-image hefesto-golden:ci --json plot-bench.json

Exit status: 0 when every plot wrote its file and the memory gate is met, 1
otherwise, 2 on a setup error. Owner: PERF (openspec/changes/m10-plot-route/design.md D3).
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import harness  # noqa: E402

DRC_BENCH = harness.load_module("hefesto_drc_bench", harness.REPO / "bench" / "drc" / "drc_bench.py")
WORKLOADS = ("postscript", "pnm")
PNM_WIDTH = 4000
PNM_MAXMEM_KB = 64 * 1024  # Magic's PlotPNMmaxmem default (plot/plotPNM.c), unchanged by the scripts
MEMORY_MARGIN = 64 << 20  # the gate: pnmmaxmem + 64 MiB
MARGIN = 200  # internal units around the block in the plotted box
PREAMBLE = """tech load sky130A.tech -noprompt
drc off
snap internal
scalegrid 1 2
"""
PLACE = re.compile(r"^box (-?\d+) (-?\d+) -?\d+ -?\d+\ngetcell mag/(\S+)$", re.MULTILINE)


def block_box(mag_dir: Path, placement: str) -> tuple[int, int, int, int]:
    """The plotted box: the FIXED_BBOX extent of every placed cell, plus MARGIN on each side."""
    x1 = y1 = 0
    for x, y, stem in PLACE.findall(placement):
        bx0, by0, bx1, by1 = DRC_BENCH.fixed_bbox(mag_dir / f"{stem}.mag")
        x1, y1 = max(x1, int(x) + bx1 - bx0), max(y1, int(y) + by1 - by0)
    return -MARGIN, -MARGIN, x1 + MARGIN, y1 + MARGIN


def block_setup(mag_dir: Path) -> str:
    """Technology, block, the box over the block and every cell under it expanded (both tools plot and route
    only expanded subcells' paint)."""
    placement = DRC_BENCH.block_workload(mag_dir).placement
    x0, y0, x1, y1 = block_box(mag_dir, placement)
    return PREAMBLE + placement + f"box {x0} {y0} {x1} {y1}\nexpand\n"


def plot_workloads(mag_dir: Path) -> dict[str, harness.Workload]:
    setup = block_setup(mag_dir)
    return {
        "postscript": harness.Workload("postscript", setup, "plot postscript block.ps\n", "block.ps"),
        "pnm": harness.Workload("pnm", setup, f"plot pnm block.pnm {PNM_WIDTH}\n", "block.pnm"),
    }


def memory_limit() -> int:
    return PNM_MAXMEM_KB * 1024 + MEMORY_MARGIN


def result_row(timing: harness.Timing) -> dict:
    return {"s": round(timing.op_cost_s, 3), "peak_rss_delta": timing.peak_rss_delta,
            "output_size": timing.output_size,
            "runs": {"base_s": [round(r.elapsed_s, 3) for r in timing.base],
                     "op_s": [round(r.elapsed_s, 3) for r in timing.op],
                     "base_peak_rss": [r.peak_rss for r in timing.base],
                     "op_peak_rss": [r.peak_rss for r in timing.op]}}


def row_failures(name: str, row: dict) -> list[str]:
    failures = [f"{name}: {tool} wrote no plot" for tool in harness.TOOLS
                if tool in row and not row[tool]["output_size"]]
    hefesto = row.get("hefesto")
    if name == "pnm" and hefesto and hefesto["peak_rss_delta"] > memory_limit():
        failures.append(f"pnm: Hefesto's plot memory {hefesto['peak_rss_delta'] / 2**20:.1f} MiB is above "
                        f"pnmmaxmem + 64 MiB ({memory_limit() / 2**20:.0f} MiB)")
    return failures


def summary_line(name: str, row: dict) -> str:
    parts = [f"{tool} {r['s']:.3f} s, memory +{r['peak_rss_delta'] / 2**20:.1f} MiB, {r['output_size']} bytes"
             for tool, r in row.items()]
    if "hefesto" in row and "magic" in row and row["magic"]["s"] > 0:
        parts.append(f"ratio {row['hefesto']['s'] / row['magic']['s']:.2f} x (information)")
    return f"{name}: " + "; ".join(parts)


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    harness.add_common_arguments(parser, WORKLOADS)
    args = parser.parse_args(argv)
    harness.check_common_arguments(parser, args)
    return args


def prepare(work: Path, args: argparse.Namespace) -> list[harness.Workload] | None:
    try:
        mag_dir = DRC_BENCH.prepare(work, Path(args.pdk_root))
    except FileNotFoundError as error:
        print(f"plot_bench: {error}", file=sys.stderr)
        return None
    every = plot_workloads(mag_dir)
    return [every[name] for name in (args.workload or WORKLOADS)]


def run(workloads: list[harness.Workload], args: argparse.Namespace, work: Path) -> tuple[dict, list[str]]:
    results: dict[str, dict] = {}
    failures: list[str] = []
    for workload in workloads:
        row = {tool: result_row(harness.measure(tool, workload, args, work))
               for tool in harness.requested_tools(workload, args)}
        results[workload.name] = row
        failures += row_failures(workload.name, row)
        print(summary_line(workload.name, row), flush=True)
    return results, failures


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    if args.emit:
        work = Path(args.emit).resolve()
        work.mkdir(parents=True, exist_ok=True)
        workloads = prepare(work, args)
        if workloads is None:
            return 2
        print("\n".join(harness.emit(workloads, work)))
        return 0
    with tempfile.TemporaryDirectory(prefix="hefesto-plot-bench-") as tmp:
        workloads = prepare(Path(tmp), args)
        if workloads is None:
            return 2
        results, failures = run(workloads, args, Path(tmp))
    report = {**harness.machine(), "repeat": args.repeat, "memory_limit": memory_limit(), "results": results,
              "failures": failures}
    if args.json:
        Path(args.json).write_text(json.dumps(report, indent=2) + "\n")
    for failure in failures:
        print(f"plot_bench: {failure}", file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
