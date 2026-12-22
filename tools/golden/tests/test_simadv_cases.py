# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Tests of the SIMADV golden cases written by tools/golden/authoring/simadv_cases.py (m9-lvs-simulation task 3.6)."""
from __future__ import annotations

import re
import subprocess
import sys
import tempfile
import tomllib
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN))
sys.path.insert(0, str(GOLDEN / "authoring"))

import simadv_cases  # noqa: E402
from compare import COMPARATORS  # noqa: E402
from goldenlib.case import load_case  # noqa: E402

CASES_MD = REPO / "tests" / "golden" / "SIMADV" / "CASES.md"
SPECS = REPO / "openspec" / "specs"
# Design D19 "iPadOS cases": the SIMADV cases and legs deferred to M14.
D19_M14 = ["SIMADV-MC-04:ipados-values.csv", "SIMADV-MC-13", "SIMADV-SW-07"]


class SimadvCasesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases = simadv_cases.all_cases()

    def test_one_case_per_m9_cases_md_row(self):
        rows = re.findall(r"^\| (SIMADV-(?!OPT)[A-Z]+-\d+) \|", CASES_MD.read_text(encoding="utf-8"), re.MULTILINE)
        self.assertEqual(len(rows), 40)  # the 5 SIMADV-OPT rows are M11's
        self.assertEqual(sorted(c.id for c in self.cases), sorted(rows))

    def test_committed_cases_match_the_generator(self):
        self.assertEqual(simadv_cases.write(self.cases, check=True), [])
        self.assertFalse(simadv_cases.write_deferrals(self.cases, check=True))

    def test_every_case_is_valid_tagged_and_has_provenance(self):
        headings: dict[str, set[str]] = {}
        for case in self.cases:
            with self.subTest(case=case.id):
                loaded = load_case(simadv_cases.CASES / case.id, COMPARATORS)
                if loaded.capability not in headings:
                    text = (SPECS / loaded.capability / "spec.md").read_text(encoding="utf-8")
                    headings[loaded.capability] = set(re.findall(r"^### Requirement: (.+)$", text, re.MULTILINE))
                self.assertTrue(loaded.requirements)
                self.assertTrue(set(loaded.requirements) <= headings[loaded.capability], loaded.requirements)
                manifest = tomllib.loads((simadv_cases.CASES / case.id / "case.toml").read_text(encoding="utf-8"))
                self.assertIn("hefesto", manifest["provenance"])
                self.assertEqual(manifest["area"], "SIMADV")

    def test_declared_tolerances(self):
        for case in self.cases:
            for name, _, comparator, _ in case.outputs:
                with self.subTest(case=case.id, output=name):
                    if name.endswith(".csv") and name not in ("exit.csv",):
                        self.assertTrue(comparator.startswith("meas-table"), comparator)
                    else:
                        self.assertIn(comparator, ("bytes", "raw-tolerance"))

    def test_harness_lists_exactly_the_d19_cases_as_deferred_to_m14(self):
        self.assertEqual(simadv_cases.m14_deferred(self.cases), D19_M14)
        block = simadv_cases.deferral_block(self.cases)
        self.assertEqual(sorted(re.findall(r'^\[(SIMADV-[A-Z]+-\d+)\]\ndeferred = "M14"', block, re.MULTILINE)),
                         ["SIMADV-MC-13", "SIMADV-SW-07"])
        # M9 R11 integration: MC-04's captured values.csv still differs (LEFT), so its entry defers that output
        # to M9 and its iPadOS leg to M14.
        self.assertIn('[SIMADV-MC-04]\ndeferred = "M9"\ndeferred_outputs = { "ipados-values.csv" = "M14" }', block)

    def test_only_the_cases_left_are_deferred(self):
        """M9 R11: a case is deferred only when it is an iPadOS case or leg, or LEFT names it."""
        block = simadv_cases.deferral_block(self.cases)
        deferred = set(simadv_cases.M14_CASES) | set(simadv_cases.M14_LEGS) | set(simadv_cases.LEFT)
        for case in self.cases:
            self.assertEqual(f"[{case.id}]" in block, case.id in deferred, case.id)
        for case_id in simadv_cases.REPLAYS + simadv_cases.ENGINE_REPLAYS:
            self.assertNotIn(f"[{case_id}]", block)

    def test_engine_cases_require_the_engine(self):
        # replay.py skips requires_engine cases without --engine: the golden legs of ci.yml have no engine
        # (M9 R10, engine-boundary-release replays them).
        for case in self.cases:
            text = simadv_cases.case_toml(case)
            data = tomllib.loads(text)
            wanted = case.id in simadv_cases.ENGINE_REPLAYS or (
                case.id not in simadv_cases.REPLAYS and simadv_cases.ENGINE in case.reason)
            self.assertEqual(data["hefesto"].get("requires_engine", False), wanted, case.id)
        for case_id in simadv_cases.ENGINE_REPLAYS:
            self.assertTrue(simadv_cases.needs_engine(next(c for c in self.cases if c.id == case_id)))
        for case_id in simadv_cases.REPLAYS:
            self.assertFalse(simadv_cases.needs_engine(next(c for c in self.cases if c.id == case_id)))

    def test_computed_references_run(self):
        # The independent Python references reproduce the values the spec scenarios fix.
        expected = {"SIMADV-MC-01": ["s_1_0,875784623", "s_1_1,2120735756", "s_1_2,1645304719", "s_42_0,1749773200",
                                     "s_42_1,112509509"],
                    "SIMADV-MEAS-03": ["prec,-1.5", "gbw,1000000000.0"],
                    "SIMADV-MEAS-07": ["yield,0.95", "lo,0.8882495307680808", "hi,0.9784563208456319"]}
        for case_id, rows in expected.items():
            with self.subTest(case=case_id), tempfile.TemporaryDirectory() as tmp:
                ref = simadv_cases.CASES / case_id / "input" / "ref.py"
                subprocess.run([sys.executable, "-I", str(ref)], cwd=tmp, check=True)
                text = (Path(tmp) / "out" / "values.csv").read_text(encoding="utf-8")
                for row in rows:
                    self.assertIn(row + "\n", text)


if __name__ == "__main__":
    unittest.main()
