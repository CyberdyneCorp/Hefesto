# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The ring-closed checker (compare/ring_closed.py) on hand-made rings: closed, gap, overlap
(openspec/changes/m13-tapeout-sealring task 2.3, design D14; TAPEOUT-SEAL-10, Q-TAPEOUT-33).

cap:tapeout-seal-ring req:IHP seal ring assembly
"""
from __future__ import annotations

import io
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(GOLDEN / "authoring"))
sys.path.insert(0, str(GOLDEN))

from gdsgen import boundary, library, rect, sref, structure  # noqa: E402

from compare import COMPARATORS, compare_bytes  # noqa: E402
from compare import ring_closed  # noqa: E402

M1 = 8  # a metal layer (IHP Metal1 is 8/0)


def frame(x1: int, y1: int, x2: int, y2: int, band: int, layer: int = M1) -> list[bytes]:
    """A closed square ring of four abutting bars, ``band`` wide, outer box (x1, y1)-(x2, y2)."""
    return [rect(layer, 0, x1, y1, x2, y1 + band), rect(layer, 0, x1, y2 - band, x2, y2),
            rect(layer, 0, x1, y1 + band, x1 + band, y2 - band), rect(layer, 0, x2 - band, y1 + band, x2, y2 - band)]


def stream(elements: list[bytes], *more: bytes) -> bytes:
    return library("lib", [structure("ring", elements), *more])


def verdict(data: bytes) -> str:
    return ring_closed.report(data)


class RingClosedTest(unittest.TestCase):
    def test_closed_ring(self):
        self.assertEqual(verdict(stream(frame(0, 0, 100, 100, 10))),
                         "layer 8/0 closed outer 0 0 100 100 inner 10 10 90 90\n")

    def test_gap_in_one_side_is_open(self):
        bars = frame(0, 0, 100, 100, 10)
        bars[2] = rect(M1, 0, 0, 10, 10, 60)  # the left bar stops 30 short of the top bar
        self.assertEqual(verdict(stream(bars)), "layer 8/0 open bbox 0 0 100 100\n")

    def test_gap_in_two_sides_gives_two_components(self):
        # Q-TAPEOUT-33: the north corners placed one separation too high leave both vertical sides short.
        bars = frame(0, 0, 100, 100, 10)
        bars[2] = rect(M1, 0, 0, 10, 10, 80)
        bars[3] = rect(M1, 0, 90, 10, 100, 80)
        self.assertEqual(verdict(stream(bars)), "layer 8/0 components 2 gap 10 bbox 0 0 100 100\n")

    def test_overlapping_pieces_are_reported(self):
        bars = frame(0, 0, 100, 100, 10)
        bars[2] = rect(M1, 0, 0, 0, 10, 100)  # the left bar runs over both corners
        self.assertEqual(verdict(stream(bars)),
                         "layer 8/0 closed outer 0 0 100 100 inner 10 10 90 90\nlayer 8/0 overlap 200\n")

    def test_corner_touch_is_not_continuous(self):
        # The top and right bars meet only at the point (90, 90): no shared edge, so the inside leaks out
        # through that corner and the ring is open, not closed.
        bars = [rect(M1, 0, 0, 0, 100, 10), rect(M1, 0, 0, 10, 10, 100), rect(M1, 0, 10, 90, 90, 100),
                rect(M1, 0, 90, 10, 100, 90)]
        self.assertEqual(verdict(stream(bars)), "layer 8/0 open bbox 0 0 100 100\n")
        # Two squares touching at a corner are two components 0 apart.
        squares = [rect(M1, 0, 0, 0, 10, 10), rect(M1, 0, 10, 10, 20, 20)]
        self.assertEqual(verdict(stream(squares)), "layer 8/0 components 2 gap 0 bbox 0 0 20 20\n")

    def test_figure_eight_is_self_intersecting(self):
        bars = frame(0, 0, 100, 100, 10) + [rect(M1, 0, 45, 10, 55, 90)]
        self.assertEqual(verdict(stream(bars)), "layer 8/0 self-intersecting holes 2 bbox 0 0 100 100\n")

    def test_ring_assembled_from_placed_cells(self):
        # Four bars in their own cells, placed abutting: the flattened ring is closed.
        cells = [structure("h", [rect(M1, 0, 0, 0, 100, 10)]), structure("v", [rect(M1, 0, 0, 0, 10, 80)])]
        top = [sref("h", (0, 0)), sref("h", (0, 90)), sref("v", (0, 10)), sref("v", (90, 10))]
        data = library("lib", [structure("top", top), *cells])
        self.assertEqual(verdict(data), "layer 8/0 closed outer 0 0 100 100 inner 10 10 90 90\n")

    def test_layers_are_reported_separately_and_can_be_selected(self):
        data = stream(frame(0, 0, 100, 100, 10) + frame(0, 0, 100, 100, 10, layer=10)[:3])
        self.assertEqual(verdict(data), "layer 8/0 closed outer 0 0 100 100 inner 10 10 90 90\n"
                                        "layer 10/0 open bbox 0 0 100 100\n")
        self.assertEqual(ring_closed.report(data, {(10, 0)}), "layer 10/0 open bbox 0 0 100 100\n")

    def test_non_manhattan_polygons_are_counted(self):
        chamfer = boundary(M1, 0, [(0, 0), (10, 0), (0, 10)])
        data = stream(frame(20, 20, 120, 120, 10) + [chamfer])
        self.assertIn("layer 8/0 non-manhattan 1\n", verdict(data))

    def test_grid_is_capped(self):
        # 2100 teeth (4200 distinct x edges) and 1000 stacked bars (2000 y edges): a grid of 8.4 million
        # cells, over the cap, is refused before any cell is filled.
        teeth = [(4 * i, 0, 4 * i + 2, 10) for i in range(2100)]
        bars = [(0, 20 + 4 * j, 10, 22 + 4 * j) for j in range(1000)]
        self.assertEqual(ring_closed.classify(teeth + bars), "too-large grid 4202 x 2004 cells")

    def test_many_components_report_the_smallest_gap(self):
        # 400 squares 3 apart: classified from the filled cells and merged rectangles, not the whole grid.
        squares = [(5 * i, 0, 5 * i + 2, 2) for i in range(400)]
        self.assertEqual(ring_closed.classify(squares), "components 400 gap 3 bbox 0 0 1997 2")

    def test_undecodable_stream_is_an_error_line(self):
        self.assertTrue(verdict(b"not a stream").startswith("error "))

    def test_registered_comparator_and_parametrized_form(self):
        closed = stream(frame(0, 0, 100, 100, 10))
        gap = stream(frame(0, 0, 100, 100, 10)[:3])
        self.assertIn("ring-closed", COMPARATORS)
        self.assertIn("ring-closed:8/0,10/0", COMPARATORS)
        self.assertTrue(compare_bytes(closed, closed, "ring-closed").equal)
        result = compare_bytes(closed, gap, "ring-closed")
        self.assertFalse(result.equal)
        self.assertIn("open bbox", result.detail)
        # Restricted to a layer neither stream has, the two compare equal (empty reports).
        self.assertTrue(compare_bytes(closed, gap, "ring-closed:30/0").equal)

    def test_command_line_prints_the_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "ring.gds"
            path.write_bytes(stream(frame(0, 0, 100, 100, 10)))
            out = io.StringIO()
            with redirect_stdout(out):
                self.assertEqual(ring_closed.main([str(path), "8/0"]), 0)
        self.assertEqual(out.getvalue(), "layer 8/0 closed outer 0 0 100 100 inner 10 10 90 90\n")


if __name__ == "__main__":
    unittest.main()
