# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""bench/plot: the plot bench, its shared harness and the instruction gate.

m10-plot-route design D21, task 14.1: `plot postscript` and `plot pnm ... 4000` of the
`block` workload at or below Magic's callgrind instructions, then the recorded baseline
+ 2 %; the memory of `plot pnm` within `pnmmaxmem` + 64 MiB.
[cap:hefesto-performance][req:Plot and maze-route throughput]

Run with: python3 -m unittest discover -s bench/plot/tests
"""

import argparse
import contextlib
import importlib.util
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

REPO = Path(__file__).resolve().parents[3]


def load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


harness = load("m10_plot_harness", REPO / "bench" / "plot" / "harness.py")
bench = load("m10_plot_bench", REPO / "bench" / "plot" / "plot_bench.py")
gate = load("m10_plot_gate", REPO / "bench" / "plot" / "plot_gate.py")

MAG = """magic
tech sky130A
magscale 1 2
timestamp 0
<< properties >>
string FIXED_BBOX 0 0 {w} 544
<< end >>
"""


def write_profile(directory: Path, tool: str, workload: str, base: int, op: int) -> None:
    for kind, total in (("base", base), ("op", op)):
        (directory / f"callgrind.{tool}.{workload}.{kind}").write_text(
            f"version: 1\ncmd: x\nevents: Ir\nsummary: {total}\n")


def run_quietly(function, *args):
    with contextlib.redirect_stdout(io.StringIO()) as out, contextlib.redirect_stderr(io.StringIO()):
        status = function(*args)
    return status, out.getvalue()


class Workloads(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.mag = Path(self.tmp.name) / "mag"
        self.mag.mkdir()
        for name, width in (("sky130_fd_sc_hd__inv_1", 276), ("sky130_fd_sc_hd__buf_1", 368)):
            (self.mag / f"{name}.mag").write_text(MAG.format(w=width))

    def tearDown(self):
        self.tmp.cleanup()

    def test_the_box_covers_every_placed_cell_with_a_margin(self):
        placement = bench.DRC_BENCH.block_workload(self.mag).placement
        self.assertEqual(bench.block_box(self.mag, placement),
                         (-bench.MARGIN, -bench.MARGIN, 276 + 368 + bench.MARGIN, 544 + bench.MARGIN))

    def test_postscript_and_pnm_plot_the_block_under_the_box(self):
        every = bench.plot_workloads(self.mag)
        self.assertEqual(tuple(every), bench.WORKLOADS)
        self.assertEqual(every["postscript"].operation, "plot postscript block.ps\n")
        self.assertEqual(every["pnm"].operation, "plot pnm block.pnm 4000\n")
        self.assertEqual({w.output for w in every.values()}, {"block.ps", "block.pnm"})
        setup = every["pnm"].setup
        self.assertTrue(setup.startswith("tech load sky130A.tech -noprompt\n"))
        self.assertIn("getcell mag/sky130_fd_sc_hd__inv_1\n", setup)
        self.assertTrue(setup.endswith(f"box -200 -200 {644 + 200} {544 + 200}\nexpand\n"))
        self.assertNotIn("plot", setup)

    def test_base_and_op_scripts_differ_by_the_operation_only(self):
        workload = bench.plot_workloads(self.mag)["postscript"]
        work = Path(self.tmp.name)
        base, op = harness.write_scripts(workload, "magic", work)
        self.assertEqual((base, op), ("postscript-magic-base.tcl", "postscript-magic-op.tcl"))
        base_text, op_text = (work / base).read_text(), (work / op).read_text()
        self.assertEqual(op_text.replace("plot postscript block.ps\n", ""), base_text)
        self.assertTrue(base_text.endswith("quit -noprompt\n"))

    def test_emit_lists_every_tool_of_every_workload(self):
        lines = harness.emit(list(bench.plot_workloads(self.mag).values()), Path(self.tmp.name))
        self.assertEqual(lines, [". postscript hefesto", ". postscript magic", ". pnm hefesto", ". pnm magic"])


class Memory(unittest.TestCase):
    def row(self, delta: int, size: int = 10) -> dict:
        return {"s": 0.1, "peak_rss_delta": delta, "output_size": size}

    def test_the_limit_is_pnmmaxmem_plus_64_mib(self):
        self.assertEqual(bench.memory_limit(), (64 << 20) + (64 << 20))

    def test_pnm_memory_above_the_limit_fails_for_hefesto_only(self):
        over = bench.memory_limit() + 1
        self.assertEqual(bench.row_failures("pnm", {"hefesto": self.row(bench.memory_limit())}), [])
        self.assertEqual(len(bench.row_failures("pnm", {"hefesto": self.row(over)})), 1)
        self.assertEqual(bench.row_failures("pnm", {"hefesto": self.row(0), "magic": self.row(over)}), [])
        self.assertEqual(bench.row_failures("postscript", {"hefesto": self.row(over)}), [])

    def test_a_plot_without_its_file_fails(self):
        failures = bench.row_failures("postscript", {"hefesto": self.row(0, 0), "magic": self.row(0)})
        self.assertEqual(failures, ["postscript: hefesto wrote no plot"])

    def test_peak_rss_delta_is_ops_peak_above_bases(self):
        timing = harness.Timing(base=[harness.Run(1.0, "", 100), harness.Run(1.2, "", 120)],
                                op=[harness.Run(2.0, "", 300), harness.Run(1.9, "", 250)])
        self.assertEqual(timing.peak_rss_delta, 180)
        self.assertAlmostEqual(timing.op_cost_s, 0.9)

    def test_ru_maxrss_is_kilobytes_on_linux_and_bytes_on_macos(self):
        with mock.patch.object(harness.platform, "system", return_value="Linux"):
            self.assertEqual(harness.rss_bytes(3), 3072)
        with mock.patch.object(harness.platform, "system", return_value="Darwin"):
            self.assertEqual(harness.rss_bytes(3), 3)

    def test_run_measured_reports_output_and_a_peak(self):
        run = harness.run_measured([sys.executable, "-c", "print('hello')"], Path.cwd())
        self.assertEqual(run.stdout.strip(), "hello")
        self.assertGreater(run.peak_rss, 0)

    def test_run_measured_raises_on_failure(self):
        with self.assertRaises(RuntimeError):
            harness.run_measured([sys.executable, "-c", "import sys; sys.exit(3)"], Path.cwd())


class Argv(unittest.TestCase):
    def args(self, **kw) -> argparse.Namespace:
        defaults = {"hefesto_cli": "cli", "magic": None, "magic_image": None, "engine": "docker"}
        return argparse.Namespace(**{**defaults, **kw})

    def test_both_tools_run_batch_without_a_startup_file(self):
        workload = harness.Workload("w", "", "", hefesto_args=("--setting", "magic-compat=off"))
        argv = harness.tool_argv("hefesto", workload, self.args(), Path("/w"), "s.tcl")
        self.assertEqual(argv[1:], ["--no-log", "--setting", "magic-compat=off", "--magic", "-dnull", "-noconsole",
                                    "-norc", "s.tcl"])
        argv = harness.tool_argv("magic", workload, self.args(magic="/m"), Path("/w"), "s.tcl")
        self.assertEqual(argv, ["/m", "-dnull", "-noconsole", "-norc", "s.tcl"])

    def test_a_container_run_starts_in_the_workload_directory(self):
        workload = harness.Workload("w", "", "", directory="LEG-MZ-03")
        argv = harness.tool_argv("magic", workload, self.args(magic_image="img"), Path("/w"), "s.tcl")
        self.assertEqual(argv[argv.index("-w") + 1], "/work/LEG-MZ-03")

    def test_magic_runs_only_when_given(self):
        workload = harness.Workload("w", "", "")
        self.assertEqual(harness.requested_tools(workload, self.args()), ["hefesto"])
        self.assertEqual(harness.requested_tools(workload, self.args(magic_image="i")), ["hefesto", "magic"])
        only = harness.Workload("w", "", "", tools=("hefesto",))
        self.assertEqual(harness.requested_tools(only, self.args(magic_image="i")), ["hefesto"])


class Gate(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.baseline = self.dir / "baseline.json"
        self.baseline.write_text(json.dumps({"comment": "x", "workloads": {}}))

    def tearDown(self):
        self.tmp.cleanup()

    def gate(self, *extra: str) -> tuple[int, str]:
        return run_quietly(gate.main, [str(self.dir), "--baseline", str(self.baseline), *extra])

    def test_without_a_baseline_the_gate_is_magics_count(self):
        write_profile(self.dir, "hefesto", "postscript", 100, 1100)
        write_profile(self.dir, "magic", "postscript", 100, 1200)
        write_profile(self.dir, "hefesto", "pnm", 100, 1300)
        write_profile(self.dir, "magic", "pnm", 100, 1200)
        status, out = self.gate()
        self.assertEqual(status, 1)
        self.assertIn("(Magic) | met", out)
        self.assertIn("NOT MET", out)

    def test_a_missing_profile_is_status_2(self):
        write_profile(self.dir, "hefesto", "postscript", 100, 1100)
        status, _ = self.gate("--workload", "postscript")
        self.assertEqual(status, 2)

    def test_record_keeps_only_counts_at_or_below_magic(self):
        write_profile(self.dir, "hefesto", "postscript", 0, 1000)
        write_profile(self.dir, "magic", "postscript", 0, 1200)
        write_profile(self.dir, "hefesto", "pnm", 0, 1300)
        write_profile(self.dir, "magic", "pnm", 0, 1200)
        self.gate("--record", "123", "--commit", "abc")
        entries = json.loads(self.baseline.read_text())["workloads"]
        self.assertEqual(entries, {"postscript": {"instructions": 1000, "magic": 1200, "run": "123", "commit": "abc"}})

    def test_a_recorded_baseline_gates_at_plus_two_percent(self):
        self.baseline.write_text(json.dumps({"workloads": {"postscript": {"instructions": 1000}}}))
        write_profile(self.dir, "hefesto", "postscript", 0, 1020)
        write_profile(self.dir, "magic", "postscript", 0, 900)
        self.assertEqual(self.gate("--workload", "postscript")[0], 0)
        write_profile(self.dir, "hefesto", "postscript", 0, 1021)
        self.assertEqual(self.gate("--workload", "postscript")[0], 1)

    def test_the_committed_baseline_file_parses(self):
        data = json.loads((REPO / "bench" / "plot" / "baseline.json").read_text())
        self.assertTrue(set(data["workloads"]) <= set(bench.WORKLOADS))


class CallgrindRuns(unittest.TestCase):
    """callgrind_runs.sh: each Hefesto run has its own empty state folder (PR #190, LEG-MZ-07)."""

    def test_each_hefesto_run_gets_a_private_empty_state_folder(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "profile" / "w").mkdir(parents=True)
            # A stand-in for valgrind: records the state folder the run sees, whether it is empty,
            # and leaves a record in it as a live hefesto-cli leaves its crash record.
            fake = root / "valgrind"
            fake.write_text('#!/usr/bin/env bash\n'
                            'ls -A "$HEFESTO_STATE_DIR" | wc -l | tr -d " " > "$OUT_DIR/seen.$$"\n'
                            'echo "$HEFESTO_STATE_DIR" >> "$OUT_DIR/seen.$$"\n'
                            'touch "$HEFESTO_STATE_DIR/record.raw"\n')
            fake.chmod(0o755)
            (root / "list.txt").write_text("w a hefesto\nw b hefesto\n")
            out = root / "out"
            env = {**os.environ, "VALGRIND": str(fake), "HEFESTO_CLI": "hefesto-cli", "OUT_DIR": str(out),
                   "HEFESTO_STATE_DIR": str(root / "shared")}
            subprocess.run(["bash", str(REPO / "bench" / "plot" / "callgrind_runs.sh"), "hefesto",
                            str(root / "profile"), str(out), str(root / "list.txt"), "4"],
                           check=True, env=env, capture_output=True)
            seen = [p.read_text().split() for p in sorted(out.glob("seen.*"))]
            self.assertEqual(len(seen), 4)  # base and op of two workloads
            self.assertEqual({count for count, _ in seen}, {"0"})
            folders = {folder for _, folder in seen}
            self.assertEqual(len(folders), 4)
            self.assertNotIn(str(root / "shared"), folders)
            self.assertFalse(any(Path(folder).exists() for folder in folders))


if __name__ == "__main__":
    unittest.main()
