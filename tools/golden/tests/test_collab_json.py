# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The collab_json comparator of the COLLAB golden cases (openspec/changes/m10-diff-collab design D6, D12, task 10.2).

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from fractions import Fraction
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(GOLDEN))

from compare import collab_json  # noqa: E402


def mag(body: str, magscale: str = "") -> bytes:
    scale = f"magscale {magscale}\n" if magscale else ""
    return f"magic\ntech drctest\n{scale}timestamp 0\n{body}<< end >>\n".encode()


def report(paint: list[dict], scale=(1, 1), truncated=False, cells_extra=None) -> bytes:
    cell = {"name": "a", "status": "changed", "paint": paint, "instances": [], "labels": [], "properties": [],
            "elements": []}
    cell.update(cells_extra or {})
    doc = {"schema": 1, "scope": "cell", "scale": list(scale), "a": "a.mag", "b": "b.mag", "truncated": truncated,
           "cells": [cell]}
    return (json.dumps(doc, indent=2) + "\n").encode()


def paint(name: str, added: list, removed: list) -> dict:
    def area(shapes):
        total = sum(collab_json.shape_area((*s[:4], s[4] if len(s) == 5 else None)) for s in shapes)
        return int(total) if total.denominator == 1 else float(total)
    return {"type": name, "added": added, "removed": removed, "addedArea": area(added), "removedArea": area(removed)}


XOR_01_MAG = mag("<< metal1 >>\nrect 0 0 5 10\nrect 10 0 15 10\n")
XOR_01_REPORT = report([paint("metal1", [[10, 0, 15, 10]], [[0, 0, 5, 10]])])


class ExactModeTest(unittest.TestCase):
    def test_identical_bytes(self):
        self.assertIsNone(collab_json.compare_exact(XOR_01_REPORT, XOR_01_REPORT))

    def test_first_differing_line(self):
        other = XOR_01_REPORT.replace(b'"truncated": false', b'"truncated": true')
        difference = collab_json.compare_exact(XOR_01_REPORT, other)
        self.assertTrue(difference.startswith("line 10: expected b'  \"truncated\": false,'"), difference)

    def test_trailing_newline_and_spaces_matter(self):
        self.assertIn("got end of file", collab_json.compare_exact(b"{}\n", b"{}"))
        self.assertIn("expected end of file", collab_json.compare_exact(b"{}", b"{}\n"))
        self.assertIsNotNone(collab_json.compare_exact(b"{\n  \"a\": 1\n}\n", b"{\n  \"a\": 1 \n}\n"))

    def test_sidecar_key_order_is_a_difference(self):
        ours = b'{\n  "schema": 1,\n  "cell": "top",\n  "conflicts": []\n}\n'
        theirs = b'{\n  "cell": "top",\n  "schema": 1,\n  "conflicts": []\n}\n'
        self.assertEqual(collab_json.compare_exact(ours, theirs),
                         "line 2: expected b'  \"schema\": 1,', got b'  \"cell\": \"top\",'")

    def test_pairwise_names(self):
        self.assertIs(collab_json.pairwise("collab-json"), collab_json.compare_exact)
        self.assertIsNotNone(collab_json.pairwise("collab-xor-area"))
        self.assertIsNotNone(collab_json.pairwise("collab-xor-area:via1=metal1+metal2,via2=metal2+metal3"))
        for bad in ("collab-xor-area:", "collab-xor-area:via1", "collab-xor-area:via1=", "collab-json:x",
                    "collab-xor-area:v=a,v=b"):
            with self.subTest(name=bad):
                self.assertIsNone(collab_json.pairwise(bad))


class UnionAreaTest(unittest.TestCase):
    def area(self, *shapes, unit=Fraction(1)):
        return collab_json.union_area([(*s[:4], s[4] if len(s) == 5 else None) for s in shapes], unit)

    def test_rectangles(self):
        self.assertEqual(self.area((0, 0, 10, 10)), 100)
        self.assertEqual(self.area((0, 0, 10, 10), (5, 0, 15, 10)), 150)
        self.assertEqual(self.area((0, 0, 10, 10), (10, 0, 20, 10)), 200)
        self.assertEqual(self.area((0, 0, 10, 10), (2, 2, 4, 4)), 100)
        self.assertEqual(self.area((0, 0, 0, 10)), 0)

    def test_triangles(self):
        for corner in collab_json.CORNERS:
            with self.subTest(corner=corner):
                self.assertEqual(self.area((0, 0, 10, 4, corner)), 20)
                self.assertEqual(self.area((0, 0, 10, 4, corner), (0, 0, 10, 4)), 40)
        self.assertEqual(self.area((0, 0, 10, 10, "nw"), (0, 0, 10, 10, "se")), 100)
        # nw is y >= x, ne is y >= 10 - x: they cross at (5, 5); the union leaves out the bottom quarter.
        self.assertEqual(self.area((0, 0, 10, 10, "nw"), (0, 0, 10, 10, "ne")), 75)
        self.assertEqual(self.area((0, 0, 3, 3, "sw"), (0, 0, 3, 3, "ne")), 9)

    def test_unit_scales_area(self):
        self.assertEqual(self.area((0, 0, 3, 3, "nw"), unit=Fraction(1, 2)), Fraction(9, 8))

    def test_corner_decoding_follows_the_reader(self):
        self.assertEqual([collab_json.decode_corner(t) for t in ("nw", "sw", "se", "ne", "SE", "")],
                         ["nw", "sw", "se", "ne", "nw", "nw"])


