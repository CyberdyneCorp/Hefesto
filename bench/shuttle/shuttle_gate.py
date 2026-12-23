#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Gates of the shuttle-bench job (m13-tapeout-shuttle design D15, task 12.1).

Reads the JSON shuttle_bench.py wrote and checks the D15 targets:

  tt-export  callgrind instructions of the export (op minus base) <= 1.10 x those of the views
             (gds write + lef write of the same top), the manifest hash left out (Q-TAPEOUT-340);
             wall time <= 1.0 s (M3 Pro target, information on another machine);
  cf-export  the same ratio against gds + lef + def write; peak RSS of the export <= 1.2 x the peak
             RSS of those three writes in one session (Q-TAPEOUT-338; `gds write` alone is reported);
  hash       200 MB copied and hashed at >= 300 MB/s on the M3 Pro, >= 250 MB/s on the CI
             runner (Q-TAPEOUT-340: the hash's own gate, since the export counts leave it out);
  zip        200 MB archived at >= 50 MB/s;
  validate   `shuttle validate` <= 200 ms;
  profiles   every built-in profile loaded <= 20 ms.

Instruction counts (with --callgrind) follow M7's rule: once baseline.json records a workload's
count for the machine, the gate is that count + 2 %; the ratio applies until then. Wall-time and
throughput targets are the M3 Pro's: on another machine they are reported, not gated (the M1 Mac,
the iPad and the CI runner are recorded, design D15), except the runner's hashing floor
(MACHINE_FLOORS).

  python3 bench/shuttle/shuttle_gate.py shuttle-bench.json [--baseline bench/shuttle/baseline.json]
      [--summary FILE] [--record RUN_ID --commit SHA]

--record writes the measured instruction counts of this machine into the baseline file (to commit).
Exit status: 0 when every gate holds, 1 otherwise.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
RATIO = 1.10
RSS_RATIO = 1.2
BASELINE_MARGIN = 1.02
TARGET_MACHINE = "m3-pro"
WALL_TARGETS = {"tt-export": 1.0, "validate": 0.2, "profiles": 0.02}
THROUGHPUT_TARGETS = {"hash": 300.0, "zip": 50.0}  # MB/s, M3 Pro
# Q-TAPEOUT-340: floors gated on other machines. The runner's hash floor is about half the slowest of
# the six ubuntu-24.04 runs of the current hash code (510..903 MB/s, perf runs 50947956011 to 51245679214):
# runner-to-runner spread passes, a hashing path twice as slow fails.
MACHINE_FLOORS = {"runner": {"hash": 250.0}}  # MB/s


def delta(rows: dict, op: str, key: str = "s") -> float | None:
    if op not in rows or "base" not in rows or rows[op].get(key) is None or rows["base"].get(key) is None:
        return None
    return rows[op][key] - rows["base"][key]


def instruction_check(name: str, rows: dict, recorded: int | None) -> tuple[str, bool] | None:
    export, views = delta(rows, "export", "instructions"), delta(rows, "views", "instructions")
    if export is None and views is None:
        return None  # a run without --callgrind
    if export is None or views is None or export <= 0 or views <= 0:
        # Perf run 50266987797: callgrind counted nothing outside the export; a ratio of nothing is no pass.
        return f"{name}: no instruction count of the export or the views (callgrind)", False
    if recorded:
        ok = export <= recorded * BASELINE_MARGIN
        return f"{name}: {export:,.0f} instructions, baseline {recorded:,} + 2 %", ok
    ok = export <= views * RATIO
    return (f"{name}: {export:,.0f} instructions = {export / views:.3f} x the views (<= {RATIO}; "
            "manifest hash left out, Q-TAPEOUT-340)"), ok


def rss_check(rows: dict) -> tuple[str, bool] | None:
    """Q-TAPEOUT-338: against the views' peak (gds + lef + def write); `gds write` alone for information."""
    if "export" not in rows or "views" not in rows:
        return None
    export, views = rows["export"]["peak_rss"], rows["views"]["peak_rss"]
    gds = rows.get("gds", {}).get("peak_rss")
    alone = f", {export / gds:.2f} x gds write alone (information)" if gds else ""
    return (f"cf-export: peak RSS {export / 2**20:.1f} MiB = {export / views:.2f} x the views (<= {RSS_RATIO}){alone}",
            export <= views * RSS_RATIO)


