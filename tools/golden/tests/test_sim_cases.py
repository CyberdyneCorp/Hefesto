# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Tests of the SIM golden cases written by tools/golden/authoring/sim_cases.py (m9-lvs-simulation task 3.6)."""
from __future__ import annotations

import re
import sys
import tomllib
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN))
sys.path.insert(0, str(GOLDEN / "authoring"))

import sim_cases  # noqa: E402
from compare import COMPARATORS  # noqa: E402
from goldenlib.case import load_case  # noqa: E402
from goldenlib.deviations import load as load_deviations  # noqa: E402

CASES_MD = REPO / "tests" / "golden" / "SIM" / "CASES.md"
SPECS = REPO / "openspec" / "specs"
# Design D19 "iPadOS cases": the SIM cases and legs deferred to M14. SIM-ENG-09, SIM-ENG-10 and SIM-RES-07 replay
# on the desktop engine leg since M9 R11 (their compared files are reference vectors the desktop engine matches).
D19_M14 = ["SIM-ENG-01:ipados-values.csv", "SIM-ENG-07", "SIM-ENG-12", "SIM-ENG-13:ipados-inv.raw"]


class SimCasesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases = sim_cases.all_cases()

    def test_one_case_per_cases_md_row(self):
        rows = re.findall(r"^\| (SIM-[A-Z]+-\d+) \|", CASES_MD.read_text(encoding="utf-8"), re.MULTILINE)
        self.assertEqual(len(rows), 53)
        self.assertEqual(sorted(c.id for c in self.cases), sorted(rows))

    def test_committed_cases_match_the_generator(self):
        self.assertEqual(sim_cases.write(self.cases, check=True), [])
        self.assertFalse(sim_cases.write_deferrals(self.cases, check=True))

    def test_every_case_is_valid_tagged_and_has_provenance(self):
        headings: dict[str, set[str]] = {}
        for case in self.cases:
            with self.subTest(case=case.id):
                loaded = load_case(sim_cases.CASES / case.id, COMPARATORS)
                if loaded.capability not in headings:
                    text = (SPECS / loaded.capability / "spec.md").read_text(encoding="utf-8")
                    headings[loaded.capability] = set(re.findall(r"^### Requirement: (.+)$", text, re.MULTILINE))
                self.assertTrue(loaded.requirements)
                self.assertTrue(set(loaded.requirements) <= headings[loaded.capability], loaded.requirements)
                manifest = tomllib.loads((sim_cases.CASES / case.id / "case.toml").read_text(encoding="utf-8"))
                self.assertIn("hefesto", manifest["provenance"])

    def test_declared_tolerances(self):
        # Raw files compare under raw-tolerance (Q-SIM-10); value tables under meas-table with a tolerance
        # (the version strings of SIM-ENG-14/15 compare exactly).
        for case in self.cases:
            for name, _, comparator, _ in case.outputs:
                with self.subTest(case=case.id, output=name):
                    self.assertIn(comparator, COMPARATORS)
                    if name.endswith(".raw") and name != "trunc.raw":
                        self.assertEqual(comparator, "raw-tolerance")
                    if name.endswith("values.csv") and case.id not in ("SIM-ENG-14", "SIM-ENG-15"):
                        self.assertTrue(comparator.startswith("meas-table:"), comparator)

    def test_m14_deferrals_are_exactly_design_d19(self):
        self.assertEqual(sim_cases.m14_deferred(self.cases), sorted(D19_M14))
        deviations = load_deviations(REPO / "tests" / "golden")
        listed = []
        for case in self.cases:
            entry = deviations.get(case.id)
            if entry is None:
                continue
            if entry.deferred == "M14":
                listed.append(f"{case.id}:{entry.outputs[0]}" if case.id in sim_cases.M14_LEGS else case.id)
                continue
            listed += [f"{case.id}:{name}" for name, milestone in entry.deferred_outputs if milestone == "M14"]
        self.assertEqual(sorted(listed), sorted(D19_M14))
        for item in D19_M14:
            case_id = item.split(":")[0]
            self.assertIn("needs the iPadOS in-process engine (M14)", deviations[case_id].reason)

    def test_only_the_cases_left_are_deferred_to_m9_with_a_reason(self):
        """M9 R11: a case replays on the engine leg with nothing deferred unless sim_cases.LEFT names it."""
        deviations = load_deviations(REPO / "tests" / "golden")
        for case in self.cases:
            if case.id in sim_cases.M14_CASES:
                continue
            with self.subTest(case=case.id):
                if case.id not in sim_cases.LEFT:
                    entry = deviations.get(case.id)
                    self.assertTrue(entry is None or entry.deferred == "M14", case.id)
                    continue
                entry = deviations[case.id]
                if case.id in sim_cases.DECIDED:
                    # M9 R11 integration: outputs an approved row covers are decided deviations naming it.
                    rows, decided = sim_cases.DECIDED[case.id]
                    self.assertEqual(entry.decisions, rows)
                    self.assertTrue(set(decided) <= set(entry.outputs))
                    self.assertEqual(entry.deferred, "M9" if set(entry.outputs) - set(decided) else "")
                else:
                    self.assertEqual(entry.deferred, "M9")
                self.assertTrue(set(entry.outputs) <= {o[0] for o in case.outputs})
                self.assertTrue(deviations[case.id].reason)

    def test_re_authored_cases_of_d19(self):
        by_id = {c.id: c for c in self.cases}
        self.assertIn("sim engine workers 1", by_id["SIM-ENG-04"].hefesto)
        self.assertIn("replaced worker", by_id["SIM-ENG-06"].description)
        self.assertIn("256 MiB", by_id["SIM-ENG-11"].description)

    def test_reference_decks_end_with_their_control_block(self):
        for case in self.cases:
            for deck in case.decks:
                text = sim_cases.reference_deck(case.id, deck)
                with self.subTest(case=case.id, deck=deck.name):
                    self.assertTrue(text.rstrip().endswith(".endc\n.end"))
                    self.assertIn("set numdgt=12", text)


    def test_status_loops_end_on_every_final_state(self):
        # Regression (M9 R7 integration): a loop that waited for `completed` or
        # a progress value spun until replay's timeout when the job failed.
        loop = re.compile(r"while \{([^{}]|\{[^{}]*\})*sim status")
        for path in sorted((REPO / "tests/golden/SIM/cases").glob("*/input/hefesto.tcl")):
            for line in path.read_text().splitlines():
                if loop.search(line):
                    with self.subTest(case=path.parts[-3], line=line):
                        self.assertIn("ni {completed failed cancelled}", line)

if __name__ == "__main__":
    unittest.main()