class AreaModeTest(unittest.TestCase):
    def test_paint_xor_on_one_type(self):
        self.assertIsNone(collab_json.compare_area(XOR_01_MAG, XOR_01_REPORT))
        self.assertIsNone(collab_json.pairwise("collab-xor-area")(XOR_01_MAG, XOR_01_REPORT))

    def test_missing_change_names_the_type(self):
        partial = report([paint("metal1", [[10, 0, 15, 10]], [])])
        self.assertEqual(collab_json.compare_area(XOR_01_MAG, partial),
                         "metal1: Magic xor 100 lambda^2, Hefesto added+removed 50 lambda^2")

    def test_type_only_on_one_side(self):
        extra = mag("<< metal1 >>\nrect 0 0 5 10\nrect 10 0 15 10\n<< metal2 >>\nrect 0 0 1 1\n")
        self.assertEqual(collab_json.compare_area(extra, XOR_01_REPORT),
                         "metal2: Magic xor 1 lambda^2, Hefesto added+removed 0 lambda^2")

    def test_scales_compare_in_lambda(self):
        halves = report([paint("metal1", [[20, 0, 30, 20]], [[0, 0, 10, 20]])], scale=(1, 2))
        self.assertIsNone(collab_json.compare_area(XOR_01_MAG, halves))
        magic_halves = mag("<< metal1 >>\nrect 0 0 10 20\nrect 20 0 30 20\n", magscale="1 2")
        self.assertIsNone(collab_json.compare_area(magic_halves, XOR_01_REPORT))
        wider = report([paint("metal1", [[20, 0, 32, 20]], [[0, 0, 10, 20]])], scale=(1, 2))
        self.assertEqual(collab_json.compare_area(magic_halves, wider),
                         "metal1: Magic xor 100 lambda^2, Hefesto added+removed 110 lambda^2")

    def test_triangle_corner_change(self):
        # COLLAB-XOR-04: tri nw versus ne on (0,0)-(10,10); the XOR is the left and right quarters.
        rep = report([paint("metal1", [[5, 0, 10, 5, "ne"], [5, 5, 10, 10, "se"]],
                            [[0, 0, 5, 5, "nw"], [0, 5, 5, 10, "sw"]])])
        magic = mag("<< metal1 >>\ntri 0 5 5 10 sw\ntri 5 5 10 10 se\ntri 0 0 5 5 nw\ntri 5 0 10 5 ne\n")
        self.assertIsNone(collab_json.compare_area(magic, rep))
        self.assertEqual(collab_json.compare_area(mag("<< metal1 >>\nrect 0 0 10 10\n"), rep),
                         "metal1: Magic xor 100 lambda^2, Hefesto added+removed 50 lambda^2")

    def test_contact_residues(self):
        # COLLAB-XOR-02: Magic's xor leaves the residues where a via was removed; Hefesto reports via1.
        rep = report([paint("via1", [], [[115, 15, 145, 45]])], scale=(1, 2))
        magic = mag("<< metal1 >>\nrect 115 15 145 45\n<< metal2 >>\nrect 115 15 145 45\n", magscale="1 2")
        self.assertEqual(collab_json.compare_area(magic, rep),
                         "metal1: Magic xor 225 lambda^2, Hefesto added+removed 0 lambda^2")
        residues = collab_json.parse_residues(["via1=metal1+metal2"])
        self.assertIsNone(collab_json.compare_area(magic, rep, residues))
        # Magic-written inputs (metal1 and metal2 written around the via): the overlap counts once.
        both = report([paint("metal1", [[115, 15, 145, 45]], []), paint("metal2", [[115, 15, 145, 45]], []),
                       paint("via1", [], [[115, 15, 145, 45]])], scale=(1, 2))
        self.assertIsNone(collab_json.compare_area(magic, both, residues))
        self.assertIsNone(collab_json.pairwise("collab-xor-area:via1=metal1+metal2")(magic, both))

    def test_non_paint_sections_are_skipped(self):
        magic = mag("<< checkpaint >>\nrect 0 0 100 100\n<< metal1 >>\nrect 0 0 5 10\nrect 10 0 15 10\n"
                    "<< error_p >>\nrect 0 0 50 50\n<< labels >>\nrlabel metal1 0 0 5 10 0 rect 1 2 3 4\n"
                    "<< properties >>\nstring FIXED_BBOX 0 0 15 10\n")
        self.assertIsNone(collab_json.compare_area(magic, XOR_01_REPORT))

    def test_cell_selection(self):
        two = json.loads(XOR_01_REPORT)
        other = dict(two["cells"][0], name="b", paint=[paint("metal1", [[20, 0, 21, 1]], [])])
        two["cells"].append(other)
        data = (json.dumps(two, indent=2) + "\n").encode()
        self.assertIsNotNone(collab_json.compare_area(XOR_01_MAG, data))
        self.assertIsNone(collab_json.compare_area(XOR_01_MAG, data, cell="a"))


