# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Unit tests of bench/lvs/lvs_bench.py (m9-lvs-simulation task 19.1)."""
import importlib.util
import json
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("lvs_bench", HERE.parent / "lvs_bench.py")
BENCH = importlib.util.module_from_spec(SPEC)
sys.modules["lvs_bench"] = BENCH
SPEC.loader.exec_module(BENCH)


class Netlists(unittest.TestCase):
    def test_device_counts(self):
        self.assertEqual(BENCH.device_count(BENCH.netlist_text("flat50k", False)), 50_000)
        # 500 inverters per block; the top's calls are X cards.
        block = BENCH.netlist_text("hier1m", False)
        self.assertEqual(BENCH.device_count(block), 1_000)
        self.assertEqual(sum(1 for line in block.splitlines() if line.startswith("X")), 1_000)
        cells = BENCH.netlist_text("cells", True)
        self.assertEqual(sum(1 for line in cells.splitlines() if line.startswith(".subckt cell")), 400)

    def test_second_netlist_differs_but_has_the_same_devices(self):
        a, b = BENCH.netlist_text("cells", False), BENCH.netlist_text("cells", True)
        self.assertNotEqual(a.splitlines()[1:], b.splitlines()[1:])
        self.assertEqual(BENCH.device_count(a), BENCH.device_count(b))

    def test_deterministic(self):
        self.assertEqual(BENCH.netlist_text("cells", True), BENCH.netlist_text("cells", True))


class Gate(unittest.TestCase):
    def write(self, folder: Path, tool: str, workload: str, base: int, op: int):
        for kind, value in (("base", base), ("op", op)):
            (folder / f"callgrind.{tool}.{workload}.{kind}").write_text(f"events: Ir\nsummary: {value}\n")

    def test_netgen_then_baseline(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            self.write(folder, "hefesto", "cells", 10, 110)
            self.write(folder, "netgen", "cells", 20, 220)
            judged = BENCH.verdicts(folder, {}, ["cells"], 0.02)
            self.assertTrue(judged[0].ok)
            self.assertIn("netgen", BENCH.report(judged))
            self.assertFalse(BENCH.verdicts(folder, {"cells": 90}, ["cells"], 0.02)[0].ok)
            baseline = folder / "baseline.json"
            baseline.write_text(json.dumps({"workloads": {}}))
            self.assertEqual(BENCH.record(baseline, judged, "1", "abc"), [])
            self.assertEqual(json.loads(baseline.read_text())["workloads"]["cells"]["instructions"], 100)

    def test_missing_count(self):
        with tempfile.TemporaryDirectory() as tmp:
            judged = BENCH.verdicts(Path(tmp), {}, ["flat50k"], 0.02)
            self.assertEqual(BENCH.GDS_GATE.exit_status(judged), 2)


if __name__ == "__main__":
    unittest.main()
