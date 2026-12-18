# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""bench/shuttle: the shuttle export bench and its gates.

m13-tapeout-shuttle design D15, task 12.1: the export within 1.10 x the views' callgrind
instructions (then the recorded baseline + 2 %), the ChipFoundry export's peak RSS within
1.2 x `gds write`, manifest hashing >= 300 MB/s, `.zip` >= 50 MB/s, validate <= 200 ms and the
profiles <= 20 ms (M3 Pro targets).
[cap:hefesto-performance][req:Shuttle export throughput]

Run with: python3 -m unittest discover -s bench/shuttle/tests
"""

import importlib.util
import json
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]


def load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules.setdefault(name, module)
    spec.loader.exec_module(module)
    return module


GATE = load("shuttle_gate", REPO / "bench" / "shuttle" / "shuttle_gate.py")
BENCH = load("shuttle_bench", REPO / "bench" / "shuttle" / "shuttle_bench.py")


def row(s=0.0, rss=100, ins=None):
    return {"s": s, "peak_rss": rss, "status": 0, "instructions": ins}


def report(machine="runner", **overrides):
    results = {
        "tt-export": {"base": row(0.5, ins=1000), "views": row(0.6, ins=2000), "export": row(0.65, ins=2050)},
        "cf-export": {"base": row(1, 100, 10_000), "views": row(2, 300, 20_000), "gds": row(1.5, 200, 15_000),
                      "export": row(2.1, 230, 20_500)},
        "hash": {"base": row(0.5), "big": row(1.0)},
        "zip": {"base": row(1.0), "zip": row(2.0)},
        "validate": {"base": row(0.30), "validate": row(0.35)},
        "profiles": {"base": row(0.300), "profiles": row(0.310)},
    }
    results.update(overrides)
    return {"machine_name": machine, "big_file_bytes": 200_000_000, "results": results, "failed": []}


class GateTest(unittest.TestCase):
    def test_every_target_met(self):
        rows = GATE.checks(report("m3-pro"), {})
        self.assertTrue(all(ok for _, ok in rows), rows)
        self.assertEqual(len(rows), 8)

    def test_export_above_the_views_ratio_fails(self):
        bad = report(**{"tt-export": {"base": row(ins=1000), "views": row(ins=2000), "export": row(ins=2200)}})
        failed = [text for text, ok in GATE.checks(bad, {}) if not ok]
        self.assertTrue(any(text.startswith("tt-export") for text in failed), failed)

    def test_views_counted_as_nothing_fails(self):
        # Regression (perf run 50266987797): callgrind counted 0 instructions for the views and the
        # ratio check was dropped, so the gate passed with no instruction check at all.
        zero = {"base": row(ins=0), "views": row(ins=0), "export": row(ins=500)}
        failed = [text for text, ok in GATE.checks(report(**{"tt-export": zero}), {}) if not ok]
        self.assertTrue(any(text.startswith("tt-export: no instruction count") for text in failed), failed)
        # Without --callgrind there is nothing to check.
        timed = {"base": row(), "views": row(), "export": row()}
        rows = GATE.checks(report(**{"tt-export": timed}), {})
        self.assertFalse(any(text.startswith("tt-export: no instruction") for text, _ in rows))

    def test_recorded_baseline_replaces_the_ratio(self):
        baseline = {"runner": {"instructions": {"tt-export": 1000, "cf-export": 10_500}}}
        rows = dict(GATE.checks(report(), baseline))
        self.assertIn("tt-export: 1,050 instructions, baseline 1,000 + 2 %", rows)
        self.assertFalse(rows["tt-export: 1,050 instructions, baseline 1,000 + 2 %"])

    def test_rss_above_1_2_times_the_views_fails(self):
        # Q-TAPEOUT-338: the views' peak (gds + lef + def), not gds write alone.
        bad = report(**{"cf-export": {"base": row(rss=1), "views": row(rss=100), "gds": row(rss=10),
                                      "export": row(rss=121)}})
        failed = [text for text, ok in GATE.checks(bad, {}) if not ok]
        self.assertTrue(any("peak RSS" in text for text in failed), failed)

    def test_wall_targets_gate_only_the_m3_pro(self):
        slow = {"validate": {"base": row(0.1), "validate": row(0.5)}}
        self.assertTrue(all(ok for _, ok in GATE.checks(report("runner", **slow), {})))
        self.assertFalse(all(ok for _, ok in GATE.checks(report("m3-pro", **slow), {})))

    def test_throughput(self):
        slow = {"hash": {"base": row(0.0), "big": row(1.0)}}  # 200 MB/s < 300
        self.assertFalse(all(ok for _, ok in GATE.checks(report("m3-pro", **slow), {})))

    def test_record_writes_the_counts(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "r.json"
            path.write_text(json.dumps(report()))
            base = Path(tmp) / "b.json"
            self.assertEqual(GATE.main([str(path), "--baseline", str(base), "--record", "7", "--commit", "abc"]), 0)
            self.assertEqual(json.loads(base.read_text())["runner"],
                             {"instructions": {"tt-export": 1050, "cf-export": 10_500}, "run": "7", "commit": "abc"})


class BenchTest(unittest.TestCase):
    def test_scripts_name_every_workload(self):
        every = BENCH.scripts(Path("/work"))
        self.assertEqual(tuple(every), BENCH.WORKLOADS)
        for name, items in every.items():
            self.assertEqual(items[0].name, "base", name)
            for item in items:
                self.assertTrue(item.text.startswith("tech load sky130A.tech -noprompt\n"), name)
        exports = [item for items in every.values() for item in items if "shuttle export" in item.text]
        self.assertTrue(exports and all(item.expect for item in exports))
        self.assertIn("shuttle export tinytapeout-sky130A /work/tt-out -top tt_um_bench -slot 1x1",
                      every["tt-export"][2].text)
        self.assertIn("-zip /work/big.zip", every["zip"][1].text)

    def test_technology_is_staged_beside_the_scripts(self):
        # Regression (perf run 50035500656): `tech load <absolute path>` did not find sky130A.tech's
        # included part files, so every workload ran without a GDS style and measured nothing.
        with tempfile.TemporaryDirectory() as tmp:
            tech, work = Path(tmp) / "tech", Path(tmp) / "work"
            tech.mkdir()
            work.mkdir()
            for name in ("sky130A.tech", "sky130A-cifout.tech", "README"):
                (tech / name).write_text(name)
            BENCH.stage_tech(tech, work)
            self.assertEqual(sorted(p.name for p in work.iterdir()), ["sky130A-cifout.tech", "sky130A.tech"])

    def test_missing_output_fails_the_script(self):
        # Regression (perf run 50035500656): a script that exits 0 without writing its file is a failure.
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            (work / "made").write_text("x")
            items = [BENCH.Script("base", ""), BENCH.Script("ok", "", "made"), BENCH.Script("bad", "", "absent")]
            args = type("Args", (), {"hefesto_cli": "cli", "repeat": 1, "callgrind": False})()
            original = BENCH.best_of
            BENCH.best_of = lambda *_: {"s": 0.0, "peak_rss": 0, "status": 0}
            try:
                rows = BENCH.run_workload("w", items, args, work)
            finally:
                BENCH.best_of = original
            self.assertEqual([rows[n]["status"] for n in ("base", "ok", "bad")], [0, 0, BENCH.MISSING_OUTPUT])
            self.assertEqual(rows["bad"]["missing"], "absent")

    def test_signoff_toggle_keeps_collection_on(self):
        # Regression (perf run 50266987797): --toggle-collect alone starts with collection off.
        self.assertEqual(BENCH.SIGNOFF_TOGGLE[-1], "--collect-atstart=yes")
        self.assertTrue(BENCH.SIGNOFF_TOGGLE[0].startswith("--toggle-collect="))

    def test_callgrind_total(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "out"
            path.write_text("version: 1\ncmd: x\nsummary: 12345\n")
            self.assertEqual(BENCH.callgrind_instructions(path), 12345)

    def test_big_project_is_200_mb(self):
        with tempfile.TemporaryDirectory() as tmp:
            BENCH.write_project(Path(tmp), big=True)
            self.assertEqual((Path(tmp) / "docs" / "info.md").stat().st_size, 200_000_000)


if __name__ == "__main__":
    unittest.main()
