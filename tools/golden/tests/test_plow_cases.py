# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The plowing cases LEG-PL-01..36 (openspec/changes/m12-plowing design D14, task 2.2).

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import re
import sys
import tempfile
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN / "authoring"))

import plow_cases  # noqa: E402
import tclcase  # noqa: E402
from compare import COMPARATORS  # noqa: E402
from goldenlib.case import load_case  # noqa: E402

SPECS = plow_cases.specs()
CASES_DIR = REPO / "tests" / "golden" / "LEGACY" / "cases"
PDK_CASES = {"LEG-PL-28": "sky130A", "LEG-PL-29": "gf180mcuD", "LEG-PL-30": "ihp-sg13g2", "LEG-PL-36": "sky130A"}
TUTORIAL_CASES = {"LEG-PL-32": {"tutcells/tut3d.mag"}, "LEG-PL-33": {"tutcells/tut3e.mag", "tutcells/tut3f.mag"},
                  "LEG-PL-34": {"tutcells/tut3g.mag", "tutcells/tut3h.mag"}}


def headings() -> set[str]:
    text = (REPO / "openspec" / "specs" / "plow" / "spec.md").read_text(encoding="utf-8")
    return set(re.findall(r"^### Requirement: (.+?)\s*$", text, re.MULTILINE))


def rows() -> dict[str, str]:
    text = (REPO / "tests" / "golden" / "LEGACY" / "CASES.md").read_text(encoding="utf-8")
    return dict(re.findall(r"^\| (LEG-PL-\d+) \| ([a-z-]+) \|", text, re.MULTILINE))


class PlowCaseSpecTest(unittest.TestCase):
    def test_every_row_is_authored_with_its_capability(self):
        ids = [f"LEG-PL-{n:02d}" for n in range(1, 37)]
        self.assertEqual([s.id for s in SPECS], ids)
        table = rows()
        self.assertEqual(sorted(table), ids)
        for spec in SPECS:
            with self.subTest(case=spec.id):
                self.assertEqual(spec.capability, table[spec.id])

    def test_requirements_are_headings_of_plow(self):
        known = headings()
        for spec in SPECS:
            with self.subTest(case=spec.id):
                self.assertTrue(spec.requirements)
                self.assertTrue(set(spec.requirements) <= known, spec.requirements)

    def test_every_case_validates_in_the_legacy_area(self):
        for spec in SPECS:
            with self.subTest(case=spec.id):
                case = load_case(CASES_DIR / spec.id, COMPARATORS)
                self.assertEqual(case.area, "LEGACY")

    def test_committed_cases_match_the_generator(self):
        with tempfile.TemporaryDirectory() as tmp:
            for spec in SPECS:
                root = tclcase.write(spec, Path(tmp))
                generated_files = sorted(p for p in root.rglob("*") if p.is_file())
                committed_inputs = sorted(p for p in (CASES_DIR / spec.id).rglob("*")
                                          if p.is_file() and "expected" not in p.parts)
                self.assertEqual(len(generated_files), len(committed_inputs), spec.id)
                for generated in generated_files:
                    committed = CASES_DIR / spec.id / generated.relative_to(root)
                    with self.subTest(file=str(committed.relative_to(REPO))):
                        self.assertEqual(committed.read_bytes(), generated.read_bytes())

    def test_technology_inputs(self):
        for spec in SPECS:
            with self.subTest(case=spec.id):
                case = load_case(CASES_DIR / spec.id, COMPARATORS)
                sources = {e.source for e in case.externals}
                if spec.id in PDK_CASES:
                    self.assertEqual(spec.pdk, PDK_CASES[spec.id])
                    self.assertNotIn("scmos", sources)
                else:
                    self.assertIn("scmos", sources)
                docs = {e.path for e in case.externals if e.source == "magic-doc"}
                self.assertEqual(docs, TUTORIAL_CASES.get(spec.id, set()))

    def test_plowed_cells_mask_the_timestamp(self):
        case = load_case(CASES_DIR / "LEG-PL-01", COMPARATORS)
        out = next(o for o in case.outputs if o.name == "out.mag")
        self.assertEqual(out.masks, ("mag-timestamp",))

    def test_split_tile_case_records_the_exit_status(self):
        case = load_case(CASES_DIR / "LEG-PL-08", COMPARATORS)
        self.assertTrue(case.reference["allow_nonzero_exit"])
        self.assertIn(("exit.txt", "exitcode"), [(o.name, o.source) for o in case.outputs])
        self.assertEqual([c.pattern for c in case.collect], ["out.mag"])

    def test_techshow_cases_write_rules(self):
        for cid in ("LEG-PL-10", "LEG-PL-28", "LEG-PL-29", "LEG-PL-30"):
            with self.subTest(case=cid):
                spec = next(s for s in SPECS if s.id == cid)
                self.assertIn("probe {box 0 0 1 1}\nprobe {*plow techshow rules.txt}", spec.body)
                self.assertEqual(spec.outputs, [plow_cases.TECHSHOW_DIGEST])
                self.assertEqual(spec.output_names, {plow_cases.TECHSHOW_DIGEST: "rules.digest"})


class PlowDeviationBlockTest(unittest.TestCase):
    def test_every_case_is_deferred(self):
        block = plow_cases.deviation_block()
        self.assertEqual(block.count('deferred = "M12"'), 36 - len(plow_cases.REPLAYED))
        self.assertIn('decisions = ["Q-LEGACY-56"]', block)

    def test_committed_block_matches_the_generator(self):
        text = (REPO / "tests" / "golden" / "deviations.toml").read_text(encoding="utf-8")
        self.assertIn(plow_cases.deviation_block(), text)

    def test_update_is_idempotent(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "deviations.toml"
            path.write_text("[X]\nreason = \"y\"\n", encoding="utf-8")
            plow_cases.update_deviations(path)
            first = path.read_text(encoding="utf-8")
            plow_cases.update_deviations(path)
            self.assertEqual(path.read_text(encoding="utf-8"), first)


if __name__ == "__main__":
    unittest.main()
