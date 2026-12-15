# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Unit tests of bench/sim/sim_bench.py (m9-lvs-simulation task 19.2)."""
import importlib.util
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("sim_bench", HERE.parent / "sim_bench.py")
BENCH = importlib.util.module_from_spec(SPEC)
sys.modules["sim_bench"] = BENCH
SPEC.loader.exec_module(BENCH)


class Decks(unittest.TestCase):
    def test_rc_ladder_has_1000_elements(self):
        lines = BENCH.rc_ladder().splitlines()
        self.assertEqual(sum(1 for line in lines if line[:1] in "RC" and not line.startswith("Rin")), 1000)

    def test_ngspice_deck_prints_rusage(self):
        for name in BENCH.DECKS:
            deck = BENCH.ngspice_deck(name)
            self.assertIn("rusage all", deck)
            self.assertTrue(deck.rstrip().endswith(".end"))
        self.assertIn("while k < 1000", BENCH.ngspice_deck("sweep"))

    def test_thousand_run_decks_save_one_node(self):
        # R10-PERF-3: the sweep and mc decks save v(n500) only, in both tools; rc1000 keeps every node.
        self.assertIn(".save v(n500)", BENCH.DECKS["sweep"])
        self.assertIn(".save v(n500)", BENCH.ngspice_deck("sweep"))
        self.assertNotIn(".save", BENCH.DECKS["rc1000"])

    def test_hefesto_scripts(self):
        self.assertIn("sim runset run -keep none -wait", BENCH.hefesto_script("sweep", 1))
        self.assertIn("sim engine workers 3", BENCH.hefesto_script("mc", 3))
        self.assertIn("-keep measured", BENCH.hefesto_script("mc", 1, "measured"))


class Verdict(unittest.TestCase):
    def report(self, overhead, speedup):
        return {"overhead": {"inv": {"overhead": overhead}},
                "scaling": {"1": {"speedup": 1.0, "required": 0.6}, "2": {"speedup": speedup, "required": 1.2}}}

    def test_gates(self):
        self.assertAlmostEqual(BENCH.overhead(1.05, 1.0), 0.05)
        self.assertEqual(BENCH.verdict(self.report(0.05, 1.5)), 0)
        self.assertEqual(BENCH.verdict(self.report(0.2, 1.5)), 1)
        self.assertEqual(BENCH.verdict(self.report(0.05, 1.0)), 1)
        self.assertEqual(BENCH.verdict(self.report(None, 1.5)), 2)
        self.assertIsNone(BENCH.overhead(1.0, None))
        self.assertIsNone(BENCH.overhead(1.0, 0.0))


class WallReference(unittest.TestCase):
    """Q-SIM-32: the overhead's reference is the standalone ngspice executable's wall time."""

    def test_single_run_decks_write_their_raw_file(self):
        work = Path("/w")
        for name in ("inv", "rc1000"):
            command, raw = BENCH.ngspice_command("ngspice", work, name)
            self.assertEqual(command, ["ngspice", "-b", "-r", str(work / f"wall_{name}.raw"),
                                       str(work / f"wall_{name}.cir")])
            self.assertEqual(raw, work / f"wall_{name}.raw")
            deck = BENCH.ngspice_wall_deck(name)
            self.assertNotIn(".control", deck)  # nothing beside the analysis and the raw file
            self.assertTrue(deck.rstrip().endswith(".end"))
        command, raw = BENCH.ngspice_command("ngspice", work, "sweep")
        self.assertIsNone(raw)  # `-keep none`: Hefesto stores no point either
        self.assertIn("while k < 1000", BENCH.ngspice_wall_deck("sweep"))
        self.assertNotIn("rusage", BENCH.ngspice_wall_deck("sweep"))

    def test_overhead_uses_the_median_wall_time(self):
        calls = iter([0.30, None, 0.10, 0.20])
        saved = (BENCH.hefesto_time, BENCH.ngspice_wall_time, BENCH.ngspice_time, BENCH.DECKS,
                 BENCH.ngspice_memory_time)
        try:
            BENCH.DECKS = {"inv": BENCH.INV}
            BENCH.ngspice_memory_time = lambda *a, **k: 0.25
            BENCH.hefesto_time = lambda *a, **k: 0.22
            BENCH.ngspice_wall_time = lambda *a, **k: next(calls)
            BENCH.ngspice_time = lambda *a, **k: 0.05
            args = type("Args", (), {"cli": "cli", "ngspice": "ng", "work": Path("/w"), "repeat": 4,
                                     "long_run": 120.0})()
            result = BENCH.measure_overheads(args)["inv"]
        finally:
            (BENCH.hefesto_time, BENCH.ngspice_wall_time, BENCH.ngspice_time, BENCH.DECKS,
             BENCH.ngspice_memory_time) = saved
        self.assertAlmostEqual(result["diagnostics"]["ngspice_memory_s"], 0.25)  # information only
        self.assertAlmostEqual(result["ngspice_wall_s"], 0.20)  # median of the runs that finished
        self.assertAlmostEqual(result["overhead"], 0.10)        # (0.22 - 0.20) / 0.20, not against 0.05
        self.assertAlmostEqual(result["analysis_s"], 0.05)      # reported only
        self.assertEqual((result["runs"], result["statistic"], result["long_workload"]), (4, "median", False))


