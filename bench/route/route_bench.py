#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Maze-route throughput, Hefesto against Magic, and the agent route (m10-plot-route design D21, task 14.2).

`hefesto-performance` "Plot and maze-route throughput", Maze route and Agent
route. Workloads (bench/plot/harness.py has the base and op script
conventions):

  LEG-MZ-NN    each routed LEG-MZ golden case that replays on main
               (ROUTED_CASES): the op script is the case's commands.tcl, the
               base script the same without its `iroute route` lines. The
               case's input/ and external files are staged as replay.py
               stages them (tools/golden/goldenlib). LEG-MZ-25 and -26 are
               left out because they are documented deviations from Magic
               (Q-LEGACY-113), so there is no comparable Magic count; LEG-MZ-10 and -15 are
               left out because Magic 8.3.694 crashes in them (Q-LEGACY-121,
               Q-LEGACY-111), so there is no Magic count.
  mazeroute    20 two-terminal nets on scmos routed by `mazeroute nets.net`
               (Q-SCRIPT-30: each net as `iroute route -dlabel A<i> -slabel
               B<i> -timeout 3`): pairs 100 lambda apart on a 4 x 5 grid, with
               no obstacle, a metal1 wall, a metal1 and a metal2 wall, or an
               offset metal1 wall between them (NET_OBSTACLES). Every route
               must print `Done Routing.`.
  agent-route  Hefesto only, `--setting magic-compat=off`: one route between
               metal2 labels A and B placed 200 um apart (centre to centre)
               across the rows of the `block` workload of
               bench/drc/drc_bench.py (A in the bottom row, B in the top row),
               with the subcells expanded and the derived `irouter` style
               (sky130A has none). The script times the route itself
               (Tcl's `time` around `iroute route`, printed as
               `agent-route-us N`; the route runs at `iroute verbosity 2`
               for the engine's `Search memory peak` line, so the timed part
               includes the console output of its statistics lines). The
               search memory gated is that engine figure, or the route's peak
               resident set above the base script's when the line is missing.

perf.yml's route-bench job runs the LEG-MZ and mazeroute scripts of both tools
under callgrind; bench/route/route_gate.py gates Hefesto's op minus base at or
below Magic's count, then at its baseline (bench/route/baseline.json) + 2 %.
The LEG-MZ and mazeroute base scripts are padded after their quit to the op
script's size (Workload.pad_base): the script is read whole into the heap, so
different sizes shift the set-up's allocations, and on these few-10^5-instruction
deltas glibc memcmp's address-dependent cost in the shared tech load then moved
op minus base by up to 9 % with the same work (the same call counts).
Without --emit, the scripts are timed (information) and the agent route is
gated: at most --agent-max-s (2 s, the M3 Pro gate; pass a larger value or
--agent-time-information on other machines) and its memory under 256 MiB (the
iPadOS default of `router.max-search-memory`). --agent-timeout S caps the route
with `-timeout S` (an interrupted route fails the gate).

  python3 bench/route/route_bench.py --hefesto-cli build/macos-release/src/cli/hefesto-cli \\
      --workload agent-route --json agent-route.json

