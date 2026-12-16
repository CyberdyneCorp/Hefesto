#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Workloads of the MCP server (openspec/changes/m11-agent-mcp-server design D20, task 19.1).

Runs ``hefesto-cli mcp`` on a sky130A project (the MCP golden fixture ``sky130A``, staged from the pinned
PDK set) through the pipelined client of ``pipeclient.py`` and writes one JSON record per workload:

  start-initialize    process start to the ``initialize`` response, against plain ``hefesto-cli``
                      startup on the same project (a script that only quits); median of --repeat runs
  tools-list          ``tools/list`` with every class granted, median round trip
  set-box-overhead    per-call round trip of ``set_box`` over --calls sequential calls (median, p99)
                      minus the per-command time of ``box values`` in a script
  paint-calls         --calls ``paint`` calls of one rectangle, pipelined in bursts (see below)
  paint-10k-rects     one ``paint`` call with 10,000 rectangles against the equivalent script
  query-region-1m     ``query_region`` of a 1,000,000-tile cell (cells.py), 10,000-item page
  cancel-drc, cancel-extract  ``notifications/cancelled`` sent to a running ``drc_check`` / ``extract`` on
                      the 300 x 300 grid (drc_check) and the 1,000,000-tile cell (extract, which finishes too fast on the grid); latency = the answer of the next queued call minus the cancel
  view-image-inv, view-image-1m  ``view_image`` 1,024 px wide of sky130_fd_sc_hd__inv_1 and of the
                      1,000,000-tile cell (cell already open): 3 discarded warm-up calls, then the
                      median of 15 timed calls; max_s, p90_s and the warm-up times are information
                      (Q-AGENT-72)
  peak-rss            the server's peak resident set over a session (open the 300 x 300 grid, 1,000
                      paints) minus the same commands run as a script without MCP
  drc-check-callgrind callgrind instructions of an MCP process (open the all-cells block of bench/drc,
                      one ``drc_check``) over those of the equivalent script (callgrind_drc.py,
                      Q-AGENT-73); ``skipped`` without valgrind
  desktop-frame-time, desktop-approval-latency  from the desktop probe ``hefesto-bench-mcp-desktop``
                      (--desktop-probe, desktop_probe.py); ``pending`` without one

Bursts (Q-AGENT-64): the server allows 64 queued or running requests per connection and 100 tool calls
per 1 s window (Q-AGENT-23), so calls are pipelined in bursts of 60 (under the 64) and paced to the window;
throughput is calls / the summed burst times (service rate), and the paced wall time is recorded too.

  python3 bench/mcp/mcp_bench.py --hefesto-cli build/linux-release/src/cli/hefesto-cli --json mcp-bench.json \
      [--desktop-probe build/.../hefesto-bench-mcp-desktop]

