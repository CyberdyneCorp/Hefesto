# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The density comparators density-text and density-json on hand-made pairs (m13-tapeout-fill task 4.3).

cap:hefesto-testing-strategy req:Golden compatibility suite
cap:tapeout-fill-and-density req:Density report
"""
from __future__ import annotations

import io
import json
import unittest

from compare import COMPARATORS, PAIRWISE, compare_bytes
from compare import density_json, density_text

# A check_density.py report in the order the script prints it (open_pdks c6df28c1, check_density.py:143-825),
# cut down to one tile and two layers.
REPORT = b"""Running density checks on file chip.gds
Started reading GDS: 12/02/26 10:00:00
Reading "chip".
Starting density checks: 12/02/26 10:00:01
XTILES: 10
YTILES: 10
XFRAC: 1.0
YFRAC: 1.0
Density results for tile x=0 y=0
FOM: 0.5
MET1: 0.25
Ended: 12/02/26 10:00:09
Magic exited with status 0
Stepped area density results (total tiles = 1):
Side adjustment = 1.000
Top adjustment = 1.000

FOM Density:
Tile (0, 0):   0.500

MET1 Density:
Tile (0, 0):   0.250
***Error:  MET1 Density < 35%

Whole-chip (global) density results:

FOM Density: 0.500

MET1 Density: 0.250
***Error:  MET1 Density < 35%

Done!
"""


def changed(old: bytes, new: bytes, count: int = 1) -> bytes:
    assert old in REPORT
    return REPORT.replace(old, new, count)


class DensityTextTest(unittest.TestCase):
    def check(self, actual: bytes) -> str | None:
        result = compare_bytes(REPORT, actual, density_text.NAME)
        return None if result.equal else result.detail

    def test_identical_and_time_stamps_masked(self):
        self.assertIsNone(self.check(REPORT))
        self.assertIsNone(self.check(changed(b"10:00:09", b"23:59:59")))
        self.assertIsNone(self.check(changed(b"Started reading GDS: 12/02/26 10:00:00", b"Started reading GDS: x")))

    def test_only_the_documented_fields_are_masked(self):
        self.assertIn("line 1 (run)", self.check(changed(b"chip.gds", b"chip2.gds")))
        self.assertIn("line 9 (run)", self.check(changed(b"status 0", b"status 1")))
        self.assertIn("(run)", self.check(changed(b"XTILES: 10", b"XTILES: 11")))

    def test_magic_console_lines_are_not_compared(self):
        """Q-TAPEOUT-138: Magic's banner, start-up and read messages are host mechanics."""
        banner = b"Magic 8.3 revision 694 - Compiled on Wed Dec  2 15:42:53 UTC 2026.\n"
        limit = b"WARNING: RLIMIT_NOFILE is above 1024 [rlim_cur=65536]\n"
        with_host = changed(b"Reading", banner + limit + b"Reading")
        self.assertIsNone(self.check(with_host))
        self.assertIsNone(self.check(changed(b'Reading "chip".\n', b"")))
        self.assertIsNone(self.check(changed(b"Reading", b'CIF output style is now "density"\nReading')))

    def test_run_messages_may_interleave_but_data_lines_keep_their_order(self):
        """check_density.py interleaves Magic's stdout and stderr by timing (select loop)."""
        moved = changed(b'Reading "chip".\n', b"").replace(b"YFRAC: 1.0\n", b'YFRAC: 1.0\nReading "chip".\n')
        self.assertIsNone(self.check(moved))
        swapped = changed(b"FOM: 0.5\nMET1: 0.25\n", b"MET1: 0.25\nFOM: 0.5\n")
        self.assertIn("(tile x=0 y=0)", self.check(swapped))
        self.assertIn("(tile x=0 y=0)", self.check(changed(b"FOM: 0.5\n", b"")))

    def test_sections_name_the_part_of_the_report(self):
        self.assertIn("(tile x=0 y=0)", self.check(changed(b"MET1: 0.25", b"MET1: 0.26")))
        self.assertIn("(stepped)", self.check(changed(b"Side adjustment = 1.000", b"Side adjustment = 0.500")))
        self.assertIn("(FOM windows)", self.check(changed(b"Tile (0, 0):   0.500", b"Tile (0, 0):   0.501")))
        detail = self.check(REPORT.replace(b"MET1 Density: 0.250", b"MET1 Density: 0.251"))
        self.assertIn("(global MET1)", detail)
        self.assertIn("(global)", self.check(changed(b"\nWhole-chip (global) density results:\n\n",
                                                     b"\nWhole-chip (global) density results:\nx\n")))

    def test_error_lines_belong_to_their_layer(self):
        detail = self.check(changed(b"***Error:  MET1 Density < 35%\n\nWhole", b"\n\nWhole"))
        self.assertIn("(MET1 windows)", detail)

    def test_length_difference(self):
        detail = self.check(REPORT[:-1])
        self.assertIn("length differs", detail)
        self.assertIn("first missing line 29, global MET1", detail)

    def test_registered_pairwise(self):
        self.assertIn(density_text.NAME, COMPARATORS)
        self.assertIn(density_text.NAME, PAIRWISE)


def report(**rule) -> bytes:
    base = {"id": "M1.j", "scope": "global", "value": 0.5, "unmerged": 0.52, "pass": True}
    windowed = {"id": "AFil.g2", "scope": "window",
                "windows": [{"origin": [0, 0], "value": 0.2, "pass": False},
                            {"origin": [400, 0], "value": 0.3, "pass": True},
                            {"origin": [200, 400], "value": 0.1, "pass": False}]}
    data = {"schema": "hefesto.density/1", "pdk": "ihp-sg13g2", "boundary": {"source": "prBoundary"},
            "rules": [{**base, **rule}, windowed]}
    return json.dumps(data).encode()