Exit status: 0 when every gate of the run is met, 1 otherwise, 2 on a setup
error. Owner: PERF (openspec/changes/m10-plot-route/design.md D3).
"""

from __future__ import annotations

import argparse
import json
import math
import re
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "plot"))

import harness  # noqa: E402
import plot_bench  # noqa: E402

GOLDEN = harness.REPO / "tools" / "golden"
LEGACY_CASES = harness.REPO / "tests" / "golden" / "LEGACY" / "cases"
ROUTED_CASES = ("LEG-MZ-03", "LEG-MZ-04", "LEG-MZ-05", "LEG-MZ-06", "LEG-MZ-07", "LEG-MZ-08", "LEG-MZ-12",
                "LEG-MZ-13", "LEG-MZ-14", "LEG-MZ-16", "LEG-MZ-17", "LEG-MZ-18", "LEG-MZ-19", "LEG-MZ-20",
                "LEG-MZ-29")
CALLGRIND_WORKLOADS = (*ROUTED_CASES, "mazeroute")
WORKLOADS = (*CALLGRIND_WORKLOADS, "agent-route")
ROUTE_LINE = re.compile(r"^.*\biroute route\b.*\n", re.MULTILINE)
QUIT_LINE = re.compile(r"^quit -noprompt\n?\Z", re.MULTILINE)
DONE = "Done Routing."

NETS = 20
GRID_COLUMNS = 4
PITCH_X, PITCH_Y = 200, 100
PAIR_GAP = 100
# The obstacles between A<i> and B<i> by i % 4, relative to A's lower-left corner: (type, x0, y0, x1, y1).
NET_OBSTACLES = (
    (),
    (("metal1", 50, -30, 54, 34),),
    (("metal1", 40, -30, 44, 34), ("metal2", 60, -30, 64, 34)),
    (("metal1", 70, -10, 74, 40),),
)

AGENT_DISTANCE = 40000  # 200 um in sky130A internal units (5 nm, magscale 1 2)
AGENT_PAD = 56          # metal2 pad side, internal units (0.28 um)
AGENT_X = 400           # A's centre, internal units from the block's left edge
ROW_HEIGHT = 544        # sky130_fd_sc_hd row height, internal units
AGENT_MAX_S = 2.0
AGENT_MAX_MEMORY = 256 << 20
AGENT_TIME = re.compile(r"^agent-route-us (\d+)\s*$", re.MULTILINE)
# The engine's own figure (`iroute verbosity 2`, magic-compat OFF, Q-LEGACY-147 round 5).
AGENT_MEMORY = re.compile(r"Search memory peak: (\d+) bytes")


def _goldenlib():
    if str(GOLDEN) not in sys.path:
        sys.path.insert(0, str(GOLDEN))
    from goldenlib import case, external  # noqa: PLC0415 (tools/golden is not a package on the default path)
    return case, external


def without_quit(text: str) -> str:
    return QUIT_LINE.sub("", text.rstrip("\n") + "\n")


def case_workload(case_id: str, text: str) -> harness.Workload:
    """The op script is the case's script; the base script drops its `iroute route` lines."""
    op = without_quit(text)
    return harness.Workload(case_id, ROUTE_LINE.sub("", op), "", directory=case_id, op_script=op, pad_base=True)


def stage_case(case_id: str, work: Path) -> harness.Workload:
    case_module, external = _goldenlib()
    case = case_module.load_case(LEGACY_CASES / case_id)
    target = work / case_id / "input"
    target.mkdir(parents=True, exist_ok=True)
    for path in case.input_dir.iterdir():
        if path.is_file():
            (target / path.name).write_bytes(path.read_bytes())
    external.stage(case.externals, target)
    return case_workload(case_id, (case.input_dir / "commands.tcl").read_text())


