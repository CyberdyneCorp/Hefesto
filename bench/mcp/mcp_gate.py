#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The D20 gates of the MCP server on a bench/mcp/mcp_bench.py result (m11-agent-mcp-server task 19.1).

  python3 bench/mcp/mcp_gate.py mcp-bench.json [--gates bench/mcp/gates.json] [--summary FILE]
  python3 bench/mcp/mcp_gate.py mcp-bench.json --record RUN --commit SHA [--baseline bench/mcp/baseline.json]

Each workload of gates.json is checked on the machines it lists (default: every machine); on another
machine it is information. A workload that failed to run, or that the result reports as ``skipped``
(no valgrind) or ``pending`` (no desktop probe), is a miss on a gating machine. The rows under the
gates file's ``pending`` (none since round 3) are listed as pending (not measured), never as passed. --record writes the result under
``machines.<machine>`` of the baseline file (the evidence of D20/D21; a record never changes a gate).

Exit status: 0 when every gating check passed, 1 when one missed, 2 on unreadable input.
"""
from __future__ import annotations

import argparse
import json
import operator
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OPS = {"<=": operator.le, ">=": operator.ge}


NOT_RUN = ("skipped", "pending")  # reported, never passed: a miss where the row gates, else information


def check_row(name: str, spec: dict, result: dict | None) -> tuple[str, str]:
    """(verdict, measured text) of one workload: pass, miss, failed, skipped, pending or missing."""
    if result is None:
        return "missing", "-"
    status = result.get("status")
    if status in NOT_RUN:
        return status, result.get("reason", "")[:120]
    if status != "ok":
        return "failed", (result.get("error") or result.get("reason") or "")[:120]
    measured, verdict = [], "pass"
    for field, op, value in spec["checks"]:
        got = result.get(field)
        ok = isinstance(got, (int, float)) and OPS[op](got, value)
        measured.append(f"{field}={got:.6g}" if isinstance(got, (int, float)) else f"{field}=?")
        verdict = verdict if ok else "miss"
    return verdict, ", ".join(measured)


def evaluate(result: dict, gates: dict) -> tuple[list[dict], bool]:
    machine = result.get("machine", "runner")
    rows, ok = [], True
    for name, spec in gates["workloads"].items():
        verdict, measured = check_row(name, spec, result["workloads"].get(name))
        gating = machine in spec.get("machines", [machine])
        if gating and verdict != "pass":
            ok = False
        rows.append({"workload": name, "target": spec["target"], "measured": measured, "verdict": verdict,
                     "gating": gating})
    for name, reason in gates.get("pending", {}).items():
        rows.append({"workload": name, "target": reason, "measured": "-", "verdict": "pending", "gating": False})
    return rows, ok


def table(rows: list[dict], machine: str) -> str:
    lines = [f"## MCP server performance ({machine})", "", "| Workload | Target | Measured | Verdict |",
             "|---|---|---|---|"]
    for row in rows:
        verdict = row["verdict"] if row["gating"] or row["verdict"] == "pending" else f"{row['verdict']} (information)"
        lines.append(f"| {row['workload']} | {row['target']} | {row['measured']} | {verdict} |")
    return "\n".join(lines) + "\n"


def record(result: dict, baseline_path: Path, run: str, commit: str) -> None:
    baseline = json.loads(baseline_path.read_text(encoding="utf-8")) if baseline_path.exists() else {}
    baseline.setdefault("machines", {})[result.get("machine", "runner")] = {
        "run": run, "commit": commit, "platform": result.get("platform", ""), "workloads": result["workloads"]}
    baseline_path.write_text(json.dumps(baseline, indent=2) + "\n", encoding="utf-8")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("result", type=Path)
    parser.add_argument("--gates", type=Path, default=HERE / "gates.json")
    parser.add_argument("--summary", type=Path)
    parser.add_argument("--record")
    parser.add_argument("--commit", default="")
    parser.add_argument("--baseline", type=Path, default=HERE / "baseline.json")
    args = parser.parse_args(argv)
    try:
        result = json.loads(args.result.read_text(encoding="utf-8"))
        gates = json.loads(args.gates.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        print(f"mcp_gate: {error}", file=sys.stderr)
        return 2
    rows, ok = evaluate(result, gates)
    text = table(rows, result.get("machine", "runner"))
    print(text)
    if args.summary:
        with args.summary.open("a", encoding="utf-8") as handle:
            handle.write(text)
    if args.record:
        record(result, args.baseline, args.record, args.commit)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