class ReportSchemaTest(unittest.TestCase):
    def check(self, data: bytes) -> str | None:
        return collab_json.compare_area(XOR_01_MAG, data)

    def test_top_level_key_order(self):
        doc = json.loads(XOR_01_REPORT)
        swapped = {k: doc[k] for k in ("scope", "schema", "scale", "a", "b", "truncated", "cells")}
        self.assertIn("do not start with", self.check(json.dumps(swapped).encode()))

    def test_schema_scale_truncated(self):
        self.assertIn("schema 2", self.check(XOR_01_REPORT.replace(b'"schema": 1', b'"schema": 2')))
        self.assertIn("report.scale", self.check(report([], scale=(0, 1))))
        self.assertIn("truncated", self.check(report([], truncated=True)))

    def test_cell_optional_keys(self):
        with_both = report([paint("metal1", [[10, 0, 15, 10]], [[0, 0, 5, 10]])],
                           cells_extra={"metadata": [], "regions": []})
        self.assertIsNone(self.check(with_both))
        doc = json.loads(with_both)
        cell = doc["cells"][0]
        doc["cells"][0] = {**{k: cell[k] for k in collab_json.CELL_KEYS}, "regions": [], "metadata": []}
        self.assertIn("misplaced", self.check(json.dumps(doc).encode()))

    def test_bad_shapes_and_areas(self):
        doc = json.loads(XOR_01_REPORT)
        doc["cells"][0]["paint"][0]["added"] = [[10, 0, 15, 10, "up"]]
        self.assertIn("corner 'up'", self.check(json.dumps(doc).encode()))
        doc["cells"][0]["paint"][0]["added"] = [[10, 0, 15]]
        self.assertIn("neither", self.check(json.dumps(doc).encode()))
        doc = json.loads(XOR_01_REPORT)
        doc["cells"][0]["paint"][0]["addedArea"] = 51
        self.assertIn("addedArea: 51 but the listed shapes cover 50", self.check(json.dumps(doc).encode()))
        doc["cells"][0]["paint"][0]["addedArea"] = 50.0
        self.assertIsNone(self.check(json.dumps(doc).encode()))
        self.assertIn("not JSON", self.check(b"not json"))

    def test_half_unit_triangle_area(self):
        rep = report([paint("metal1", [[0, 0, 5, 5, "nw"]], [])])
        self.assertEqual(json.loads(rep)["cells"][0]["paint"][0]["addedArea"], 12.5)
        self.assertIsNone(collab_json.compare_area(mag("<< metal1 >>\ntri 0 0 5 5 nw\n"), rep))


class CommandLineTest(unittest.TestCase):
    def run_main(self, *args: str) -> tuple[int, str]:
        out = io.StringIO()
        with redirect_stdout(out):
            code = collab_json.main(list(args))
        return code, out.getvalue()

    def test_exit_codes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "x.mag").write_bytes(XOR_01_MAG)
            (root / "r.json").write_bytes(XOR_01_REPORT)
            changed = json.loads(XOR_01_REPORT)
            changed["cells"][0]["paint"][0]["added"] = [[10, 0, 16, 10]]
            (root / "s.json").write_text(json.dumps(changed, indent=2) + "\n")
            self.assertEqual(self.run_main("exact", str(root / "r.json"), str(root / "r.json")), (0, "equal\n"))
            code, text = self.run_main("exact", str(root / "r.json"), str(root / "s.json"))
            self.assertEqual(code, 1)
            self.assertIn("different: line", text)
            code, text = self.run_main("area", str(root / "x.mag"), str(root / "r.json"))
            self.assertEqual((code, text), (0, "metal1: magic 100 hefesto 100 lambda^2\nequal\n"))
            self.assertEqual(self.run_main("area", str(root / "x.mag"), str(root / "s.json"))[0], 2)
            self.assertEqual(self.run_main("area", str(root / "x.mag"), str(root / "missing.json"))[0], 2)
            self.assertEqual(self.run_main("area", str(root / "x.mag"), str(root / "r.json"),
                                           "--residue", "via1")[0], 2)


if __name__ == "__main__":
    unittest.main()