def wall_check(name: str, rows: dict, gated: bool) -> tuple[str, bool] | None:
    op = {"tt-export": "export", "validate": "validate", "profiles": "profiles"}[name]
    cost = rows[op]["s"] if name == "tt-export" else delta(rows, op)
    if cost is None:
        return None
    target = WALL_TARGETS[name]
    return f"{name}: {cost * 1000:.1f} ms (target {target * 1000:.0f} ms{'' if gated else ', information'})", \
        cost <= target or not gated


def throughput_target(name: str, machine: str) -> tuple[float, str, bool]:
    """The MB/s target of `name` on `machine`, its label and whether it is gated."""
    if machine == TARGET_MACHINE:
        return THROUGHPUT_TARGETS[name], "target", True
    floor = MACHINE_FLOORS.get(machine, {}).get(name)
    if floor is not None:
        return floor, f"{machine} floor", True
    return THROUGHPUT_TARGETS[name], "target", False


def throughput_check(name: str, rows: dict, size: int, machine: str) -> tuple[str, bool] | None:
    op = "big" if name == "hash" else "zip"
    cost = delta(rows, op)
    if cost is None:
        return None
    rate = size / 1e6 / cost if cost > 0 else float("inf")
    target, label, gated = throughput_target(name, machine)
    return f"{name}: {rate:.0f} MB/s ({label} >= {target:.0f}{'' if gated else ', information'})", \
        rate >= target or not gated


def checks(report: dict, baseline: dict) -> list[tuple[str, bool]]:
    results = report["results"]
    machine = report.get("machine_name", "runner")
    recorded = baseline.get(machine, {}).get("instructions", {})
    gated = machine == TARGET_MACHINE
    out: list[tuple[str, bool] | None] = []
    for name in ("tt-export", "cf-export"):
        if name in results:
            out.append(instruction_check(name, results[name], recorded.get(name)))
    if "cf-export" in results:
        out.append(rss_check(results["cf-export"]))
    for name in ("tt-export", "validate", "profiles"):
        if name in results:
            out.append(wall_check(name, results[name], gated))
    for name in ("hash", "zip"):
        if name in results:
            out.append(throughput_check(name, results[name], report.get("big_file_bytes", 0), machine))
    return [c for c in out if c is not None]


def record(report: dict, baseline: dict, run_id: str, commit: str) -> dict:
    machine = report.get("machine_name", "runner")
    counts = {name: int(d) for name in ("tt-export", "cf-export")
              if name in report["results"] and (d := delta(report["results"][name], "export", "instructions"))}
    baseline[machine] = {"instructions": counts, "run": run_id, "commit": commit}
    return baseline


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("report")
    parser.add_argument("--baseline", default=str(HERE / "baseline.json"))
    parser.add_argument("--summary")
    parser.add_argument("--record", metavar="RUN_ID")
    parser.add_argument("--commit", default="")
    args = parser.parse_args(argv)
    report = json.loads(Path(args.report).read_text(encoding="utf-8"))
    baseline_path = Path(args.baseline)
    baseline = json.loads(baseline_path.read_text(encoding="utf-8")) if baseline_path.is_file() else {}
    rows = checks(report, baseline)
    lines = ["## Shuttle export throughput (D15)", ""] + [f"- {'pass' if ok else 'FAIL'}: {text}" for text, ok in rows]
    if report.get("failed"):
        lines.append(f"- FAIL: scripts with an error status: {', '.join(report['failed'])}")
    print("\n".join(lines))
    if args.summary:
        with open(args.summary, "a", encoding="utf-8") as out:
            out.write("\n".join(lines) + "\n")
    if args.record:
        baseline_path.write_text(json.dumps(record(report, baseline, args.record, args.commit), indent=2) + "\n",
                                 encoding="utf-8")
    return 0 if all(ok for _, ok in rows) and not report.get("failed") else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
