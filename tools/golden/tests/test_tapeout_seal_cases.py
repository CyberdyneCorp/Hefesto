# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The seal ring golden cases TAPEOUT-SEAL-01..18 written by authoring/tapeout_seal_cases.py
(openspec/changes/m13-tapeout-sealring task 2.2, design D14): regenerating them changes nothing, each loads,
and the manifests follow the case plan.

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import math
import re
import sys
import tempfile
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN / "authoring"))
sys.path.insert(0, str(GOLDEN))

import tapeout_seal_cases as seal  # noqa: E402
from compare import COMPARATORS  # noqa: E402
from compare.masks import get_mask  # noqa: E402
from gdsgen import decode  # noqa: E402
from goldenlib.case import load_case  # noqa: E402

CASES = seal.all_cases()
MAGIC_CAPTURES = {1, 2, 3, 4, 5, 6, 10, 11, 12, 13, 15, 17}  # gate G1-SKY (task 2.4) and SEAL-17 (task 2.5)
KLAYOUT_CASES = {7, 8, 14, 16, 18}
# Round 3: SEAL-14's sky130 deck is pinned in the capture image ([pdk_scripts.sealring_sky130_deck]), so no case
# is blocked.
BLOCKED_CASES: set[int] = set()


def spec_headings() -> set[str]:
    text = (REPO / "openspec" / "specs" / "tapeout-seal-ring" / "spec.md").read_text(encoding="utf-8")
    return set(re.findall(r"^### Requirement: (.+?)\s*$", text, re.MULTILINE))


def committed_files(case_dir: Path, hand_derived: bool) -> set[str]:
    """The files of a committed case the driver owns: everything but a captured expected/."""
    files = {p.relative_to(case_dir).as_posix() for p in case_dir.rglob("*") if p.is_file()}
    return files if hand_derived else {f for f in files if not f.startswith("expected/")}


