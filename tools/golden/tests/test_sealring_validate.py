# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""tools/golden/sealring_validate.py (m13-tapeout-sealring task 2.7, design D12): the reference ring against
itself passes trivially; a ring reporting a rule the reference does not fails; rules both report pass with any
count; .lyrdb and rules_<pdk>.txt inputs read the same."""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import sealring_validate as sv  # noqa: E402

LYRDB = """<?xml version="1.0" encoding="utf-8"?>
<report-database>
 <categories/>
 <items>
{items}
 </items>
</report-database>
"""


def lyrdb(*rules: str) -> str:
    items = "\n".join(f"  <item><category>'{rule}'</category><cell>top</cell></item>" for rule in rules)
    return LYRDB.format(items=items)


class SealringValidateTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name)

    def tearDown(self):
        self.dir.cleanup()

    def write(self, name: str, text: str) -> Path:
        path = self.root / name
        path.write_text(text, encoding="utf-8")
        return path

    def test_the_reference_ring_alone_passes(self):
        ref = self.write("ref.lyrdb", lyrdb("M1.b", "M1.b", "Seal.a"))
        self.assertEqual(sv.main(["--pdk", "ihp-sg13g2", "--reference", str(ref), "--hefesto", str(ref)]), 0)

    def test_a_broken_ring_fails(self):
        ref = self.write("ref.lyrdb", lyrdb("Seal.a"))
        broken = self.write("hef.lyrdb", lyrdb("Seal.a", "M2.a", "M2.a"))
        passed, line = sv.validate("ihp-sg13g2", ref, broken)
        self.assertFalse(passed)
        self.assertEqual(line, "FAIL ihp-sg13g2: rules only Hefesto's ring reports: M2.a")
        self.assertEqual(sv.main(["--pdk", "ihp-sg13g2", "--reference", str(ref), "--hefesto", str(broken)]), 1)

    def test_shared_rules_pass_with_any_count(self):
        self.assertEqual(sv.extra_rules({"Seal.a": 1}, {"Seal.a": 40}), [])
        self.assertEqual(sv.extra_rules({}, {"X": 0}), [])

    def test_rules_lists_read_like_reports(self):
        rules = self.write("rules_gf180mcuD.txt", "GR.1 3\nM5.2a 1\n")
        self.assertEqual(sv.read_rules(rules), {"GR.1": 3, "M5.2a": 1})
        report = self.write("gf.lyrdb", lyrdb("GR.1", "GR.1", "GR.1", "M5.2a"))
        self.assertEqual(sv.read_rules(report), sv.read_rules(rules))

    def test_unreadable_input_is_an_error(self):
        bad = self.write("rules_bad.txt", "no count here\n")
        ok = self.write("ok.txt", "A 1\n")
        self.assertEqual(sv.main(["--pdk", "x", "--reference", str(bad), "--hefesto", str(ok)]), 2)


if __name__ == "__main__":
    unittest.main()
