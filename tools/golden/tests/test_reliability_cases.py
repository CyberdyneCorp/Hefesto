# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Tests of the RELIABILITY golden authoring (m10-reliability design D15, task 12.1): the committed cases equal a
fresh write, two writes give the same bytes, every manifest loads, and the gates hold the cases design D1 names.

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import filecmp
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE.parent / "authoring"))

import reliability_cases as rc  # noqa: E402
from compare import COMPARATORS  # noqa: E402
from goldenlib.case import load_case  # noqa: E402


class GeneratedCases(unittest.TestCase):
    def test_committed_cases_match_a_fresh_write(self):
        self.assertEqual(rc.check(), [])

    def test_two_writes_give_the_same_bytes(self):
        with tempfile.TemporaryDirectory() as one, tempfile.TemporaryDirectory() as two:
            rc.write_all(Path(one))
            rc.write_all(Path(two))
            compared = filecmp.dircmp(one, two)
            self.assertEqual(diff_files(compared), [])

    def test_every_case_manifest_loads(self):
        for case_dir in sorted(rc.CASES.iterdir()):
            case = load_case(case_dir, COMPARATORS)
            self.assertEqual(case.area, "RELIABILITY")

    def test_gates_are_those_of_design_d1(self):
        self.assertEqual(rc.gate_cases("G1-NET"), ["REL-IR-06", "REL-IR-18"])
        spice = [f"REL-IR-{n:02d}" for n in (1, 2, 3, 4, 5, 7, 10, 15, 17)]
        self.assertEqual(rc.gate_cases("G1-SPICE"), spice)

    def test_inv_chain_on_the_three_pdks(self):
        files = rc.all_files()
        self.assertIn("input/inv_chain_build-ihp-sg13g2.tcl", files["REL-IR-07"])
        for variant in ("sky130A", "ihp-sg13g2", "gf180mcuD"):
            self.assertIn(f"input/inv_chain_build-{variant}.tcl", files["REL-IR-15"])
        for variant in ("gf180mcuD", "sky130A"):
            self.assertIn(f"input/inv_chain_build-{variant}.tcl", files["REL-IR-17"])

    def test_dynamic_decks_name_the_integration_method(self):
        deck = rc.all_files()["REL-IR-05"]
        self.assertIn(".options method=gear maxord=1", deck["input/ref/rc_be.cir"])
        self.assertIn(".options method=trap", deck["input/ref/rc_trap.cir"])

    def test_network_scripts_turn_simplification_off(self):
        for case_id in ("REL-IR-06", "REL-IR-18"):
            script = rc.all_files()[case_id]["input/commands.tcl"]
            for command in ("extresist simplify off", "extresist extout on", "extresist all"):
                self.assertIn(command, script)

    def test_mesh10_has_the_spec_network(self):
        deck = rc.all_files()["REL-IR-04"]["input/mesh10.cir"]
        self.assertEqual(sum(line.startswith("R") for line in deck.splitlines()), 180)
        self.assertEqual(sum(line.startswith("I_") for line in deck.splitlines()), 100)


def diff_files(compared: filecmp.dircmp) -> list[str]:
    out = [*compared.diff_files, *compared.left_only, *compared.right_only]
    for sub in compared.subdirs.values():
        out += diff_files(sub)
    return out


if __name__ == "__main__":
    unittest.main()
