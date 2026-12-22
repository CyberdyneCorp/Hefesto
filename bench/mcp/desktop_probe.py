# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The desktop rows of bench/mcp (m11-agent-mcp-server design D20): runs the probe
``hefesto-bench-mcp-desktop`` (bench/mcp/desktop/, desktop builds only) and returns its workloads.

The probe prints one JSON object on standard output:

  {"workloads": {"desktop-frame-time": {"status", "p99_s", "median_s", "frames", "reads_per_s", "renderer"},
                 "desktop-approval-latency": {"status", "frames", "latency_s"}}}

and a failed row is {"status": "error", "reason": ...}. Without a probe both rows are ``pending`` (never
passed); a probe that fails, times out or prints something else gives both rows ``error``.
"""
from __future__ import annotations

import json
import subprocess
from pathlib import Path

ROWS = ("desktop-frame-time", "desktop-approval-latency")
TIMEOUT_S = 600


def _all(status: str, reason: str) -> dict:
    return {name: {"status": status, "reason": reason} for name in ROWS}


def parse(stdout: str) -> dict:
    """The probe's rows; a row it left out is an error."""
    try:
        workloads = json.loads(stdout)["workloads"]
    except (json.JSONDecodeError, KeyError, TypeError) as error:
        return _all("error", f"probe output: {error}")
    if not isinstance(workloads, dict):
        return _all("error", "probe output: workloads is not an object")
    return {name: workloads.get(name) or {"status": "error", "reason": "row missing from the probe output"}
            for name in ROWS}


def run(probe: str | None, cwd: Path | None = None, env: dict | None = None) -> dict:
    """The desktop rows: pending without a probe, else the probe's output."""
    if not probe:
        return _all("pending", "no desktop probe (hefesto-bench-mcp-desktop needs a desktop build)")
    if not Path(probe).is_file():
        return _all("pending", f"desktop probe {probe} not found")
    try:
        proc = subprocess.run([str(Path(probe).resolve())], cwd=cwd, env=env, capture_output=True, text=True,
                              timeout=TIMEOUT_S, check=False)
    except (subprocess.SubprocessError, OSError) as error:
        return _all("error", f"probe: {error}"[:300])
    if proc.returncode != 0 and not proc.stdout.strip():
        return _all("error", f"probe exit {proc.returncode}: {proc.stderr[-200:]}")
    return parse(proc.stdout)
