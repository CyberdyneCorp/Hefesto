# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The reliability CSV comparator rel-csv (m10-reliability design D15, task 12.2): exact on one platform, 1e-9
relative across platforms (of the largest drop for drop columns), statuses equal except at a threshold.

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import io
import unittest

from compare import COMPARATORS, PAIRWISE, compare_bytes
from compare import rel_csv

NODES = rel_csv.NODES + "\n"
DEVICES = rel_csv.DEVICES + "\n"
ITEMS = rel_csv.EM_ITEMS + "\n"
GEOMETRY = rel_csv.GEOMETRY + "\n"
ROW17 = "VDD,R17,cut,via1,1.0000,2.0000,1.5000,2.2000,,2,uni,avg,5.000000e-01,4.000000e-01,1.2500,fail,JMAXVIA1,1.050000e+02,cosim"


def nodes(*rows: str) -> bytes:
    return (NODES + "".join(r + "\n" for r in rows)).encode()


def items(*rows: str) -> bytes:
    return (ITEMS + "".join(r + "\n" for r in rows)).encode()


def item(ratio: str, status: str, metric: str = "avg") -> str:
    return ROW17.replace("1.2500,fail", f"{ratio},{status}").replace(",avg,", f",{metric},")


def same(expected: bytes, actual: bytes, comparator: str = "rel-csv") -> bool:
    return compare_bytes(expected, actual, comparator).equal


class Registration(unittest.TestCase):
    def test_names_are_registered(self):
        for name in ("rel-csv", "rel-csv:exact", "rel-csv:warn=0.7"):
            self.assertIn(name, COMPARATORS)
            self.assertIn(name, PAIRWISE)

    def test_malformed_names_are_not(self):
        for name in ("rel-csv:warn=0", "rel-csv:warn=1.5", "rel-csv:warn=x", "rel-csv:other"):
            self.assertNotIn(name, PAIRWISE)

    def test_self_test_passes(self):
        out = io.StringIO()
        self.assertEqual(rel_csv.self_test(out), 0, out.getvalue())


class Exact(unittest.TestCase):
    def test_identical(self):
        data = nodes("VDD,n2,1.0000,2.0000,metal1,3.000000e-02,")
        self.assertTrue(same(data, data, "rel-csv:exact"))

    def test_any_byte_differs(self):
        a = nodes("VDD,n2,1.0000,2.0000,metal1,3.000000e-02,")
        b = nodes("VDD,n2,1.0000,2.0000,metal1,3.000001e-02,")
        result = compare_bytes(a, b, "rel-csv:exact")
        self.assertFalse(result.equal)
        self.assertIn("line 2", result.detail)

    def test_row_order_matters(self):
        a = nodes("VDD,n2,0,0,metal1,3.000000e-02,", "VDD,n1,0,0,metal1,2.000000e-02,")
        b = nodes("VDD,n1,0,0,metal1,2.000000e-02,", "VDD,n2,0,0,metal1,3.000000e-02,")
        self.assertFalse(same(a, b, "rel-csv:exact"))


