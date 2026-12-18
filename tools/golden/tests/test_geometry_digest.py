# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The compact oracle ``stream-geometry-digest`` (compare/geometry_digest.py) and the capture's stored form
(capture.py ``stored_outputs``), Q-TAPEOUT-300 (openspec/changes/m13-tapeout-sealring round 3; TAPEOUT-SEAL-08,
-16): a stream compares equal with its own digest, a fragmented copy of the same geometry too, and a stream
that differs on one layer names that layer.

cap:tapeout-seal-ring req:Native gf180mcu seal ring
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(GOLDEN / "authoring"))
sys.path.insert(0, str(GOLDEN))

from gdsgen import boundary, library, rect, structure  # noqa: E402

import capture  # noqa: E402
from compare import COMPARATORS, STORED_CANONICAL, compare_bytes  # noqa: E402
from compare import geometry_digest  # noqa: E402
from goldenlib.case import Output  # noqa: E402

NAME = geometry_digest.NAME


def ring(*extra: bytes) -> bytes:
    shapes = [rect(34, 0, 0, 0, 100, 10), rect(34, 0, 0, 90, 100, 100),
              boundary(167, 5, [(9, 0), (0, 9), (0, 100), (100, 100), (100, 0)]), *extra]
    return library("lib", [structure("sealring", shapes)])


class GeometryDigestTest(unittest.TestCase):
    def test_registered_and_stored(self):
        self.assertIn(NAME, COMPARATORS)
        self.assertIn(NAME, STORED_CANONICAL)

    def test_digest_lines(self):
        text = geometry_digest.canonicalize(ring()).decode()
        lines = text.splitlines()
        self.assertEqual(lines[0], "stream-geometry-digest 1")
        self.assertTrue(lines[1].startswith("units "))
        self.assertRegex(lines[2], r"^layer 34/0 rects 2 polygons 0 circles 0 area2 4000 sha256 [0-9a-f]{64}$")
        # 100 x 100 less the 9 x 9 / 2 chamfer: 2 x (10000 - 40.5) = 19919.
        self.assertRegex(lines[3], r"^layer 167/5 rects 0 polygons 1 circles 0 area2 19919 sha256 [0-9a-f]{64}$")
        self.assertRegex(lines[-1], r"^all sha256 [0-9a-f]{64}$")

    def test_digest_is_its_own_canonical_form(self):
        digest = geometry_digest.canonicalize(ring())
        self.assertEqual(geometry_digest.canonicalize(digest), digest)
        self.assertTrue(compare_bytes(digest, ring(), NAME).equal)

    def test_fragmentation_and_order_do_not_matter(self):
        halves = library("lib", [structure("other", [
            boundary(167, 5, [(9, 0), (0, 9), (0, 100), (100, 100), (100, 0)]),
            rect(34, 0, 50, 0, 100, 10), rect(34, 0, 0, 0, 50, 10), rect(34, 0, 0, 90, 100, 100)])])
        self.assertTrue(compare_bytes(geometry_digest.canonicalize(ring()), halves, NAME).equal)

    def test_one_layer_differs(self):
        result = compare_bytes(geometry_digest.canonicalize(ring()), ring(rect(34, 0, 0, 10, 10, 20)), NAME)
        self.assertFalse(result.equal)
        self.assertIn("layer 34/0", result.detail)

    def test_capture_stores_the_digest(self):
        case = type("C", (), {"outputs": (Output("ring.gds", "ring.gds", NAME), Output("log.txt", "log.txt", "bytes"))})
        stored = capture.stored_outputs(case, {"ring.gds": ring(), "log.txt": b"raw"})
        self.assertTrue(stored["ring.gds"].startswith(geometry_digest.HEADER))
        self.assertEqual(stored["log.txt"], b"raw")


if __name__ == "__main__":
    unittest.main()
