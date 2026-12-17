# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Unit tests of bench/signoff/signoff_bench.py (m13-tapeout-signoff task 17.1): the generated GDS and
.lyrdb inputs and the D14 gate evaluation. Run: python3 -m unittest discover -s bench/signoff/tests."""
from __future__ import annotations

import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import signoff_bench as sb  # noqa: E402


def records(data: bytes):
    at = 0
    while at < len(data):
        size, rtype, _ = struct.unpack(">HBB", data[at:at + 4])
        yield rtype, data[at + 4:at + size]
        at += size


class GeneratedInputs(unittest.TestCase):
    def test_structure_gds_is_well_framed_with_the_counted_cells(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "s.gds"
            counts = sb.write_structure_gds(path, 1 << 20)
            kinds = [rtype for rtype, _ in records(path.read_bytes())]
        self.assertEqual(kinds[0], 0x00)
        self.assertEqual(kinds[-1], 0x04)
        self.assertEqual(kinds.count(0x05), counts["structures"])  # BGNSTR
        self.assertEqual(kinds.count(0x0A), counts["references"])  # SREF
        self.assertEqual(kinds.count(0x08), counts["shapes"])      # BOUNDARY

    def test_lyrdb_has_the_requested_markers(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "r.lyrdb"
            sb.write_lyrdb(path, 12345)
            text = path.read_text()
        self.assertEqual(text.count("<item>"), 12345)
        self.assertIn("<top-cell>bench_top</top-cell>", text)


class Gates(unittest.TestCase):
    def setUp(self) -> None:
        self.gates = json.loads((Path(sb.HERE) / "gates.json").read_text())

    def result(self, machine: str, **structure) -> dict:
        ok = {"status": "ok"}
        return {"machine": machine, "workloads": {
            "structure": {**ok, "mb_per_s": 150.0, "rss_ratio": 0.5, **structure},
            "lyrdb": {**ok, "seconds": 5.0, "peak_rss": 1 << 29},
            "report": {**ok, "seconds": 1.0},
            "run": {**ok, "within_budget": 1}}}

    def test_runner_rows_gate_on_the_runner_only(self) -> None:
        rows, ok = sb.gate(self.result("runner"), self.gates)
        self.assertTrue(ok)
        verdicts = {r["workload"]: (r["verdict"], r["gating"]) for r in rows}
        self.assertEqual(verdicts["structure-runner"], ("pass", True))
        self.assertEqual(verdicts["structure-m3pro"], ("miss", False))  # 150 < 200, information here
        self.assertEqual(verdicts["drc-callgrind"], ("pending", False))

    def test_a_missed_or_failed_workload_fails_the_gate(self) -> None:
        _, ok = sb.gate(self.result("runner", rss_ratio=2.0), self.gates)
        self.assertFalse(ok)
        broken = self.result("runner")
        broken["workloads"]["lyrdb"] = {"status": "failed", "error": "boom"}
        rows, ok = sb.gate(broken, self.gates)
        self.assertFalse(ok)
        self.assertIn(("lyrdb", "failed"), [(r["workload"], r["verdict"]) for r in rows])

    def test_summary_marks_information_rows(self) -> None:
        rows, _ = sb.gate(self.result("runner"), self.gates)
        text = sb.summary(rows, "runner")
        self.assertIn("| structure-m3pro |", text)
        self.assertIn("miss (information)", text)


if __name__ == "__main__":
    unittest.main()