class DropColumns(unittest.TestCase):
    def test_relative_to_the_largest_drop(self):
        # 1e-9 of the largest drop (0.1 V) is 1e-10 V: a 5e-11 V change of a 1e-6 V drop (5e-5 relative to that
        # drop) matches; a 2e-10 V change does not.
        a = nodes("VDD,n9,0,0,metal1,1.000000e-01,", "VDD,n1,0,0,metal1,1.000000e-06,")
        b = nodes("VDD,n9,0,0,metal1,1.000000e-01,", "VDD,n1,0,0,metal1,1.000050e-06,")
        self.assertTrue(same(a, b))
        c = nodes("VDD,n9,0,0,metal1,1.000000e-01,", "VDD,n1,0,0,metal1,1.000200e-06,")
        self.assertFalse(same(a, c))

    def test_other_numbers_relative_to_themselves(self):
        a = nodes("VDD,n1,0,0,metal1,1.000000e-01,1.000000e-09")
        self.assertFalse(same(a, nodes("VDD,n1,0,0,metal1,1.000000e-01,1.000050e-09")))
        self.assertTrue(same(a, nodes("VDD,n1,0,0,metal1,1.000000e-01,1.000001e-09")))

    def test_last_digit_rounding(self):
        a = nodes("VDD,n2,0,0,metal1,1.234567e-02,")
        self.assertTrue(same(a, nodes("VDD,n2,0,0,metal1,1.234568e-02,")))
        self.assertFalse(same(a, nodes("VDD,n2,0,0,metal1,1.234600e-02,")))

    def test_rows_reordered_by_close_drops(self):
        a = nodes("VDD,n2,0,0,metal1,3.000001e-02,", "VDD,n1,0,0,metal1,3.000000e-02,")
        b = nodes("VDD,n1,0,0,metal1,3.000001e-02,", "VDD,n2,0,0,metal1,3.000000e-02,")
        self.assertTrue(same(a, b))

    def test_missing_and_repeated_rows(self):
        a = nodes("VDD,n2,0,0,metal1,3.000000e-02,", "VDD,n1,0,0,metal1,2.000000e-02,")
        result = compare_bytes(a, nodes("VDD,n2,0,0,metal1,3.000000e-02,"), "rel-csv")
        self.assertIn("row VDD,n1 missing", result.detail)
        doubled = nodes("VDD,n2,0,0,metal1,3.000000e-02,", "VDD,n2,0,0,metal1,3.000000e-02,")
        self.assertIn("repeated", compare_bytes(a, doubled, "rel-csv").detail)

    def test_text_cells_and_empty_cells(self):
        a = nodes("VDD,n2,0,0,metal1,3.000000e-02,")
        self.assertFalse(same(a, nodes("VDD,n2,0,0,metal2,3.000000e-02,")))
        self.assertFalse(same(a, nodes("VDD,n2,0,0,metal1,3.000000e-02,1.000000e-09")))


class Statuses(unittest.TestCase):
    def test_status_must_match_away_from_thresholds(self):
        self.assertFalse(same(items(item("1.2500", "fail")), items(item("1.2500", "warn"))))

    def test_status_may_differ_at_one(self):
        self.assertTrue(same(items(item("1.0000", "fail")), items(item("1.0000", "warn"))))

    def test_status_may_differ_at_the_warning_ratio(self):
        a, b = items(item("0.8000", "warn")), items(item("0.8000", "pass"))
        self.assertTrue(same(a, b))
        self.assertFalse(same(a, b, "rel-csv:warn=0.7"))
        self.assertTrue(same(items(item("0.7000", "warn")), items(item("0.7000", "pass")), "rel-csv:warn=0.7"))

    def test_unchecked_never_excused(self):
        self.assertFalse(same(items(item("1.0000", "fail")), items(item("1.0000", "unchecked"))))

    def test_ratio_within_rounding(self):
        self.assertTrue(same(items(item("0.9333", "warn")), items(item("0.9334", "warn"))))
        self.assertFalse(same(items(item("0.9333", "warn")), items(item("0.9340", "warn"))))

    def test_violation_at_the_budget(self):
        a = (DEVICES + "VDD,X1,n2,9.000000e-02,9.000000e-02,no\n").encode()
        b = (DEVICES + "VDD,X1,n2,9.000000e-02,9.000000e-02,yes\n").encode()
        self.assertTrue(same(a, b))
        c = (DEVICES + "VDD,X1,n2,1.200000e-01,9.000000e-02,yes\n").encode()
        d = (DEVICES + "VDD,X1,n2,1.200000e-01,9.000000e-02,no\n").encode()
        self.assertFalse(same(c, d))


class Files(unittest.TestCase):
    def test_geometry(self):
        a = (GEOMETRY + "VDD,R0,wire,metal1,0.0000,0.0000,4.0000,1.0000,VDD.n0,VDD.n1\n").encode()
        self.assertTrue(same(a, a.replace(b"4.0000", b"4.0001")))  # last-digit rounding of %.4f
        self.assertFalse(same(a, a.replace(b"4.0000", b"4.0100")))
        self.assertFalse(same(a, a.replace(b"VDD.n1", b"VDD.n2")))

    def test_headers(self):
        result = compare_bytes(nodes(), items(), "rel-csv")
        self.assertIn("header", result.detail)
        result = compare_bytes(b"a,b\n1,2\n", b"a,b\n1,3\n", "rel-csv")
        self.assertIn("not a reliability run file", result.detail)

    def test_row_with_missing_cells(self):
        result = compare_bytes(nodes("VDD,n2,0,0,metal1,3.000000e-02,"), nodes("VDD,n2,0,0"), "rel-csv")
        self.assertIn("cells", result.detail)


if __name__ == "__main__":
    unittest.main()