class LongWorkload(unittest.TestCase):
    """Regression (PR #190, perf job 148396987512): the sweep (~850 s per ngspice run on the Linux runner)
    with three gate runs per side plus the information-only analysis run pushed the step past 150 min.
    A long workload is gated on the minimum of two runs per side and skips its extra runs; the 10 % gate
    and the ngspice wall-time reference are unchanged."""

    def measure(self, walls, repeat=3, name="sweep"):
        calls = {"wall": iter(walls), "hefesto": 0, "analysis": 0, "memory": 0}

        def hefesto(*a, **k):
            calls["hefesto"] += 1
            return 880.0 - calls["hefesto"]  # 879, 878, ...

        def counted(key, value):
            def run(*a, **k):
                calls[key] += 1
                return value
            return run
        saved = (BENCH.hefesto_time, BENCH.ngspice_wall_time, BENCH.ngspice_time, BENCH.ngspice_memory_time)
        try:
            BENCH.hefesto_time = hefesto
            BENCH.ngspice_wall_time = lambda *a, **k: next(calls["wall"])
            BENCH.ngspice_time = counted("analysis", 850.0)
            BENCH.ngspice_memory_time = counted("memory", 1.0)
            args = type("Args", (), {"cli": "cli", "ngspice": "ng", "work": Path("/w"), "repeat": repeat,
                                     "long_run": 120.0})()
            return BENCH.measure_deck(args, name), calls
        finally:
            (BENCH.hefesto_time, BENCH.ngspice_wall_time, BENCH.ngspice_time,
             BENCH.ngspice_memory_time) = saved

    def test_long_workload_is_gated_on_the_minimum_of_two_runs(self):
        result, calls = self.measure([850.0, 845.0])
        self.assertTrue(result["long_workload"])
        self.assertEqual((result["runs"], result["statistic"]), (2, "min"))
        self.assertEqual(calls["hefesto"], 2)
        self.assertAlmostEqual(result["ngspice_wall_s"], 845.0)
        self.assertAlmostEqual(result["job_s"], 878.0)
        self.assertAlmostEqual(result["overhead"], (878.0 - 845.0) / 845.0)  # same 10 % gate, same reference

    def test_long_workload_skips_the_information_only_runs(self):
        result, calls = self.measure([850.0, 845.0], name="rc1000")
        self.assertEqual((calls["analysis"], calls["memory"]), (0, 0))
        self.assertEqual(result["analysis_s"], BENCH.SKIPPED)
        self.assertEqual(result["diagnostics"]["ngspice_memory_s"], BENCH.SKIPPED)
        report = {"host": "h", "workers": 1, "overhead": {"rc1000": result},
                  "scaling": {"1": {"s": 1.0, "speedup": 1.0, "required": 0.6}},
                  "storage": {"measured_bytes": 1, "all_bytes": 2, "ratio": 0.5}}
        text = BENCH.summary(report)
        self.assertIn("| min of 2 | skipped (long workload) |", text)
        self.assertIn("rc1000 skipped (long workload)", text)
        self.assertEqual(BENCH.verdict(report), 0)

    def test_short_workload_keeps_the_median_and_its_diagnostics(self):
        result, calls = self.measure([0.9, 0.95, 0.92], name="rc1000")
        self.assertFalse(result["long_workload"])
        self.assertEqual((result["runs"], result["statistic"]), (3, "median"))
        self.assertAlmostEqual(result["ngspice_wall_s"], 0.92)
        self.assertEqual((calls["hefesto"], calls["analysis"], calls["memory"]), (3, 1, 3))

    def test_plan_and_option(self):
        self.assertEqual(BENCH.gate_plan(3, True), (2, "min"))
        self.assertEqual(BENCH.gate_plan(1, True), (1, "min"))
        self.assertEqual(BENCH.gate_plan(5, False), (5, "median"))
        self.assertFalse(BENCH.is_long(None, 120.0))  # a failed first run is not a long workload
        self.assertFalse(BENCH.is_long(120.0, 120.0))
        self.assertTrue(BENCH.is_long(120.5, 120.0))
        self.assertEqual(BENCH.parse_args(["--ngspice", "n", "--work", "w"]).long_run, 120.0)
        self.assertEqual(BENCH.parse_args(["--ngspice", "n", "--work", "w", "--long-run", "60"]).long_run, 60.0)

    def test_ngspice_wall_time_measures_a_batch_run(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            fake = work / "fake-ngspice"
            # Writes the raw file named after -r, as ngspice -b -r does.
            fake.write_text("#!/bin/sh\nwhile [ $# -gt 0 ]; do [ \"$1\" = -r ] && : > \"$2\"; shift; done\n",
                            encoding="utf-8")
            fake.chmod(0o755)
            elapsed = BENCH.ngspice_wall_time(str(fake), work, "inv")
            self.assertIsNotNone(elapsed)
            self.assertGreater(elapsed, 0.0)
            silent = work / "no-raw"
            silent.write_text("#!/bin/sh\nexit 0\n", encoding="utf-8")
            silent.chmod(0o755)
            self.assertIsNone(BENCH.ngspice_wall_time(str(silent), work, "inv"))  # no result file: a failed run


class Diagnostics(unittest.TestCase):
    """PR #190 (perf job 147659651461): the Linux runner's overhead (inv 10.8 %, rc1000 24.6 %) is absent
    on the M3 Pro; the report now splits every run into CPU time, kernel time, faults and context switches,
    and times ngspice keeping its vectors in memory, without touching the gate."""

    def setUp(self):
        import tempfile
        self.tmp = tempfile.TemporaryDirectory()
        self.work = Path(self.tmp.name)
        self.saved = (BENCH.RUN_TIMEOUT, dict(BENCH.USAGE))
        BENCH.RUN_TIMEOUT = 10.0
        BENCH.USAGE.clear()

    def tearDown(self):
        BENCH.RUN_TIMEOUT = self.saved[0]
        BENCH.USAGE.clear()
        BENCH.USAGE.update(self.saved[1])
        self.tmp.cleanup()

    def test_every_run_records_its_resource_usage(self):
        BENCH.run_tool(["/bin/sh", "-c", "i=0; while [ $i -lt 20000 ]; do i=$((i+1)); done"], self.work, "busy")
        (usage,) = BENCH.USAGE["busy"]
        self.assertEqual(set(usage), set(BENCH.USAGE_FIELDS) | {"wall"})
        self.assertGreater(usage["ru_utime"] + usage["ru_stime"], 0.0)
        self.assertGreater(usage["wall"], 0.0)

    def test_hefesto_job_usage_is_op_minus_base(self):
        def run(utime):
            return {field: 0.0 for field in BENCH.USAGE_FIELDS} | {"ru_utime": utime, "wall": utime}
        BENCH.USAGE["hefesto run_inv_1_op"] = [run(0.5), run(0.7), run(0.6)]
        BENCH.USAGE["hefesto run_inv_1_base"] = [run(0.1)]
        BENCH.USAGE["ngspice wall inv"] = [run(0.4)]
        args = type("Args", (), {"ngspice": "ng", "work": self.work, "repeat": 1})()
        saved = BENCH.ngspice_memory_time
        try:
            BENCH.ngspice_memory_time = lambda *a, **k: 0.45
            d = BENCH.diagnostics(args, "inv")
        finally:
            BENCH.ngspice_memory_time = saved
        self.assertAlmostEqual(d["hefesto_job"]["ru_utime"], 0.5)
        self.assertAlmostEqual(d["ngspice_wall"]["ru_utime"], 0.4)
        self.assertAlmostEqual(d["ngspice_memory_s"], 0.45)
        self.assertIsNone(BENCH.usage_difference(None, d["ngspice_wall"]))
        lines = "\n".join(BENCH.diagnostics_lines({"overhead": {"inv": {"diagnostics": d}}}))
        self.assertIn("| inv | Hefesto job | 0.500 |", lines)
        self.assertIn("inv 0.45", lines)

    def test_memory_deck_keeps_vectors_and_writes_raw(self):
        deck = BENCH.ngspice_memory_deck("rc1000")
        self.assertIn("run\nwrite mem_rc1000.raw", deck)
        self.assertIn("set filetype=binary", deck)
        self.assertTrue(deck.rstrip().endswith(".end"))
        fake = self.work / "fake-ngspice"
        # Writes the raw file named in the deck, as ngspice's `write` does.
        fake.write_text("#!/bin/sh\n: > mem_inv.raw\n", encoding="utf-8")
        fake.chmod(0o755)
        self.assertIsNotNone(BENCH.ngspice_memory_time(str(fake), self.work, "inv"))
        silent = self.work / "silent"
        silent.write_text("#!/bin/sh\nexit 0\n", encoding="utf-8")
        silent.chmod(0o755)
        self.assertIsNone(BENCH.ngspice_memory_time(str(silent), self.work, "inv"))


class Bounded(unittest.TestCase):
    """Regression (PR #190, perf run 47812300406): the Linux sim-bench step ran 96 silent minutes into the
    job timeout. Every tool run is bounded, killed with its workers past the bound, and logged."""

    def setUp(self):
        import tempfile
        self.tmp = tempfile.TemporaryDirectory()
        self.work = Path(self.tmp.name)
        self.saved = BENCH.RUN_TIMEOUT

    def tearDown(self):
        BENCH.RUN_TIMEOUT = self.saved
        self.tmp.cleanup()

    def tool(self, body):
        path = self.work / "tool"
        path.write_text("#!/bin/sh\n" + body + "\n", encoding="utf-8")
        path.chmod(0o755)
        return str(path)

    def test_a_stuck_tool_and_its_workers_are_killed(self):
        import time
        BENCH.RUN_TIMEOUT = 0.5
        # The child holds the output pipe open: killing only the tool would leave communicate() waiting.
        tool = self.tool("sleep 30 &\nsleep 30")
        started = time.perf_counter()
        self.assertIsNone(BENCH.run_tool([tool], self.work, "stuck"))
        self.assertIsNone(BENCH.ngspice_wall_time(tool, self.work, "inv"))
        self.assertIsNone(BENCH.ngspice_time(tool, self.work, "inv"))
        self.assertIsNone(BENCH.hefesto_time(tool, self.work, "inv"))
        self.assertLess(time.perf_counter() - started, 15.0)

    def test_a_tool_reading_stdin_sees_end_of_file(self):
        BENCH.RUN_TIMEOUT = 10.0
        elapsed, proc = BENCH.run_tool([self.tool("cat; echo done")], self.work, "stdin")
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(proc.stdout, "done\n")

    def test_runs_print_progress(self):
        import contextlib
        import io
        BENCH.RUN_TIMEOUT = 10.0
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            BENCH.run_tool([self.tool("exit 3")], self.work, "ngspice wall inv")
        self.assertIn("sim-bench: ngspice wall inv ...", err.getvalue())
        self.assertIn("sim-bench: ngspice wall inv exit 3 in", err.getvalue())

    def test_timeout_option(self):
        self.assertEqual(BENCH.parse_args(["--ngspice", "n", "--work", "w"]).timeout, 1800.0)
        self.assertEqual(BENCH.parse_args(["--ngspice", "n", "--work", "w", "--timeout", "60"]).timeout, 60.0)


class Runs(unittest.TestCase):
    def test_median_skips_failed_runs(self):
        self.assertEqual(BENCH.median_or_none([None, 2.0, 4.0]), 3.0)
        self.assertIsNone(BENCH.median_or_none([None, None]))
        self.assertIsNone(BENCH.median_or_none([]))

    def test_bin_from_build_links_the_engine_library(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            build = Path(tmp) / "build"
            files = ["src/cli/hefesto-cli", "src/simd/hefesto-simd", "src/simd/hefesto-ngspice-adapter.so",
                     "third_party/ngspice/libngspice-hefesto.so.47"]
            for rel in files:
                (build / rel).parent.mkdir(parents=True, exist_ok=True)
                (build / rel).write_text("x", encoding="utf-8")
            cli = BENCH.bin_from_build(build, Path(tmp) / "bin")
            self.assertTrue((cli.parent / "hefesto-ngspice-adapter.so").is_file())
            # Regression (M9 R10): the adapter's Linux runpath is $ORIGIN/../../third_party/ngspice.
            self.assertTrue((cli.parent / ".." / ".." / "third_party" / "ngspice" / "libngspice-hefesto.so.47").is_file())


if __name__ == "__main__":
    unittest.main()
