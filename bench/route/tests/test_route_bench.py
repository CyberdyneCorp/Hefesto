# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""bench/route: the maze-route bench and its instruction gate.

m10-plot-route design D21, task 14.2: the routed LEG-MZ cases and the 20-net scmos
`mazeroute` workload at or below Magic's callgrind instructions, then the recorded
baseline + 2 %; the agent route at most 2 s on the M3 Pro with its memory under 256 MiB.
[cap:hefesto-performance][req:Plot and maze-route throughput]

Run with: python3 -m unittest discover -s bench/route/tests
"""

import argparse
import contextlib
import importlib.util
import io
import json
import math
import re
import sys
import tempfile
import tomllib
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]


def load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


bench = load("m10_route_bench", REPO / "bench" / "route" / "route_bench.py")
gate = load("m10_route_gate", REPO / "bench" / "route" / "route_gate.py")

MAG = """magic
tech sky130A
magscale 1 2
timestamp 0
<< properties >>
string FIXED_BBOX 0 0 {w} 544
<< end >>
"""
CASE_SCRIPT = """# LEG-MZ-xx
proc probe {script} {
    puts [list 0 {}]
}
addpath input
if {[catch {
tech load input/scmos -noprompt
load top
probe {iroute route -slabel A -dlabel B}
probe {save r1}
load top2
probe {iroute route -slabel A -dlabel B}
} scriptError]} {
    puts [list script-error $scriptError]
}
quit -noprompt
"""


def magic_mazeroute(netlist: str) -> list[tuple[str, str]]:
    """The (destination, start) pairs Magic's tcltk/mazeroute.tcl routes for a netlist."""
    pairs, dest = [], ""
    for line in netlist.splitlines()[1:]:
        if line == "":
            dest = ""
        elif not dest:
            dest = line
        else:
            pairs.append((dest, line))
            dest = line
    return pairs


class Cases(unittest.TestCase):
    def test_the_walled_in_destination_cases_and_magics_crashes_are_left_out(self):
        for left_out in ("LEG-MZ-25", "LEG-MZ-26", "LEG-MZ-10", "LEG-MZ-15"):
            self.assertNotIn(left_out, bench.ROUTED_CASES)

    def test_every_case_routes_and_has_a_routed_layout_output(self):
        for case_id in bench.ROUTED_CASES:
            root = bench.LEGACY_CASES / case_id
            data = tomllib.loads((root / "case.toml").read_text())
            outputs = {o["name"] for o in data["outputs"]}
            self.assertTrue(any(name.endswith(".mag") for name in outputs), case_id)
            self.assertIn("iroute route", (root / "input" / "commands.tcl").read_text(), case_id)

    def test_the_base_script_drops_the_routes_and_the_op_script_is_the_case(self):
        workload = bench.case_workload("LEG-MZ-xx", CASE_SCRIPT)
        base, op = workload.texts()
        self.assertEqual(op, CASE_SCRIPT)
        self.assertNotIn("iroute route", base)
        self.assertEqual(base.count("quit -noprompt"), 1)
        run, pad = base.split("quit -noprompt\n")
        self.assertEqual(len(op.splitlines()) - len(run.splitlines()), 3)  # the two routes and the quit
        self.assertEqual(workload.directory, "LEG-MZ-xx")

    def test_the_base_script_is_padded_after_its_quit_to_the_op_scripts_size(self):
        # The scripts are read whole into the heap: equal sizes keep the set-up's allocations at the same
        # addresses in both runs, so op minus base does not move with memcmp's address-dependent cost.
        workload = bench.case_workload("LEG-MZ-xx", CASE_SCRIPT)
        base, op = workload.texts()
        self.assertEqual(len(base.encode()), len(op.encode()))
        pad = base.split("quit -noprompt\n")[1]
        self.assertTrue(pad.startswith("#") and pad.endswith("\n") and pad.count("\n") == 1)

    def test_the_gate_covers_the_cases_and_mazeroute_but_not_the_agent_route(self):
        self.assertEqual(bench.CALLGRIND_WORKLOADS, (*bench.ROUTED_CASES, "mazeroute"))
        self.assertNotIn("agent-route", bench.CALLGRIND_WORKLOADS)


class Mazeroute(unittest.TestCase):
    def test_twenty_two_terminal_nets_in_magics_netlist_format(self):
        pairs = magic_mazeroute(bench.mazeroute_netlist())
        self.assertEqual(pairs, [(f"A{i}", f"B{i}") for i in range(20)])

    def test_every_terminal_is_labelled_once_on_metal1(self):
        layout = bench.mazeroute_layout()
        labels = re.findall(r"^rlabel metal1 .* 0 (\S+)$", layout, re.MULTILINE)
        self.assertEqual(sorted(labels), sorted([f"A{i}" for i in range(20)] + [f"B{i}" for i in range(20)]))
        self.assertTrue(layout.startswith("magic\ntech scmos\n"))
        self.assertTrue(layout.endswith("<< end >>\n"))

    def test_the_nets_do_not_share_their_region(self):
        regions = []
        for index in range(bench.NETS):
            rects = bench.net_paint(index)
            regions.append((min(r[1] for r in rects), min(r[2] for r in rects),
                            max(r[3] for r in rects), max(r[4] for r in rects)))
        for i, a in enumerate(regions):
            for b in regions[i + 1:]:
                overlap = a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]
                self.assertFalse(overlap, (a, b))

    def test_the_four_obstacle_kinds_repeat(self):
        self.assertEqual(len(bench.net_paint(0)), 2)
        self.assertEqual(len(bench.net_paint(2)), 4)
        self.assertEqual(bench.net_paint(5)[2][0], "metal1")


