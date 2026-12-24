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

    def test_hefesto_runs_use_their_cases_technology(self):
        # Round 3 (sealring-validate mode): one hefesto-cli run per PDK, each with its own rc file.
        for pdk, rc in (("sky130A", "sky130A.magicrc"), ("ihp-sg13g2", "ihp-sg13g2.magicrc"),
                        ("gf180mcuD", "gf180mcuD.magicrc")):
            with self.subTest(pdk=pdk):
                argv = sv.hefesto_argv(Path("/cli"), pdk)
                self.assertEqual(argv[0], "/cli")
                self.assertTrue(argv[argv.index("-rcfile") + 1].endswith(rc))
                self.assertEqual(argv[-1], f"input/hefesto_{pdk}.tcl")

    def test_deck_commands_mirror_the_reference_run(self):
        reference = (sv.SEAL_14 / "input" / "reference.sh").read_text(encoding="utf-8")
        for pdk in sv.PDKS:
            with self.subTest(pdk=pdk):
                argv = sv.deck_command(pdk)
                self.assertEqual(argv[:4], ["klayout", "-b", "-r", sv.DECKS[pdk][0]])
                self.assertIn(f"-r {sv.DECKS[pdk][0]} ", reference)
                self.assertEqual(argv[-1], f"report={Path('.').resolve() / f'hefesto_{pdk}.lyrdb'}")
        self.assertIn(sv.SKY_DECK, reference)

    def test_deck_options_match_the_reference_run(self):
        # Run 50036247801: gf180mcu.drc in deep mode stops in KLayout 0.30.0 ("Heap lost"), so the deck runs
        # flat on both rings, with the same options.
        reference = (sv.SEAL_14 / "input" / "reference.sh").read_text(encoding="utf-8")
        for pdk in sv.PDKS:
            for option in sv.DECKS[pdk][1:]:
                if option.split("=")[0] not in ("input", "topcell", "top_cell"):
                    with self.subTest(pdk=pdk, option=option):
                        self.assertIn(f"-rd {option}", reference)
        self.assertIn("run_mode=flat", sv.DECKS["gf180mcuD"])
        self.assertNotIn("gf180mcu.drc -rd input=gf180.gds -rd topcell=chip_top -rd report=$PWD/gf180mcuD.lyrdb "
                         "-rd variant=D -rd run_mode=deep", reference)

    def test_each_rules_list_follows_its_deck(self):
        # A deck that stops must leave the rules lists of the decks before it.
        lines = (sv.SEAL_14 / "input" / "reference.sh").read_text(encoding="utf-8").splitlines()
        decks = [n for n, line in enumerate(lines) if line.startswith("klayout -b -r") and ".drc " in line]
        self.assertEqual(len(decks), 3)
        for n in decks:
            self.assertTrue(lines[n + 1].startswith("python3 input/lyrdb_rules.py"), lines[n + 1])


if __name__ == "__main__":
    unittest.main()
