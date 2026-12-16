#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The D18 gates of the digital flow on a bench/digital/digital_bench.py result (m10-digital-flow task 15.1).

  python3 bench/digital/digital_gate.py digital-bench.json [--gates bench/digital/gates.json] [--summary FILE]
      [--callgrind DIR] [--record RUN --commit SHA] [--baseline bench/digital/baseline.json]

Each workload of gates.json is checked on the machines it lists (default: every machine); on another machine it is
information (D18: the spm and large-block import rows gate on the M3 Pro only, and are recorded on the runner). A
check's value may name another workload's field (``"large-import.seconds"``: the representation switch back to full
is at most the import's time). A workload that failed to run, or that a gating row needs and is missing, is a miss.

``--callgrind DIR`` adds the ``gds write`` instruction gate: ``callgrind.<hefesto|magic>.gdswrite.<base|op>`` in DIR
(perf.yml's digital-bench job), Hefesto's op minus base at most Magic's; once ``callgrind.gds-write`` is recorded in
the baseline, also at most that baseline + 2 %. Magic's count keeps gating: a baseline recorded while Hefesto was
above it does not waive the row (D18: recording a baseline does not waive a gate).

``--record`` writes the result under ``machines.<machine>`` of the baseline file, with the gds write count when
``--callgrind`` was given (the evidence of D18/D20; a record never changes a gate).

Exit status: 0 when every gating check passed, 1 when one missed, 2 on unreadable input.
"""
from __future__ import annotations

import argparse
import json
import operator
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OPS = {"<=": operator.le, ">=": operator.ge}
TOTALS = re.compile(r"^(?:totals|summary):\s*(\d+)", re.MULTILINE)


# --- workloads ---------------------------------------------------------------------------------------------------

def resolve(value, workloads: dict):
    """A check's limit: a number, or the ``workload.field`` it names (None when that is not measured)."""
    if not isinstance(value, str):
        return value
    name, _, field = value.partition(".")
    got = workloads.get(name, {}).get(field)
    return got if isinstance(got, (int, float)) else None


def check_row(spec: dict, result: dict | None, workloads: dict) -> tuple[str, str]:
    """(verdict, measured text) of one workload: pass, miss, failed or missing."""
    if result is None:
        return "missing", "-"
    if result.get("status") != "ok":
        return "failed", str(result.get("error", ""))[:160]
    measured, verdict = [], "pass"
    for field, op, value in spec["checks"]:
        got, limit = result.get(field), resolve(value, workloads)
        numeric = isinstance(got, (int, float)) and limit is not None
        measured.append(f"{field}={got:.6g}" if isinstance(got, (int, float)) else f"{field}=?")
        verdict = verdict if numeric and OPS[op](got, limit) else "miss"
    return verdict, ", ".join(measured)


def evaluate(result: dict, gates: dict) -> tuple[list[dict], bool]:
    machine = result.get("machine", "runner")
    workloads = result.get("workloads", {})
    full_size = result.get("scale", 1) == 1  # a --scale smoke run never gates
    rows, ok = [], True
    for name, spec in gates["workloads"].items():
        verdict, measured = check_row(spec, workloads.get(name), workloads)
        gating = full_size and machine in spec.get("machines", [machine])
        ok = ok and (verdict == "pass" or not gating)
        rows.append({"workload": name, "target": spec["target"], "measured": measured, "verdict": verdict,
                     "gating": gating})
    return rows, ok


# --- callgrind ---------------------------------------------------------------------------------------------------

def read_total(path: Path) -> int | None:
    try:
        match = TOTALS.search(path.read_text(errors="replace"))
    except OSError:
        return None
    return int(match.group(1)) if match else None


def operation_cost(profile: Path, tool: str) -> int | None:
    base = read_total(profile / f"callgrind.{tool}.gdswrite.base")
    op = read_total(profile / f"callgrind.{tool}.gdswrite.op")
    return None if base is None or op is None else op - base


def recorded_count(baseline: dict) -> int | None:
    value = baseline.get("callgrind", {}).get("gds-write", {}).get("hefesto")
    return value if isinstance(value, int) else None


def callgrind_row(profile: Path, gates: dict, baseline: dict) -> tuple[dict, dict]:
    """The gds write row and the counts measured (for --record)."""
    spec = gates["callgrind"]["gds-write"]
    hefesto, magic = operation_cost(profile, "hefesto"), operation_cost(profile, "magic")
    recorded = recorded_count(baseline)
    from_baseline = int(recorded * (1 + spec["tolerance"])) if recorded is not None else None
    limit = min(magic, from_baseline) if magic is not None and from_baseline is not None else magic
    source = "baseline + 2 %" if from_baseline is not None and limit == from_baseline else "Magic"
    measured = f"hefesto={hefesto}, magic={magic}, limit={limit} ({source})"
    verdict = "pass" if hefesto is not None and limit is not None and hefesto <= limit else "miss"
    if hefesto is None or limit is None:
        verdict = "missing"
    row = {"workload": "gds-write", "target": spec["target"], "measured": measured, "verdict": verdict,
           "gating": True}
    return row, {"hefesto": hefesto, "magic": magic}


# --- output ------------------------------------------------------------------------------------------------------

def table(rows: list[dict], machine: str) -> str:
    lines = [f"## Digital flow performance ({machine}; m10-digital-flow design D18)", "",
             "| Workload | Target | Measured | Verdict |", "|---|---|---|---|"]
    for row in rows:
        verdict = row["verdict"] if row["gating"] else f"{row['verdict']} (information)"
        lines.append(f"| {row['workload']} | {row['target']} | {row['measured']} | {verdict} |")
    return "\n".join(lines) + "\n"


def load_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}


def record(result: dict, baseline_path: Path, run: str, commit: str, counts: dict | None) -> None:
    baseline = load_json(baseline_path)
    machine = result.get("machine", "runner")
    baseline.setdefault("machines", {})[machine] = {
        "run": run, "commit": commit, "platform": result.get("platform", ""), "cpus": result.get("cpus"),
        "scale": result.get("scale", 1), "workloads": result["workloads"]}
    if counts is not None and counts.get("hefesto") is not None and machine == "runner":
        baseline.setdefault("callgrind", {})["gds-write"] = {"run": run, "commit": commit, **counts}
    baseline_path.write_text(json.dumps(baseline, indent=2) + "\n", encoding="utf-8")


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("result", type=Path)
    parser.add_argument("--gates", type=Path, default=HERE / "gates.json")
    parser.add_argument("--summary", type=Path)
    parser.add_argument("--callgrind", type=Path, help="folder of the gds write callgrind outputs")
    parser.add_argument("--record")
    parser.add_argument("--commit", default="")
    parser.add_argument("--baseline", type=Path, default=HERE / "baseline.json")
    return parser.parse_args(argv)


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    try:
        result = load_json(args.result)
        gates = load_json(args.gates)
        baseline = load_json(args.baseline)
    except (OSError, json.JSONDecodeError) as error:
        print(f"digital_gate: {error}", file=sys.stderr)
        return 2
    if "workloads" not in result:
        print(f"digital_gate: {args.result}: no workloads", file=sys.stderr)
        return 2
    rows, ok = evaluate(result, gates)
    counts = None
    if args.callgrind:
        row, counts = callgrind_row(args.callgrind, gates, baseline)
        rows.append(row)
        ok = ok and row["verdict"] == "pass"
    text = table(rows, result.get("machine", "runner"))
    print(text)
    if args.summary:
        with args.summary.open("a", encoding="utf-8") as handle:
            handle.write(text)
    if args.record and result.get("scale", 1) != 1:
        print("digital_gate: a --scale run is not recorded", file=sys.stderr)
        return 2
    if args.record:
        record(result, args.baseline, args.record, args.commit, counts)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
