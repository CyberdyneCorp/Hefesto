# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The DIGITAL golden cases written by authoring/digital_cases.py and their replay harness digital_replay.py
(openspec/changes/m10-digital-flow design D16, task 6.1). Nothing here runs hefesto-cli, Magic or LibreLane: the
harness is exercised with a fake hefesto-cli.

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import gzip
import hashlib
import importlib.util
import json
import os
import re
import stat
import sys
import tempfile
import tomllib
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN / "authoring"))
sys.path.insert(0, str(GOLDEN))

import digital_cases as dc  # noqa: E402
import digital_replay  # noqa: E402
from compare import COMPARATORS  # noqa: E402
from compare.masks import get_mask  # noqa: E402
from goldenlib.case import load_case  # noqa: E402


def _fetch_pdk():
    spec = importlib.util.spec_from_file_location("fetch_pdk_for_digital", REPO / "scripts" / "fetch_pdk.py")
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module  # its dataclasses look the module up
    spec.loader.exec_module(module)
    return module


def manifests() -> dict[str, dict]:
    return {p.parent.name: tomllib.loads(p.read_text(encoding="utf-8"))
            for p in sorted(dc.CASES_DIR.glob("*/digital.toml"))}


EXPECTED_IDS = ([f"DF-IMP-{n:02d}" for n in range(1, 20)] + [f"DF-RUN-{n:02d}" for n in range(1, 18)]
                + [f"DF-RES-{n:02d}" for n in range(1, 15)] + [f"DF-MS-{n:02d}" for n in range(1, 15)])
HAND_R1 = {"DF-IMP-02", "DF-IMP-03", "DF-IMP-04", "DF-IMP-05", "DF-IMP-06", "DF-IMP-07", "DF-IMP-08", "DF-IMP-09",
           "DF-IMP-10", "DF-IMP-11", "DF-IMP-12", "DF-IMP-13", "DF-IMP-14", "DF-IMP-15", "DF-IMP-18", "DF-IMP-19",
           "DF-MS-01", "DF-MS-02", "DF-MS-03", "DF-MS-11"}
MAGIC_G1 = {"DF-IMP-16", "DF-IMP-17", "DF-MS-12", "DF-MS-13", "DF-MS-14"}


class AuthoredCasesTest(unittest.TestCase):
    def test_script_output_is_committed(self):
        """Re-running the authoring script changes nothing (task 6.1)."""
        self.assertEqual(dc.main(["--check"]), 0)

    def test_every_inventory_row_has_a_case(self):
        self.assertEqual(sorted(manifests()), sorted(EXPECTED_IDS))
        self.assertEqual(sorted(dc.read_rows()), sorted(EXPECTED_IDS))

    def test_status_round_gate_and_replay(self):
        cases = manifests()
        for case_id, m in cases.items():
            with self.subTest(case=case_id):
                self.assertEqual(m["id"], case_id)
                self.assertIn(m["status"], dc.STATUSES)
                self.assertIn(m["replay"], dc.REPLAYS)
                self.assertIn(m["gate"], ("", "G1-MAGIC", "G1-LL"))
                for output in m.get("outputs", []):
                    self.assertIn(output["comparator"], COMPARATORS)
                    for mask in output["masks"]:
                        self.assertTrue(callable(get_mask(mask)))
        self.assertEqual({i for i, m in cases.items() if m["status"] == "hand-r1"}, HAND_R1)
        self.assertEqual({i for i, m in cases.items() if m["status"] == "magic-g1"}, MAGIC_G1)
        self.assertEqual({i for i, m in cases.items() if m["status"] == "fixture-g1-ll"}, {"DF-IMP-01"})
        self.assertEqual({i for i, m in cases.items() if m["status"] == "live-r4"}, set())
        self.assertEqual({i for i, m in cases.items() if m["status"] == "live"}, {"DF-RUN-15", "DF-MS-09"})
        for case_id in ("DF-RUN-15", "DF-MS-09"):
            self.assertEqual(cases[case_id]["replay"], "none", case_id)
            self.assertEqual([o["path"] for o in cases[case_id]["outputs"]], ["expected/live/oracle.json"])
        for case_id in MAGIC_G1:
            self.assertEqual(cases[case_id]["gate"], "G1-MAGIC")
        for case_id, m in cases.items():
            if m["status"].startswith("pending"):
                self.assertEqual(m["replay"], "none", case_id)

    def test_requirements_are_headings_of_the_capability(self):
        for case_id, m in manifests().items():
            with self.subTest(case=case_id):
                self.assertTrue(m["requirements"])
                self.assertLessEqual(set(m["requirements"]), dc.spec_headings(m["capability"]))

    def test_magic_cases_have_a_valid_case_toml(self):
        for case_id in sorted(MAGIC_G1):
            with self.subTest(case=case_id):
                case = load_case(dc.CASES_DIR / case_id)
                self.assertEqual(case.area, "DIGITAL")
                self.assertIn(case.tool, ("magic", "netgen"))
        for path in dc.CASES_DIR.glob("*/case.toml"):
            self.assertIn(path.parent.name, MAGIC_G1)

    def test_pdk_pin_is_the_fetch_pdk_pin(self):
        self.assertEqual(dc.PDK["version"], _fetch_pdk().OPEN_PDKS_PIN)


