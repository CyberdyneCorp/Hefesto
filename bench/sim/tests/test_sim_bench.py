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