class AgentRoute(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.mag = Path(self.tmp.name) / "mag"
        self.mag.mkdir()
        for index in range(200):
            (self.mag / f"sky130_fd_sc_hd__c{index:03}.mag").write_text(MAG.format(w=1000))

    def tearDown(self):
        self.tmp.cleanup()

    def test_the_terminals_are_200_um_apart_from_the_bottom_row_to_the_top_row(self):
        height = 14 * bench.ROW_HEIGHT
        (ax, ay), (bx, by) = bench.agent_terminals(height)
        self.assertAlmostEqual(math.dist((ax, ay), (bx, by)), bench.AGENT_DISTANCE, delta=1)
        self.assertLess(ay, bench.ROW_HEIGHT)
        self.assertGreater(by, height - bench.ROW_HEIGHT)

    def test_the_workload_is_hefesto_only_with_magic_compat_off_and_times_the_route(self):
        workload = bench.agent_workload(self.mag)
        self.assertEqual(workload.tools, ("hefesto",))
        self.assertEqual(workload.hefesto_args, ("--setting", "magic-compat=off"))
        self.assertIn("label A c m2\n", workload.setup)
        self.assertIn("label B c m2\n", workload.setup)
        self.assertIn("\nexpand\n", workload.setup)
        self.assertLess(workload.setup.index("expand"), workload.setup.index("label A"))
        self.assertIn("[time {iroute route -slabel A -dlabel B}]", workload.operation)
        self.assertNotIn("iroute route", workload.setup)
        self.assertIn("-dlabel B -timeout 60}", bench.agent_workload(self.mag, 60).operation)
        self.assertEqual(bench.agent_seconds("x\nagent-route-us 1500000\n"), 1.5)
        self.assertIsNone(bench.agent_seconds("Done Routing.\n"))

    def row(self, seconds: float, memory: int = 1 << 20, routes: int = 1) -> dict:
        return {"s": seconds, "peak_rss_delta": memory, "routes": routes, "route_s": [seconds],
                "memory_limit_hit": False}

    def test_the_gates_are_2_s_and_256_mib(self):
        self.assertEqual(bench.agent_failures(self.row(1.9), 2.0), [])
        self.assertEqual(len(bench.agent_failures(self.row(2.1), 2.0)), 1)
        self.assertEqual(bench.agent_failures(self.row(9.0), None), [])
        self.assertEqual(len(bench.agent_failures(self.row(0.5, memory=256 << 20), 2.0)), 1)
        self.assertEqual(len(bench.agent_failures(self.row(0.5, routes=0), 2.0)), 1)

    def test_the_engine_search_memory_is_gated_when_printed(self):
        workload = bench.agent_workload(self.mag)
        self.assertTrue(workload.operation.startswith("iroute verbosity 2\n"))
        row = self.row(0.5, memory=300 << 20)
        row["search_memory"] = 91_386_144
        self.assertEqual(bench.agent_failures(row, 2.0), [])
        row["search_memory"] = 256 << 20
        self.assertEqual(len(bench.agent_failures(row, 2.0)), 1)
        self.assertIn("search memory 87.2 MiB", bench.summary_line("agent-route", {"hefesto": dict(
            self.row(0.5), search_memory=91_386_144)}))

    def test_time_is_information_off_the_m3_pro(self):
        args = argparse.Namespace(agent_time_information=True, agent_max_s=2.0)
        self.assertEqual(bench.row_failures("agent-route", {"hefesto": self.row(5.0)}, args), [])
        args.agent_time_information = False
        self.assertEqual(len(bench.row_failures("agent-route", {"hefesto": self.row(5.0)}, args)), 1)

    def test_mazeroute_must_route_every_net(self):
        args = argparse.Namespace(agent_time_information=False, agent_max_s=2.0)
        self.assertEqual(bench.row_failures("mazeroute", {"hefesto": self.row(0.1, routes=20)}, args), [])
        self.assertEqual(len(bench.row_failures("mazeroute", {"hefesto": self.row(0.1, routes=19)}, args)), 1)


class Gate(unittest.TestCase):
    def test_the_route_gate_judges_the_callgrind_workloads(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            baseline = directory / "baseline.json"
            baseline.write_text(json.dumps({"workloads": {}}))
            for tool, op in (("hefesto", 900), ("magic", 1000)):
                for kind, total in (("base", 100), ("op", op)):
                    (directory / f"callgrind.{tool}.LEG-MZ-03.{kind}").write_text(f"summary: {total}\n")
            with contextlib.redirect_stdout(io.StringIO()) as out:
                status = gate.main([tmp, "--baseline", str(baseline), "--workload", "LEG-MZ-03"])
            self.assertEqual(status, 0)
            self.assertIn("| LEG-MZ-03 |", out.getvalue())

    def test_the_committed_baseline_file_parses(self):
        data = json.loads((REPO / "bench" / "route" / "baseline.json").read_text())
        self.assertTrue(set(data["workloads"]) <= set(bench.CALLGRIND_WORKLOADS))


if __name__ == "__main__":
    unittest.main()