class HandOraclesTest(unittest.TestCase):
    def oracles(self):
        for case_id in sorted(HAND_R1):
            yield case_id, json.loads((dc.CASES_DIR / case_id / "expected/hand/oracle.json").read_text(encoding="utf-8"))

    def test_steps_are_well_formed(self):
        for case_id, oracle in self.oracles():
            with self.subTest(case=case_id):
                self.assertEqual(oracle["id"], case_id)
                self.assertTrue(oracle["steps"])
                for step in oracle["steps"]:
                    self.assertIn(step["mode"], ("cli", "unit"))
                    if step["mode"] == "cli":
                        self.assertEqual(step["args"][:2], dc.CLI)
                    for item in step["expect"].get("diagnostics", []):
                        self.assertRegex(item["code"], r"^DIGITAL-(BLOCK|PLACE)-\d{3}$")

    def test_copied_files_are_byte_equal_to_an_input(self):
        for case_id, oracle in self.oracles():
            inputs = {hashlib.sha256(p.read_bytes()).hexdigest()
                      for p in (dc.CASES_DIR / case_id / "input").rglob("*") if p.is_file()}
            for step in oracle["steps"]:
                for rel, want in step["expect"].get("files", {}).items():
                    with self.subTest(case=case_id, file=rel):
                        self.assertIn(want["sha256"], inputs)

    def test_cli_cases_are_the_replayable_ones(self):
        cli = {p.name for p in digital_replay.cli_cases()}
        for case_id, oracle in self.oracles():
            has_cli = any(s["mode"] == "cli" for s in oracle["steps"])
            self.assertEqual(case_id in cli, has_cli, case_id)

    def test_pdn_entries_follow_the_spec_scenarios(self):
        self.assertEqual(dc.pdn_entry("u_spm.0", "vccd1", "vssd1", "VPWR", "VGND"), r"^u_spm\.0$ vccd1 vssd1 VPWR VGND")
        self.assertEqual(dc.pdn_entry("a(b)[1]|c", "v", "g", "P", "G"), r"^a\(b\)\[1\]\|c$ v g P G")

    def test_manifest_member_order_is_the_grammar_order(self):
        value = dc.manifest("spm", "full", {"kind": "run", "origin": "x"}, {"lef": [], "gds": []}, halo="2.5",
                            extraction="transistor", checks=[{"check": 4, "severity": "warning", "message": "m"}])
        self.assertEqual(list(value), ["hefesto_block", "name", "representation", "pdk", "source", "views", "halo",
                                       "extraction", "checks"])
        self.assertEqual(list(value["views"]), ["gds", "lef"])
        defaults = dc.manifest("spm", "full", {}, {}, halo="0", extraction="abstract", checks=[])
        self.assertNotIn("halo", defaults)
        self.assertNotIn("extraction", defaults)
        self.assertNotIn("checks", defaults)

    def test_gzip_fixtures_are_host_independent(self):
        data = b"LEF text\n" * 50
        packed = dc.gzip_bytes(data)
        self.assertEqual(gzip.decompress(packed), data)
        self.assertEqual(packed[:10], b"\x1f\x8b\x08\x00\x00\x00\x00\x00\x02\xff")
        committed = dc.CASES_DIR / "DF-IMP-02" / "input" / "design" / "macros" / "spm" / "lef" / "spm.lef.gz"
        self.assertEqual(gzip.decompress(committed.read_bytes()), dc.spm_views()["spm.lef"])

    def test_structure_range_is_one_structure(self):
        data = dc.block_gds("spm")
        spm = dc.structure_range(data, "spm")
        self.assertEqual(spm[2:4], b"\x05\x02")    # BGNSTR
        self.assertEqual(spm[-2:], b"\x07\x00")    # ENDSTR
        self.assertIn(spm, data)
        with self.assertRaises(ValueError):
            dc.structure_range(data, "nope")

    def test_generated_manifest_matches_its_recipe(self):
        case_dir = dc.CASES_DIR / "DF-IMP-19"
        oracle = json.loads((case_dir / "expected/hand/oracle.json").read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            source = case_dir / "input" / oracle["generated"][0]["from"]
            (work / oracle["generated"][0]["from"]).parent.mkdir(parents=True)
            (work / oracle["generated"][0]["from"]).write_bytes(source.read_bytes())
            digital_replay.write_generated(work, oracle["generated"])
            data = (work / oracle["generated"][0]["path"]).read_bytes()
        self.assertEqual(len(data), 2 << 20)
        json.loads(data)


FAKE = """#!{python}
import sys
mode = {mode!r}
if mode == "unknown":
    print("error: CMD-DISPATCH-001 unknown command 'block'", file=sys.stderr)
    sys.exit(1)
if mode == "sram":
    print('{{"code": "DIGITAL-BLOCK-001", "message": "a LEF view is required"}}', file=sys.stderr)
    sys.exit(1)
sys.exit(0)
"""


class ReplayHarnessTest(unittest.TestCase):
    def fake(self, tmp: Path, mode: str) -> Path:
        path = tmp / f"fake-{mode}"
        path.write_text(FAKE.format(python=sys.executable, mode=mode), encoding="utf-8")
        path.chmod(path.stat().st_mode | stat.S_IXUSR)
        return path

    def test_missing_digital_area_skips(self):
        with tempfile.TemporaryDirectory() as tmp:
            verdict, _ = digital_replay.replay_case(self.fake(Path(tmp), "unknown"), dc.CASES_DIR / "DF-IMP-03")
        self.assertEqual(verdict, "SKIP")

    def test_expected_diagnostic_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            verdict, problems = digital_replay.replay_case(self.fake(Path(tmp), "sram"), dc.CASES_DIR / "DF-IMP-03")
        self.assertEqual((verdict, problems), ("PASS", []))

    def test_missing_diagnostic_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            verdict, problems = digital_replay.replay_case(self.fake(Path(tmp), "silent"), dc.CASES_DIR / "DF-IMP-03")
        self.assertEqual(verdict, "FAIL")
        self.assertTrue(any("DIGITAL-BLOCK-001" in p for p in problems))

    def test_missing_copies_fail(self):
        with tempfile.TemporaryDirectory() as tmp:
            verdict, problems = digital_replay.replay_case(self.fake(Path(tmp), "silent"), dc.CASES_DIR / "DF-IMP-02")
        self.assertEqual(verdict, "FAIL")
        self.assertTrue(any("block.json missing" in p for p in problems))

    def test_main_returns_77_when_all_skip(self):
        with tempfile.TemporaryDirectory() as tmp:
            fake = self.fake(Path(tmp), "unknown")
            with open(os.devnull, "w") as sink:
                stdout, sys.stdout = sys.stdout, sink
                try:
                    status = digital_replay.main(["--hefesto-cli", str(fake), str(dc.CASES_DIR / "DF-IMP-03")])
                finally:
                    sys.stdout = stdout
        self.assertEqual(status, 77)

    def test_ignored_members_and_subsets(self):
        self.assertIsNone(digital_replay._subset_difference({"checks": [{"check": 4}]},
                                                           {"checks": [{"check": 4, "message": "x"}], "name": "s"}, "$"))
        self.assertIsNotNone(digital_replay._subset_difference({"checks": [{"check": 4}]}, {"checks": []}, "$"))
        value = {"source": {"kind": "run", "origin": "/abs"}}
        digital_replay._without(value, ["source", "origin"])
        self.assertEqual(value, {"source": {"kind": "run"}})


class InventoryTest(unittest.TestCase):
    def test_inventory_names_the_case_folder(self):
        text = dc.CASES_MD.read_text(encoding="utf-8")
        self.assertEqual(len(re.findall(r"(?m)^\| DF-", text)), len(EXPECTED_IDS))


if __name__ == "__main__":
    unittest.main()
