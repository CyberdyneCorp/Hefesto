# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""bench/sealring/sealring_bench.py (m13-tapeout-sealring design D16, task 14.1): the workload scripts and the
gate verdicts, without running hefesto-cli."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import sealring_bench as bench  # noqa: E402


class SealringBenchTest(unittest.TestCase):
    def test_the_d16_workloads(self):
        names = [w.name for w in bench.WORKLOADS]
        self.assertEqual(names[:4], ["sky130-caravel", "ihp-2mm", "gf180-1x1", "wrap-10mm"])
        self.assertEqual([w.gate_ms for w in bench.WORKLOADS[:4]], [250, 100, 250, 500])
        self.assertTrue(all(w.memory for w in bench.WORKLOADS[4:]))
        self.assertEqual({w.variant for w in bench.WORKLOADS[4:]}, {"sky130A", "ihp-sg13g2", "gf180mcuD"})

    def test_scripts_time_only_the_command(self):
        workload = bench.WORKLOADS[2]
        op = bench.script(workload)
        self.assertIn('puts "sealring-us [lindex [time {sealring generate gf180mcuD 3932 5122 -outer', op)
        self.assertTrue(op.endswith("quit -noprompt\n"))
        self.assertNotIn("sealring generate", bench.script(workload, base=True))

    def test_the_wrap_top_is_ten_millimetres_with_about_100k_elements(self):
        setup = " ".join(bench.wrap_setup())
        self.assertIn("array 317 316", setup)
        self.assertGreaterEqual(317 * 316, 100_000)
        self.assertIn("10000um 10000um", setup)

    def test_verdicts(self):
        fast = {"workload": "ihp-2mm", "us": 80_000, "gate_ms": 100}
        slow = {"workload": "ihp-2mm", "us": 180_000, "gate_ms": 100}
        self.assertTrue(bench.verdict(fast, False)[0])
        self.assertFalse(bench.verdict(slow, False)[0])
        self.assertTrue(bench.verdict(slow, True)[0])
        self.assertTrue(bench.verdict(slow, True)[1].startswith("INFO"))
        heavy = {"workload": "cap-gf180mcuD", "above_base_bytes": 200 << 20, "gate_bytes": bench.MEMORY_GATE}
        self.assertFalse(bench.verdict(heavy, True)[0])

    def test_pdk_paths(self):
        rc = bench.magic_dir(Path("/p"), "ihp-sg13g2") / "ihp-sg13g2.magicrc"
        self.assertEqual(rc.as_posix(), "/p/ciel/ihp-sg13/versions/5e6d592e4002946a4616f798c357f0f3c06cf3b6/"
                                        "ihp-sg13g2/libs.tech/magic/ihp-sg13g2.magicrc")


if __name__ == "__main__":
    unittest.main()