def projection(rules: list, **extra) -> bytes:
    data = {"schema": "hefesto.density/1", "reference": {"tool": "klayout", "deck": "density.drc"}, "rules": rules,
            **extra}
    return json.dumps(data).encode()


class DensityJsonExactTest(unittest.TestCase):
    def check(self, expected: bytes, actual: bytes) -> str | None:
        result = compare_bytes(expected, actual, density_json.NAME)
        return None if result.equal else result.detail

    def test_identical_and_number_spelling(self):
        self.assertIsNone(self.check(report(), report()))
        self.assertIsNone(self.check(report(), report().replace(b'"value": 0.5,', b'"value": 0.50,')))

    def test_value_key_order_and_length(self):
        self.assertIn("$.rules[0].value: expected 0.5, got 0.501", self.check(report(), report(value=0.501)))
        reordered = json.dumps({"pdk": "ihp-sg13g2", "schema": "hefesto.density/1"}).encode()
        self.assertIn("$: keys", self.check(json.dumps({"schema": "hefesto.density/1", "pdk": "ihp-sg13g2"}).encode(),
                                            reordered))
        shorter = json.loads(report())
        shorter["rules"].pop()
        self.assertIn("$.rules: 2 elements expected, got 1", self.check(report(), json.dumps(shorter).encode()))

    def test_types_are_not_mixed(self):
        self.assertIn("$.rules[0].pass", self.check(report(), report(**{"pass": 1})))

    def test_schema_required(self):
        self.assertIn("is not a hefesto.density/1 report", self.check(report(), b'{"schema": "other"}'))
        self.assertIn("is not JSON", self.check(b"{", report()))


class DensityJsonToleranceTest(unittest.TestCase):
    NAME = "density-json:tol=0.001"

    def check(self, expected: bytes, actual: bytes) -> str | None:
        result = compare_bytes(expected, actual, self.NAME)
        return None if result.equal else result.detail

    def test_global_rule_within_tolerance_by_id(self):
        deck = projection([{"id": "M1.j", "unmerged": 0.5205, "pass": True}])
        self.assertIsNone(self.check(deck, report()))
        self.assertIn("$.rules[id=M1.j].unmerged", self.check(deck, report(unmerged=0.53)))
        self.assertIn("$.rules[id=M1.j].pass", self.check(deck, report(**{"pass": False})))
        self.assertIn("$.rules[id=M2.j]: missing", self.check(projection([{"id": "M2.j"}]), report()))

    def test_failing_windows_against_actual_failing_windows(self):
        deck = projection([{"id": "AFil.g2", "failing_windows": [{"origin": [200, 400], "value": 0.1004},
                                                                 {"origin": [0, 0], "value": 0.2}]}])
        self.assertIsNone(self.check(deck, report()))
        one = projection([{"id": "AFil.g2", "failing_windows": [{"origin": [0, 0], "value": 0.2}]}])
        self.assertIn("1 failing windows expected, got 2", self.check(one, report()))
        moved = projection([{"id": "AFil.g2", "failing_windows": [{"origin": [0, 0], "value": 0.2},
                                                                  {"origin": [200, 800], "value": 0.1}]}])
        self.assertIn("[origin=200,800]: missing", self.check(moved, report()))
        off = projection([{"id": "AFil.g2", "failing_windows": [{"origin": [0, 0], "value": 0.21},
                                                                {"origin": [200, 400], "value": 0.1}]}])
        self.assertIn("[origin=0,0].value: expected 0.21, got 0.2 (tolerance 0.001)", self.check(off, report()))

    def test_projection_against_a_fresh_projection(self):
        """capture.py --verify compares a committed deck projection with a fresh one (both failing_windows)."""
        deck = projection([{"id": "AFil.g2", "failing_windows": [{"origin": [0, 0], "value": 0.2}]}])
        self.assertIsNone(self.check(deck, deck))
        moved = deck.replace(b"[0, 0]", b"[0, 400]")
        self.assertIn("[origin=0,0]: missing", self.check(deck, moved))

    def test_reference_block_and_extra_actual_keys_not_compared(self):
        deck = projection([{"id": "M1.j", "pass": True}], pdk="ihp-sg13g2")
        self.assertIsNone(self.check(deck, report()))
        self.assertIn("$.pdk", self.check(projection([{"id": "M1.j"}], pdk="sky130A"), report()))

    def test_malformed_names(self):
        self.assertNotIn("density-json:tol=x", COMPARATORS)
        self.assertNotIn("density-json:tol=-1", PAIRWISE)
        self.assertNotIn("density-json:abs=0.1", PAIRWISE)
        self.assertIn(self.NAME, PAIRWISE)


class SelfTestChainTest(unittest.TestCase):
    """--self-test runs every comparator family's pairs once, each with its own summary line.

    Regression: the density wrapper and the sign-off wrapper both saved the previous self_test in the module global
    ``_plot_self_test``; the second assignment made the density wrapper call itself (RecursionError).
    """

    def test_each_summary_line_once(self):
        from compare import __main__ as compare_main

        out = io.StringIO()
        self.assertEqual(compare_main.self_test(out), 0, out.getvalue())
        text = out.getvalue()
        for summary in ("density self-test: 8/8 passed", "signoff self-test:"):
            self.assertEqual(text.count(summary), 1, text)
        self.assertEqual(text.count("\nself-test:") + text.startswith("self-test:"), 1, text)


if __name__ == "__main__":
    unittest.main()