Exit status: 0 when every workload ran (skipped and pending rows included), 1 when one failed, 2 on a
setup error (PDK set missing).
Owner: DOCS workstream (m11-agent-mcp-server round 2); PERF (round 3).
"""
from __future__ import annotations

import argparse
import json
import platform
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from collections import deque
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
for extra in (HERE, REPO / "tools" / "golden"):
    if str(extra) not in sys.path:
        sys.path.insert(0, str(extra))

import callgrind_drc  # noqa: E402
import cells  # noqa: E402
import desktop_probe  # noqa: E402
from pipeclient import BenchError, Client, run_reaped  # noqa: E402

BURST = 60           # below Limits::max_pending_per_connection (64): a call that answered may still count
WINDOW_CALLS = 100   # Limits::max_calls_per_window
WINDOW_S = 1.05      # Limits::rate_window (1 s) plus a margin for the pipe
FAILED = ("failed", "error")  # statuses that fail the run (skipped and pending rows do not)
SCRIPT_ARGS = ["--no-log", "--project", ".", "--diagnostics=magic", "--magic", "-dnull", "-noconsole"]


def percentile(values: list[float], fraction: float) -> float:
    ordered = sorted(values)
    index = min(len(ordered) - 1, max(0, round(fraction * (len(ordered) - 1))))
    return ordered[index]


class Pacer:
    """Keeps at most WINDOW_CALLS tool calls in any WINDOW_S window (the server's rate limit)."""

    def __init__(self, calls: int = WINDOW_CALLS, window_s: float = WINDOW_S):
        self.calls, self.window_s, self.sent = calls, window_s, deque()

    def admit(self, count: int) -> None:
        while len(self.sent) + count > self.calls:
            wait = self.sent[0] + self.window_s - time.perf_counter()
            if wait > 0:
                time.sleep(wait)
            self.sent.popleft()
        now = time.perf_counter()
        self.sent.extend([now] * count)


class Workspace:
    """A sky130A project (tools/golden/mcp_client/workspace.py) with the user's opt-in for every class."""

    def __init__(self, cli: str, root: Path):
        from mcp_client import workspace as golden_ws

        self.cli, self.root = cli, root
        self.env = golden_ws.run_env(root)
        self.project = golden_ws.build_project("sky130A", root / "project", True, {})
        cells.write_grid(self.project / "grid.mag", 300)
        cells.write_grid(self.project / "grid1m.mag", 1000)
        enable = [cli, "mcp", "enable", "--project", str(self.project), "--yes", "--classes", "read,edit,run"]
        subprocess.run(enable, cwd=self.project, env=self.env, check=True, capture_output=True, timeout=120)

    def client(self) -> Client:
        client = Client([self.cli, "mcp", "--project", str(self.project)], self.project, self.env)
        client.initialize()
        return client

    def script(self, text: str, prefix: tuple[str, ...] | list[str] = ()) -> tuple[float, int]:
        """Runs a Tcl script through ``hefesto-cli --magic`` (under ``prefix``, e.g. valgrind); returns its
        wall time and peak RSS (bytes)."""
        path = self.project / "bench.tcl"
        path.write_text(text + "\nquit -noprompt\n", encoding="utf-8")
        seconds, rss, status = run_reaped([*prefix, self.cli, *SCRIPT_ARGS, path.name], self.project, self.env)
        if status != 0:
            raise BenchError(f"script exit {status}: {text[:80]!r}")
        return seconds, rss


# ---- workloads -----------------------------------------------------------------------------------

def start_initialize(ws: Workspace, repeat: int) -> dict:
    mcp, plain = [], []
    for _ in range(repeat):
        client = Client([ws.cli, "mcp", "--project", str(ws.project)], ws.project, ws.env)
        mcp.append(client.initialize())
        client.finish()
        plain.append(ws.script("")[0])
    return {"seconds": statistics.median(mcp), "plain_seconds": statistics.median(plain),
            "ratio": statistics.median(mcp) / statistics.median(plain)}


def tools_list(ws: Workspace, repeat: int) -> dict:
    client = ws.client()
    times = [client.roundtrip(client.request(client.next_id(), "tools/list"))[0] for _ in range(repeat)]
    client.finish()
    return {"seconds": statistics.median(times)}


def _box_words(rect: list[float]) -> str:
    return " ".join(f"{v}um" for v in rect)


def set_box_overhead(ws: Workspace, calls: int) -> dict:
    client, pacer, times = ws.client(), Pacer(), []
    for i in range(calls):
        pacer.admit(1)
        rect = [0, 0, 1 + i % 7, 1]
        times.append(client.call("set_box", {"rect": rect})[0])
    client.finish()
    base = ws.script("load grid")[0]
    lines = "\n".join(f"box values {_box_words([0, 0, 1 + i % 7, 1])}" for i in range(calls))
    direct = (ws.script("load grid\n" + lines)[0] - base) / calls
    return {"median_s": statistics.median(times) - direct, "p99_s": percentile(times, 0.99) - direct,
            "direct_s": direct, "calls": calls}


def _burst(client: Client, pacer: Pacer, messages: list[dict]) -> float:
    pacer.admit(len(messages))
    sent = client.send_many(messages)
    last = max(client.response(m["id"]).at for m in messages)
    for m in messages:
        body = client.response(m["id"]).body
        if "error" in body or body["result"].get("isError"):
            raise BenchError(f"paint {m['id']}: {json.dumps(body)[:200]}")
    return last - sent


def paint_calls(ws: Workspace, calls: int) -> dict:
    client, pacer = ws.client(), Pacer()
    client.call("new_cell", {"cell": "pc"})
    rects = cells.rects_um(calls, columns=200)
    busy, start = 0.0, time.perf_counter()
    for first in range(0, calls, BURST):
        chunk = [client.call_message("paint", {"cell": "pc", "layer": "metal1", "rects": [r]})
                 for r in rects[first:first + BURST]]
        busy += _burst(client, pacer, chunk)
    wall = time.perf_counter() - start
    client.finish()
    return {"calls_per_s": calls / busy, "busy_s": busy, "paced_wall_s": wall, "calls": calls}


def paint_10k_rects(ws: Workspace, count: int = 10_000) -> dict:
    rects = cells.rects_um(count)
    client = ws.client()
    client.call("new_cell", {"cell": "pr"})
    seconds = client.call("paint", {"cell": "pr", "layer": "metal1", "rects": rects})[0]
    client.finish()
    base = ws.script("cellname create pr\nload pr")[0]
    body = "\n".join(f"box values {_box_words(r)}\npaint metal1" for r in rects)
    script = ws.script("cellname create pr\nload pr\n" + body)[0] - base
    return {"seconds": seconds, "script_seconds": script, "ratio": seconds / script}


def query_region_1m(ws: Workspace) -> dict:
    client = ws.client()
    load = client.call("open_cell", {"cell": "grid1m"}, timeout_s=1800)[0]
    seconds, body = client.call("query_region", {"cell": "grid1m", "include": ["paint"], "limit": 10_000})
    client.finish()
    items = len(body["result"].get("structuredContent", {}).get("items", []))
    return {"seconds": seconds, "items": items, "open_seconds": load}


def _wait_until_running(client: Client, call: dict, start: int, delay_s: float | None) -> None:
    """Until the call's first progress notification, or ``delay_s`` after the send (``extract`` reports
    its first progress only after ``extract all``, the long part)."""
    if delay_s is not None:
        time.sleep(delay_s)
        return
    token = call["params"]["_meta"]["progressToken"]
    try:
        client.wait(lambda b: b.get("method") == "notifications/progress"
                    and b["params"].get("progressToken") == token, 120, start)
    except BenchError:
        raise BenchError(f"{call['params']['name']}: no progress before its end") from None


def _cancel_once(client: Client, tool: str, arguments: dict, delay_s: float | None) -> float:
    start = len(client.messages)
    call = client.call_message(tool, arguments, token=f"c{client._next_id + 1}")
    client.send(call)
    _wait_until_running(client, call, start, delay_s)
    if json.dumps(call["id"]) in client.responses:
        raise BenchError(f"{tool} finished before the cancel")
    follow = client.call_message("get_selection", {})
    cancelled = client.send_many([{"jsonrpc": "2.0", "method": "notifications/cancelled",
                                   "params": {"requestId": call["id"], "reason": "bench"}}, follow])
    latency = client.response(follow["id"], 600).at - cancelled
    if json.dumps(call["id"]) in client.responses:
        raise BenchError(f"{tool}: the cancelled call was answered")
    return latency


def cancel_latency(ws: Workspace, tool: str, arguments: dict, repeat: int, delay_s: float | None = None) -> dict:
    client = ws.client()
    client.call("open_cell", {"cell": arguments["cell"]}, timeout_s=600)
    latencies = [_cancel_once(client, tool, arguments, delay_s) for _ in range(repeat)]
    client.finish()
    return {"median_s": statistics.median(latencies), "max_s": max(latencies)}


VIEW_WARMUP = 3   # discarded view_image calls before the timed ones (Q-AGENT-72)
VIEW_TIMED = 15   # timed calls; the gate is their median, the maximum is information


def timed_view_calls(client, cell: str, warmup: int = VIEW_WARMUP, timed: int = VIEW_TIMED) -> dict:
    """``warmup`` discarded then ``timed`` measured ``view_image`` calls; gates on the median (Q-AGENT-72)."""
    times = []
    for _ in range(warmup + timed):
        seconds, body = client.call("view_image", {"cell": cell, "width": 1024}, timeout_s=600)
        if "error" in body or body["result"].get("isError"):
            raise BenchError(f"view_image {cell}: {json.dumps(body)[:200]}")
        times.append(seconds)
    kept = times[warmup:]
    return {"seconds": statistics.median(kept), "max_s": max(kept), "p90_s": percentile(kept, 0.9),
            "warmup_s": times[:warmup], "calls": timed}


def view_image(ws: Workspace, cell: str) -> dict:
    client = ws.client()
    client.call("open_cell", {"cell": cell}, timeout_s=1800)
    record = timed_view_calls(client, cell)
    client.finish()
    return record


def peak_rss(ws: Workspace, paints: int = 1000) -> dict:
    client, pacer = ws.client(), Pacer()
    client.call("open_cell", {"cell": "grid"}, timeout_s=600)
    rects = cells.rects_um(paints, columns=50)
    for first in range(0, paints, BURST):
        _burst(client, pacer, [client.call_message("paint", {"cell": "grid", "layer": "metal1", "rects": [r]})
                               for r in rects[first:first + BURST]])
    mcp_rss = client.finish()
    body = "\n".join(f"box values {_box_words(r)}\npaint metal1" for r in rects)
    script_rss = ws.script("load grid\n" + body)[1]
    return {"bytes": mcp_rss - script_rss, "mcp_bytes": mcp_rss, "script_bytes": script_rss}


def _mcp_drc_check(ws: Workspace, prefix: list[str]) -> None:
    """``hefesto-cli mcp`` (under ``prefix``): initialize, open the block, one ``drc_check``, exit."""
    client = Client([*prefix, ws.cli, "mcp", "--project", str(ws.project)], ws.project, ws.env)
    client.initialize(timeout_s=callgrind_drc.TIMEOUT_S)
    client.call("open_cell", {"cell": callgrind_drc.CELL}, timeout_s=callgrind_drc.TIMEOUT_S)
    client.call("drc_check", {"cell": callgrind_drc.CELL}, timeout_s=callgrind_drc.TIMEOUT_S)
    client.finish(callgrind_drc.TIMEOUT_S)
    if client.proc.returncode != 0:
        raise BenchError(f"hefesto-cli mcp exit {client.proc.returncode} under callgrind")


def drc_check_callgrind(ws: Workspace, valgrind: str | None) -> dict:
    """Q-AGENT-73: instructions of the MCP process over those of the equivalent script process."""
    if not valgrind:
        return {"status": "skipped", "reason": "valgrind not found (callgrind runs on the Linux runner)"}
    from goldenlib import external  # tools/golden

    placement = callgrind_drc.block_placement(ws.project, external.pdk_root())
    ws.script(placement + f"save {callgrind_drc.CELL}")
    if not (ws.project / f"{callgrind_drc.CELL}.mag").is_file():
        raise BenchError(f"the block was not saved as {callgrind_drc.CELL}.mag")
    mcp_out, script_out = ws.project / "callgrind.mcp", ws.project / "callgrind.script"
    _mcp_drc_check(ws, callgrind_drc.valgrind_argv(valgrind, mcp_out))
    ws.script(callgrind_drc.BBOX_SCRIPT)  # uncounted: the box the tool sets from the cell's bounding box
    bbox = callgrind_drc.parse_bbox((ws.project / "bbox.txt").read_text(encoding="utf-8"))
    ws.script(callgrind_drc.equivalent_script(bbox), prefix=callgrind_drc.valgrind_argv(valgrind, script_out))
    return callgrind_drc.ratio_record(callgrind_drc.instructions(mcp_out), callgrind_drc.instructions(script_out))


WORKLOADS = {
    "start-initialize": lambda ws, a: start_initialize(ws, a.repeat),
    "tools-list": lambda ws, a: tools_list(ws, max(a.repeat, 20)),
    "set-box-overhead": lambda ws, a: set_box_overhead(ws, a.calls),
    "paint-calls": lambda ws, a: paint_calls(ws, a.calls),
    "paint-10k-rects": lambda ws, a: paint_10k_rects(ws),
    "query-region-1m": lambda ws, a: query_region_1m(ws),
    "cancel-drc": lambda ws, a: cancel_latency(ws, "drc_check", {"cell": "grid"}, a.repeat),
    "cancel-extract": lambda ws, a: cancel_latency(ws, "extract", {"cell": "grid1m", "netlist": "none"}, a.repeat,
                                                   delay_s=1.0),
    "view-image-inv": lambda ws, a: view_image(ws, "sky130_fd_sc_hd__inv_1"),
    "view-image-1m": lambda ws, a: view_image(ws, "grid1m"),
    "peak-rss": lambda ws, a: peak_rss(ws),
    "drc-check-callgrind": lambda ws, a: drc_check_callgrind(ws, a.valgrind),
}


def run_all(ws: Workspace, args: argparse.Namespace) -> dict:
    results = {}
    for name in WORKLOADS if args.only is None else args.only:
        start = time.perf_counter()
        try:
            results[name] = {"status": "ok", **WORKLOADS[name](ws, args)}
        except (BenchError, subprocess.SubprocessError, OSError, KeyError, ValueError) as error:
            results[name] = {"status": "failed", "error": str(error)[:300]}
        print(f"{name}: {json.dumps(results[name])} ({time.perf_counter() - start:.1f} s)", flush=True)
    if args.desktop_probe or args.only is None:
        rows = desktop_probe.run(args.desktop_probe, ws.project, ws.env)
        for name, row in rows.items():
            print(f"{name}: {json.dumps(row)}", flush=True)
        results.update(rows)
    return results


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--hefesto-cli", required=True)
    parser.add_argument("--json", type=Path, required=True)
    parser.add_argument("--machine", default="runner", help="label of the machine (runner, m3pro)")
    parser.add_argument("--calls", type=int, default=10_000)
    parser.add_argument("--repeat", type=int, default=5)
    parser.add_argument("--only", nargs="*", choices=sorted(WORKLOADS))
    parser.add_argument("--valgrind", default=shutil.which("valgrind"),
                        help="valgrind for drc-check-callgrind (default: from PATH; absent: the row is skipped)")
    parser.add_argument("--desktop-probe", metavar="PATH",
                        help="hefesto-bench-mcp-desktop: its desktop rows are merged (absent: reported pending)")
    return parser.parse_args(argv)


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    from mcp_client import workspace as golden_ws

    with tempfile.TemporaryDirectory(prefix="mcp-bench-") as tmp:
        try:
            ws = Workspace(str(Path(args.hefesto_cli).resolve()), Path(tmp))  # the processes run in the project
        except (golden_ws.InputsUnavailable, subprocess.SubprocessError, OSError) as error:
            print(f"mcp_bench: setup failed: {error}", file=sys.stderr)
            return 2
        results = run_all(ws, args)
    record = {"machine": args.machine, "platform": platform.platform(), "processor": platform.processor(),
              "calls": args.calls, "repeat": args.repeat, "workloads": results}
    args.json.write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    return 1 if any(r["status"] in FAILED for r in results.values()) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