class TapeoutSealCasesTest(unittest.TestCase):
    def test_regenerating_changes_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.assertEqual(len(seal.write(CASES, root=root)), sum(len(seal.files_of(c)) for c in CASES))
            for case in CASES:
                fresh, committed = root / case.id, seal.CASES / case.id
                with self.subTest(case=case.id):
                    names = committed_files(fresh, True)
                    self.assertEqual(committed_files(committed, bool(case.hand_derived)), names,
                                     "run tools/golden/authoring/tapeout_seal_cases.py")
                    for name in sorted(names):
                        self.assertEqual((committed / name).read_bytes(), (fresh / name).read_bytes(), name)
        self.assertEqual(seal.write(CASES, check=True), [])

    def test_gds_outputs_mask_their_dates(self):
        # CI compares the legs' saved outputs byte for byte ("cross-platform determinism"): a stream holds the
        # minute it was written.
        for case in CASES:
            for output in load_case(seal.CASES / case.id).outputs:
                if output.name.endswith(".gds"):
                    with self.subTest(case=case.id, output=output.name):
                        self.assertIn("gds-dates", output.masks)

    def test_inventory_rows_are_the_driver_rows(self):
        text = seal.INVENTORY.read_text(encoding="utf-8")
        self.assertEqual(seal.inventory_text(text, CASES), text, "run tools/golden/authoring/tapeout_seal_cases.py")
        ids = re.findall(r"^\| (TAPEOUT-SEAL-\d\d) \|", text, re.MULTILINE)
        self.assertEqual(ids, [f"TAPEOUT-SEAL-{n:02d}" for n in range(1, 19)])
        self.assertFalse(re.search(r"^\| SEAL-\d\d \|", text, re.MULTILINE))

    def test_inventory_rewrite_touches_only_the_seal_block(self):
        text = "head\n| A | x |\n| SEAL-01 | a |\n| SEAL-02 | b |\n| SO-01 | c |\n"
        rewritten = seal.inventory_text(text, CASES[:1])
        self.assertEqual(rewritten.split("\n")[:2], ["head", "| A | x |"])
        self.assertTrue(rewritten.split("\n")[2].startswith("| TAPEOUT-SEAL-01 | tapeout-seal-ring |"))
        self.assertEqual(rewritten.split("\n")[3:], ["| SO-01 | c |", ""])
        with self.assertRaises(ValueError):
            seal.inventory_text("| SEAL-01 | a |\n| SO-01 | c |\n| SEAL-02 | b |\n", CASES)

    def test_every_case_loads_with_known_comparators(self):
        for case in CASES:
            with self.subTest(case=case.id):
                loaded = load_case(seal.CASES / case.id, known_comparators=COMPARATORS)
                self.assertEqual((loaded.area, loaded.capability), ("TAPEOUT", "tapeout-seal-ring"))
                self.assertTrue(set(loaded.requirements) <= spec_headings(), loaded.requirements)
                self.assertTrue(loaded.requirements)

    def test_the_cases_are_the_plan_of_design_d14(self):
        self.assertEqual([c.number for c in CASES], list(range(1, 19)))
        for case in CASES:
            with self.subTest(case=case.id):
                blocked = bool(case.capture_blocked)
                self.assertEqual(blocked, case.number in BLOCKED_CASES)
                captured = case.number in (MAGIC_CAPTURES | KLAYOUT_CASES) - BLOCKED_CASES
                self.assertEqual(captured, not blocked and not case.hand_derived)

    def test_gds_outputs_ignore_dates_and_mag_outputs_their_timestamps(self):
        for case in CASES:
            for out in case.outputs:
                with self.subTest(case=case.id, output=out.name):
                    if out.comparator in ("stream-geometry", "stream-hierarchy"):
                        self.assertIn("gds-dates", out.masks)
                    if out.source.endswith(".mag") or out.source.startswith("derived:files:"):
                        self.assertEqual((out.comparator, out.masks), ("mag-backup", ("mag-timestamp",)))

    def test_sky130_cases_run_the_reference_generator_unmodified(self):
        for number in (1, 2, 3, 4, 5, 13, 15):
            case = CASES[number - 1]
            with self.subTest(case=case.id):
                script = case.files["reference.sh"]
                self.assertIn("python3 input/pdk/sky130", script)
                self.assertIn("libs.tech/magic/seal_ring_generator/sky130_gen_sealring.py", script)
                self.assertEqual(case.env["PDK_ROOT"], "{work}/input/pdk")
                self.assertNotIn("sky130_gen_sealring.py", "".join(n for n in case.files if n != "reference.sh"))

    def test_seal_03_reaches_the_rounding_mismatch(self):
        # Q-TAPEOUT-12: swidth = round(fwidth*100) half to even, dwidth = int(fwidth*200), as Python computes.
        def mismatch(width: str) -> int:
            fwidth = float(width) + 12
            return int(fwidth * 200) - 2 * round(fwidth * 100)
        script = CASES[2].files["reference.sh"]
        self.assertIn(" 1000.0049 1000 out ", script)
        self.assertIn(" 1000.0075 1000 out_mismatch ", script)
        self.assertEqual(mismatch("1000.0049"), 0)
        self.assertEqual(mismatch("1000.0075"), -1)

    def test_seal_09_oracle_is_the_stated_arithmetic(self):
        # nslots = trunc((fwidth - 25)/25) - 1 must be >= 0 with fwidth = W + 12: the smallest W is 38 um.
        smallest = next(w for w in range(1, 100) if math.trunc((w + 12 - 25) / 25) - 1 >= 0)
        self.assertEqual(smallest, 38)
        case = CASES[8]
        self.assertTrue(case.hand_derived)
        self.assertEqual(case.expected, {"result.txt": b"status 1\nminimum 1\nwritten 0\n"})
        self.assertIn("generate sky130A 20 20", case.files["hefesto.tcl"])
        self.assertTrue((seal.CASES / case.id / "expected" / "provenance.json").is_file())

    def test_drc_cases_mask_only_the_script_line(self):
        mask = get_mask(seal.SCRIPT_LINE_MASK)
        magic = mask(b'Loading "input/commands.tcl" from command line.\n')
        hefesto = mask(b'Loading "input/hefesto.tcl" from command line.\n')
        self.assertEqual(magic, hefesto)
        self.assertEqual(mask(b'Loading "input/chip.tcl" from command line.\n'),
                         b'Loading "input/chip.tcl" from command line.\n')
        for number in (13, 17, 18):
            case = CASES[number - 1]
            self.assertTrue(all(seal.SCRIPT_LINE_MASK in out.masks for out in case.outputs), number)

    def test_seal_18_masks_only_the_gds_read_lines(self):
        # Q-TAPEOUT-303: the `gds read` lines of Magic's console are absorbed, the DRC lines stay compared
        # (they were hidden by a whole-stdout deviation before the review fix of 2026-12-21).
        case = CASES[17]
        masks = case.outputs[0].masks
        self.assertIn(seal.GDS_READ_MASK, masks)
        self.assertEqual(masks[-2:], (seal.GDS_READ_MASK, seal.RING_READ_MASK))  # after the script-line mask
        read = (b'Warning: Calma reading is not undoable!  I hope that\'s OK.\nLibrary written using GDS-II '
                b'Release 6.0\nLibrary name: LIB\nReading "sealring$1".\nReading "sealring".\n'
                b'Reading "ring_top".\n')
        tail = b"Creating new cell\n0 {{Metal1 spacing < 0.23um (M1.2a)} {{25220 24200 25246 26200}}}\n"
        total = b"Total DRC errors found: 1\n"

        def masked(script: bytes, body: bytes) -> bytes:
            data = b'Loading "input/' + script + b'.tcl" from command line.\n' + body
            for name in masks:
                data = get_mask(name)(data)
            return data

        magic = masked(b"commands", read + tail + total)
        self.assertEqual(magic, masked(b"hefesto", tail + total))
        placed = b"0 sealring_0\n"
        note = b"Cell sealring read from current working directory\n"
        with_cell = masked(b"commands", read + placed + tail + total)
        self.assertEqual(with_cell, masked(b"hefesto", note + placed + tail + total))
        self.assertNotEqual(with_cell, masked(b"hefesto", note + b"0 sealring_1\n" + tail + total))
        self.assertNotEqual(with_cell, masked(b"hefesto", placed + note + tail + total))
        self.assertNotEqual(with_cell, masked(b"hefesto", note.replace(b"sealring", b"chip") + placed + tail + total))
        self.assertNotEqual(magic, masked(b"hefesto", tail + b"Total DRC errors found: 2\n"))
        self.assertNotEqual(magic, masked(b"hefesto", tail.replace(b"25220", b"25000") + total))
        self.assertNotIn("TAPEOUT-SEAL-18", (REPO / "tests" / "golden" / "deviations.toml").read_text(encoding="utf-8"))

    def test_ihp_cases_run_generate_seal_with_the_planned_arguments(self):
        expected = {10: "generate_seal.py 1000 >", 11: "generate_seal.py 1000 1000.0 >",
                    12: "generate_seal.py 1000 1500 5 >", 17: "generate_seal.py 300 400 >"}
        for number, command in expected.items():
            with self.subTest(number=number):
                self.assertIn(command, CASES[number - 1].files["reference.sh"])
        self.assertIn("ring-closed", {o.comparator for o in CASES[9].outputs})

    def test_seal_07_records_the_xor_for_both_dies(self):
        case = CASES[6]
        script = case.files["reference.sh"]
        for die in ("2000x2000", "1000x3000"):
            self.assertIn(f"-rd out=xor_{die}.txt", script)
        self.assertIn("-rd length=1000 -rd width=3000", script)  # X is length, Y is width: no swap

    def test_seal_08_covers_the_wafer_space_slots_and_a_small_die(self):
        script = CASES[7].files["reference.sh"]
        for die in ("3932x5122", "1936x5122", "3932x2531", "1936x2531", "500x500"):
            width, height = die.split("x")
            self.assertIn(f"-rd output=ring_{die}.gds -rd w={width} -rd h={height}", script)

    def test_drc_cases_print_the_three_drc_results(self):
        for number in (13, 17, 18):
            drc = CASES[number - 1].files["drc.tcl"]
            with self.subTest(number=number):
                for command in ("drc check", "drc listall why", "drc count total"):
                    self.assertIn(f"probe {{{command}}}", drc)
                self.assertEqual({o.comparator for o in CASES[number - 1].outputs}, {"drc-console"})

    def test_generated_input_streams_decode(self):
        for name, data in (("chip_top", seal.empty_top_gds("chip_top")), ("proj", seal.proj_gds())):
            with self.subTest(stream=name):
                records = [r for r, _ in decode(data)]
                self.assertEqual((records[0], records[-1]), ("HEADER", "ENDLIB"))

    def test_klayout_sets_are_staged_only_when_goldenlib_knows_them(self):
        sets = {e.get("set") for c in CASES for e in c.external}
        self.assertEqual({"gf180mcu-sealring", "ihp-sealring"} <= sets, seal.KL_SETS_STAGED)


if __name__ == "__main__":
    unittest.main()
