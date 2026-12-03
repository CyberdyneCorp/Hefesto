# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The sign-off golden cases TAPEOUT-SIGNOFF-01..22 written by authoring/signoff_cases.py, their signoff-ref pins
and runner, and the signoff-results comparators (m13-tapeout-signoff tasks 6.1 and 6.2, design D12).

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import gzip
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN / "authoring"))
sys.path.insert(0, str(GOLDEN))

import importlib.util  # noqa: E402

import signoff_cases  # noqa: E402
from compare import COMPARATORS, PAIRWISE, compare_bytes  # noqa: E402
from goldenlib.oasis import dump as oasis_dump  # noqa: E402
from goldenlib.pins import load_pins  # noqa: E402


def _load_runner():
    """tools/golden/signoff_ref/run.py under its own name (tools/golden/run.py is another module)."""
    spec = importlib.util.spec_from_file_location("signoff_ref_run", GOLDEN / "signoff_ref" / "run.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


signoff_run = _load_runner()

CASES = signoff_cases.all_cases()
CONTAINERFILE = GOLDEN / "container" / "Containerfile"
FULL_SHA = re.compile(r"^[0-9a-f]{40}$")


def spec_headings() -> set[str]:
    text = (REPO / "openspec" / "specs" / signoff_cases.CAPABILITY / "spec.md").read_text(encoding="utf-8")
    return set(re.findall(r"^### Requirement: (.+?)\s*$", text, re.MULTILINE))


class SignoffCasesTest(unittest.TestCase):
    def test_regenerating_gives_the_committed_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            signoff_cases.write(CASES, root=Path(tmp))
            for case in CASES:
                generated = sorted(p.relative_to(tmp) for p in (Path(tmp) / case.id).rglob("*") if p.is_file())
                committed = sorted(p.relative_to(signoff_cases.GOLDEN) for p in (signoff_cases.GOLDEN / case.id).rglob("*")
                                   if p.is_file() and "expected" not in p.relative_to(signoff_cases.GOLDEN).parts)
                with self.subTest(case=case.id):
                    self.assertEqual(generated, committed)
                    for rel in generated:
                        self.assertEqual((Path(tmp) / rel).read_bytes(), (signoff_cases.GOLDEN / rel).read_bytes(), rel)
        self.assertEqual(signoff_cases.write(CASES, check=True), [])

    def test_inventory_rows_are_the_generated_ones(self):
        text = signoff_cases.INVENTORY.read_text(encoding="utf-8")
        self.assertEqual(signoff_cases.inventory_text(text, CASES), text)
        self.assertNotRegex(text, r"(?m)^\| SO-\d\d ")
        ids = re.findall(r"(?m)^\| (TAPEOUT-SIGNOFF-\d\d) \|", text)
        self.assertEqual(ids, [f"TAPEOUT-SIGNOFF-{n:02d}" for n in range(1, 23)])

    def test_requirements_are_headings_of_the_capability(self):
        headings = spec_headings()
        for case in CASES:
            with self.subTest(case=case.id):
                self.assertTrue(case.requirements)
                self.assertLessEqual(set(case.requirements), headings)

    def test_pdk_pins_are_the_fetch_pdk_pins(self):
        self.assertEqual(signoff_cases.PDKS["sky130A"]["version"], "5740c4a81c42f9fe4af5ef2ee258a99151053d28")
        self.assertEqual(signoff_cases.PDKS["ihp-sg13g2"]["version"], "5e6d592e4002946a4616f798c357f0f3c06cf3b6")
        pins = load_pins()["signoff_ref"]["pdk"]
        for variant, pdk in signoff_cases.PDKS.items():
            with self.subTest(variant=variant):
                self.assertTrue(pins[variant]["release"].endswith(pdk["version"]))

    def test_waferspace_slot_formula(self):
        self.assertEqual(signoff_cases.waferspace_slot("1x1"), (3932000, 5122000))
        self.assertEqual(signoff_cases.waferspace_slot("0p5x1"), (1936000, 5122000))
        self.assertEqual(signoff_cases.waferspace_slot("1x0p5"), (3932000, 2531000))
        self.assertEqual(signoff_cases.waferspace_slot("0p5x0p5"), (1936000, 2531000))

    def test_oracle_runs_name_case_runs(self):
        for case in CASES:
            names = {run["name"] for run in case.runs}
            with self.subTest(case=case.id):
                self.assertEqual(len(names), len(case.runs))
                for oracle in case.oracle:
                    self.assertIn(oracle["name"], names)

    def test_reference_steps_are_well_formed(self):
        repos = set(load_pins()["signoff_ref"]["repos"])
        for case in CASES:
            names = [step["name"] for step in case.reference]
            with self.subTest(case=case.id):
                self.assertEqual(len(names), len(set(names)))
                self.assertTrue(case.reference or case.oracle, "a case needs a reference or a hand oracle")
                for step in case.reference:
                    self.assertIn(step["kind"], signoff_run.KINDS)
                    if step["kind"].startswith("python"):
                        self.assertIn(step["repo"], repos)
                    for entry in step.get("keep", []):
                        self.assertIn(entry["format"], ("text", "lyrdb"))

    def test_compressed_and_oasis_inputs(self):
        case = next(c for c in CASES if c.number == 21)
        self.assertEqual(gzip.decompress(case.files["fmt_top.gds.gz"]), case.files["fmt_top.gds"])
        dump = oasis_dump(case.files["fmt_top.oas"])
        self.assertIn('CELL/14 name="fmt_top"', dump)
        self.assertIn("ok", dump.splitlines()[-1])

    def test_inputs_are_small_and_recorded(self):
        for case in CASES:
            manifest = signoff_cases.cmd_json(case)["inputs"]
            with self.subTest(case=case.id):
                for name, data in case.files.items():
                    self.assertLess(len(data), 64 * 1024, name)
                    self.assertEqual(manifest[f"input/{name}"]["sha256"], signoff_cases.sha256(data))


class SignoffPinsTest(unittest.TestCase):
    def test_precheck_pins_are_full_shas_ci_only_and_in_the_image_labels(self):
        args = dict(re.findall(r"^ARG (\w+)=(\S+)$", CONTAINERFILE.read_text(encoding="utf-8"), re.MULTILINE))
        short = {"tt_support_tools": "9d13ff3e", "mpw_precheck": "0941bdc1", "gf180mcu_precheck": "9b4e7dab"}
        for name, pin in load_pins()["signoff_ref"]["repos"].items():
            with self.subTest(repo=name):
                self.assertRegex(pin["commit"], FULL_SHA)
                self.assertTrue(pin["commit"].startswith(short[name]))
                self.assertEqual(pin["licence"], "Apache-2.0")
                self.assertEqual(pin["use"], "ci-only")
                self.assertEqual(args[f"{name.upper()}_COMMIT"], pin["commit"])
                self.assertEqual(args[f"{name.upper()}_REPO"], pin["repo"])

    def test_downloads_are_pinned_by_sha256(self):
        pins = load_pins()["signoff_ref"]
        for group in ("pdk", "python"):
            for name, pin in pins[group].items():
                with self.subTest(pin=name):
                    self.assertRegex(pin["sha256"], r"^[0-9a-f]{64}$")
                    self.assertTrue(pin["url"].startswith("https://"))


class SignoffRunnerTest(unittest.TestCase):
    def test_paths_normalise_to_placeholders(self):
        ctx = signoff_run.Context(Path("/s"), Path("/w/C"), Path("/w/C/step"))
        self.assertEqual(ctx.normalise("/w/C/step/a /w/C/input/b /s/pdk/x /s/repos/tt_support_tools/p"),
                         "{out}/a {input}/b {pdk_root}/x {tt_support_tools}/p")
        self.assertEqual(ctx.resolve(["{input}/x", {"path": "{out}"}]), ["/w/C/input/x", {"path": "/w/C/step"}])

    def test_lyrdb_normalised(self):
        report = b"""<?xml version="1.0" encoding="utf-8"?>
<report-database><description>DRC</description><top-cell>chip_top</top-cell>
<categories><category><name>M2.b</name><categories><category><name>sub</name></category></categories></category></categories>
<items><item><category>'M2.b'</category><cell>chip_top</cell><values><value>edge-pair: (1,0;1,10)|(1.15,0;1.15,10)</value></values></item>
<item><category>'M2.b'</category><cell>chip_top</cell><values><value>edge-pair: (0,0;0,10)|(0.15,0;0.15,10)</value></values></item>
</items></report-database>"""
        ctx = signoff_run.Context(Path("/s"), Path("/w/C"), Path("/w/C/step"))
        out = signoff_run.normalise_lyrdb(report, ctx)
        self.assertEqual(out["top_cell"], "chip_top")
        self.assertEqual(out["categories"], ["M2.b", "M2.b.sub"])
        self.assertEqual(out["counts"], {"M2.b": 2})
        self.assertTrue(out["items"][0]["values"][0].startswith("edge-pair: (0,0"))
        with self.assertRaises(signoff_run.StepError):
            signoff_run.normalise_lyrdb(b"<!DOCTYPE x [<!ENTITY a 'b'>]><x/>", ctx)


class SignoffComparatorTest(unittest.TestCase):
    def test_registered_pairwise(self):
        for name in ("signoff-results", "signoff-results-subset"):
            self.assertIn(name, COMPARATORS)
            self.assertIn(name, PAIRWISE)

    def test_timing_and_offender_order_ignored(self):
        a = {"items": [{"id": "x", "offenders": [{"c": 1}, {"c": 2}], "timing": {"s": 1}}], "timing": {"t": "a"}}
        b = {"timing": {"t": "b"}, "items": [{"offenders": [{"c": 2}, {"c": 1}, {"c": 2}], "id": "x"}]}
        self.assertTrue(compare_bytes(json.dumps(a).encode(), json.dumps(b).encode(), "signoff-results").equal)
        b["items"][0]["id"] = "y"
        self.assertFalse(compare_bytes(json.dumps(a).encode(), json.dumps(b).encode(), "signoff-results").equal)

    def test_every_oracle_is_well_formed_for_the_subset_comparator(self):
        for case in CASES:
            for oracle in case.oracle:
                with self.subTest(case=case.id, run=oracle["name"]):
                    # An oracle always matches itself (its own members are a subset of themselves).
                    data = json.dumps(oracle).encode()
                    result = compare_bytes(data, data, "signoff-results-subset")
                    self.assertTrue(result.equal, result.detail)

    def test_non_json_is_a_difference(self):
        self.assertFalse(compare_bytes(b"{}", b"not json", "signoff-results").equal)
        self.assertFalse(compare_bytes(b"{}", b"not json", "signoff-results-subset").equal)


if __name__ == "__main__":
    unittest.main()