def net_origin(index: int) -> tuple[int, int]:
    return (index % GRID_COLUMNS) * PITCH_X, (index // GRID_COLUMNS) * PITCH_Y


def net_paint(index: int) -> list[tuple[str, int, int, int, int]]:
    ox, oy = net_origin(index)
    rects = [("metal1", ox, oy, ox + 4, oy + 4), ("metal1", ox + PAIR_GAP, oy, ox + PAIR_GAP + 4, oy + 4)]
    rects += [(layer, ox + x0, oy + y0, ox + x1, oy + y1) for layer, x0, y0, x1, y1 in NET_OBSTACLES[index % 4]]
    return rects


def mazeroute_layout() -> str:
    """top.mag of the mazeroute workload: the terminals A<i> and B<i> and the obstacles, on scmos."""
    paint: dict[str, list[str]] = {}
    labels = []
    for index in range(NETS):
        for layer, x0, y0, x1, y1 in net_paint(index):
            paint.setdefault(layer, []).append(f"rect {x0} {y0} {x1} {y1}")
        ox, oy = net_origin(index)
        labels.append(f"rlabel metal1 {ox} {oy} {ox + 4} {oy + 4} 0 A{index}")
        labels.append(f"rlabel metal1 {ox + PAIR_GAP} {oy} {ox + PAIR_GAP + 4} {oy + 4} 0 B{index}")
    lines = ["magic", "tech scmos", "timestamp 0"]
    for layer in sorted(paint):
        lines += [f"<< {layer} >>", *paint[layer]]
    lines += ["<< labels >>", *labels, "<< end >>"]
    return "\n".join(lines) + "\n"


def mazeroute_netlist() -> str:
    """Magic's netlist format: a throw-away first line, then nets separated by blank lines (A<i> first)."""
    nets = [f"A{index}\nB{index}\n" for index in range(NETS)]
    return " Netlist File\n" + "\n".join(nets)


def stage_mazeroute(work: Path) -> harness.Workload:
    _case, external = _goldenlib()
    directory = work / "mazeroute"
    directory.mkdir(parents=True, exist_ok=True)
    (directory / "scmos.tech").write_bytes(external.resolve(external.External(source="scmos", to="scmos.tech"))
                                           .read_bytes())
    (directory / "top.mag").write_text(mazeroute_layout())
    (directory / "nets.net").write_text(mazeroute_netlist())
    return harness.Workload("mazeroute", "tech load scmos -noprompt\nload top\n", "mazeroute nets.net\n",
                            directory="mazeroute", pad_base=True)


def agent_terminals(height: int) -> tuple[tuple[int, int], tuple[int, int]]:
    """The centres of A (bottom row) and B (top row), AGENT_DISTANCE apart."""
    ya, yb = ROW_HEIGHT // 2, height - ROW_HEIGHT // 2
    dx = round(math.sqrt(AGENT_DISTANCE ** 2 - (yb - ya) ** 2))
    return (AGENT_X, ya), (AGENT_X + dx, yb)


def pad(name: str, centre: tuple[int, int]) -> str:
    x, y = centre
    half = AGENT_PAD // 2
    return f"box {x - half} {y - half} {x + half} {y + half}\npaint m2\nlabel {name} c m2\n"


def agent_workload(mag_dir: Path, timeout_s: int = 0) -> harness.Workload:
    """The agent route; timeout_s > 0 adds `-timeout` (a cap for runners where the time is information)."""
    placement = plot_bench.DRC_BENCH.block_workload(mag_dir).placement
    _x0, _y0, _x1, y1 = plot_bench.block_box(mag_dir, placement)
    a, b = agent_terminals(y1 - plot_bench.MARGIN)
    setup = plot_bench.block_setup(mag_dir) + pad("A", a) + pad("B", b)
    cap = f" -timeout {timeout_s}" if timeout_s > 0 else ""
    operation = "iroute verbosity 2\n" + f"puts \"agent-route-us [lindex [time {{iroute route -slabel A -dlabel B{cap}}}] 0]\"\n"
    return harness.Workload("agent-route", setup, operation, tools=("hefesto",),
                            hefesto_args=("--setting", "magic-compat=off"))


def prepare(work: Path, args: argparse.Namespace) -> list[harness.Workload] | None:
    names = args.workload or list(WORKLOADS)
    try:
        workloads = [stage_case(name, work) for name in names if name.startswith("LEG-MZ-")]
        if "mazeroute" in names:
            workloads.append(stage_mazeroute(work))
        if "agent-route" in names:
            mag_dir = plot_bench.DRC_BENCH.prepare(work, Path(args.pdk_root))
            workloads.append(agent_workload(mag_dir, args.agent_timeout))
    except (FileNotFoundError, ValueError, RuntimeError) as error:
        print(f"route_bench: {error}", file=sys.stderr)
        return None
    return workloads


def routes_done(stdout: str) -> int:
    return stdout.count(DONE)


def agent_seconds(stdout: str) -> float | None:
    found = AGENT_TIME.findall(stdout)
    return int(found[-1]) / 1e6 if found else None


def result_row(name: str, timing: harness.Timing) -> dict:
    last = timing.op[-1].text
    row = {"s": round(timing.op_cost_s, 3), "peak_rss_delta": timing.peak_rss_delta, "routes": routes_done(last),
           "runs": {"base_s": [round(r.elapsed_s, 3) for r in timing.base],
                    "op_s": [round(r.elapsed_s, 3) for r in timing.op]}}
    if name == "agent-route":
        times = [agent_seconds(r.text) for r in timing.op]
        row["route_s"] = [t for t in times if t is not None]
        row["memory_limit_hit"] = any("Search memory limit" in r.text for r in timing.op)
        peaks = [int(m) for r in timing.op for m in AGENT_MEMORY.findall(r.text)]
        row["search_memory"] = max(peaks) if peaks else None
    return row


def agent_failures(row: dict, max_s: float | None) -> list[str]:
    failures = []
    if row["routes"] != 1 or not row["route_s"]:
        failures.append("agent-route: the route did not finish with `Done Routing.`")
    elif max_s is not None and min(row["route_s"]) > max_s:
        failures.append(f"agent-route: {min(row['route_s']):.3f} s is above {max_s:.1f} s")
    search = row.get("search_memory")
    used = search if search is not None else row["peak_rss_delta"]
    if used >= AGENT_MAX_MEMORY or row["memory_limit_hit"]:
        what = "search memory" if search is not None else "memory +"
        failures.append(f"agent-route: {what} {used / 2**20:.1f} MiB is not under 256 MiB")
    return failures


def row_failures(name: str, row: dict, args: argparse.Namespace) -> list[str]:
    hefesto = row.get("hefesto")
    if hefesto is None:
        return []
    if name == "agent-route":
        return agent_failures(hefesto, None if args.agent_time_information else args.agent_max_s)
    if name == "mazeroute" and hefesto["routes"] != NETS:
        return [f"mazeroute: Hefesto routed {hefesto['routes']} of {NETS} nets"]
    return []


def summary_line(name: str, row: dict) -> str:
    parts = []
    for tool, r in row.items():
        extra = f", route {min(r['route_s']):.3f} s" if r.get("route_s") else ""
        if r.get("search_memory") is not None:
            extra += f", search memory {r['search_memory'] / 2**20:.1f} MiB"
        parts.append(f"{tool} {r['s']:.3f} s{extra}, memory +{r['peak_rss_delta'] / 2**20:.1f} MiB, "
                     f"{r['routes']} x {DONE}")
    return f"{name}: " + "; ".join(parts)


def run(workloads: list[harness.Workload], args: argparse.Namespace, work: Path) -> tuple[dict, list[str]]:
    results: dict[str, dict] = {}
    failures: list[str] = []
    for workload in workloads:
        row = {tool: result_row(workload.name, harness.measure(tool, workload, args, work))
               for tool in harness.requested_tools(workload, args)}
        results[workload.name] = row
        failures += row_failures(workload.name, row, args)
        print(summary_line(workload.name, row), flush=True)
    return results, failures


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    harness.add_common_arguments(parser, WORKLOADS)
    parser.add_argument("--agent-max-s", type=float, default=AGENT_MAX_S,
                        help="the agent route's time gate (default 2 s, the M3 Pro gate)")
    parser.add_argument("--agent-timeout", type=int, default=0, metavar="S",
                        help="end the agent route after S seconds (`iroute route -timeout`; default none)")
    parser.add_argument("--agent-time-information", action="store_true",
                        help="report the agent route's time without gating it (machines other than the M3 Pro)")
    args = parser.parse_args(argv)
    harness.check_common_arguments(parser, args)
    return args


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
    with tempfile.TemporaryDirectory(prefix="hefesto-route-bench-") as tmp:
        workloads = prepare(Path(tmp), args)
        if workloads is None:
            return 2
        results, failures = run(workloads, args, Path(tmp))
    report = {**harness.machine(), "repeat": args.repeat, "results": results, "failures": failures}
    if args.json:
        Path(args.json).write_text(json.dumps(report, indent=2) + "\n")
    for failure in failures:
        print(f"route_bench: {failure}", file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
