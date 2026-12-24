# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The TAPEOUT-SHUTTLE golden cases, the package-tree comparator, the shuttle-validate driver and the program-tool
pins (openspec/changes/m13-tapeout-shuttle design D13, tasks 5.1-5.4). Nothing here runs a program tool: the
driver's functions are tested on hand-made inputs only.

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import io
import json
import re
import sys
import tempfile
import tomllib
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN / "authoring"))

import shuttle_cases  # noqa: E402
import shuttle_validate  # noqa: E402
from compare import COMPARATORS, PAIRWISE, compare_bytes, package_tree  # noqa: E402
from compare.masks import get_mask  # noqa: E402
from goldenlib.pins import load_pins  # noqa: E402

CONTAINERFILE = GOLDEN / "container" / "Containerfile"
WORKFLOW = REPO / ".github" / "workflows" / "golden-capture.yml"
FULL_SHA = re.compile(r"^[0-9a-f]{40}$")
STATUSES = ("capture-r1", "hand", "pending-r2")


def manifests() -> dict[str, dict]:
    return {p.parent.name: tomllib.loads(p.read_text(encoding="utf-8"))
            for p in sorted(shuttle_cases.CASES_DIR.glob("TAPEOUT-SHUTTLE-*/shuttle.toml"))}


class AuthoredCasesTest(unittest.TestCase):
    def test_script_output_is_committed(self):
        """Re-running the authoring script changes nothing (task 5.2)."""
        self.assertEqual(shuttle_cases.main(["--check"]), 0)

    def test_sixteen_cases_with_known_status_and_comparators(self):
        cases = manifests()
        self.assertEqual(sorted(cases), [f"TAPEOUT-SHUTTLE-{n:02d}" for n in range(1, 17)])
        for case_id, manifest in cases.items():
            with self.subTest(case=case_id):
                self.assertEqual(manifest["id"], case_id)
                self.assertIn(manifest["status"], STATUSES)
                for output in manifest.get("outputs", []):
                    self.assertIn(output["comparator"], COMPARATORS)
                    for mask in output["masks"]:
                        self.assertTrue(callable(get_mask(mask)))

    def test_capture_r1_cases_have_a_capture_function(self):
        captured = sorted(i for i, m in manifests().items() if m["status"] == "capture-r1")
        self.assertEqual(captured, sorted(shuttle_validate.CAPTURES))
        self.assertEqual(captured, [f"TAPEOUT-SHUTTLE-{n:02d}" for n in (2, 3, 4, 5, 6, 13, 14)])

    def test_captured_outputs_match_their_provenance(self):
        """Every committed capture is the one its shuttle-provenance.json hashes (after the output's masks)."""
        found = 0
        for case_id, manifest in manifests().items():
            prov_path = shuttle_cases.CASES_DIR / case_id / "expected" / "shuttle-provenance.json"
            if not prov_path.is_file():
                continue
            prov = json.loads(prov_path.read_text(encoding="utf-8"))
            for rel, digest in prov["outputs"].items():
                found += 1
                data = (prov_path.parent / rel).read_bytes()
                self.assertEqual(shuttle_validate.masked_sha256(manifest, rel, data), digest, f"{case_id} {rel}")
        self.assertGreater(found, 0)

    def test_cases_md_rows_replace_only_pkg(self):
        text = shuttle_cases.CASES_MD.read_text(encoding="utf-8")
        self.assertNotRegex(text, r"(?m)^\| PKG-\d+ \|")
        rows = re.findall(r"(?m)^\| (TAPEOUT-SHUTTLE-\d+) \|", text)
        self.assertEqual(rows, [f"TAPEOUT-SHUTTLE-{n:02d}" for n in range(1, 17)])

    def test_no_case_toml_and_no_capture_py_provenance(self):
        """The cases are not goldenlib cases: CMake and capture.py look for case.toml/expected/provenance.json."""
        for case_dir in shuttle_cases.CASES_DIR.glob("TAPEOUT-SHUTTLE-*"):
            self.assertFalse((case_dir / "case.toml").exists(), case_dir)
            self.assertFalse((case_dir / "expected" / "provenance.json").exists(), case_dir)

    def test_info_yaml_edit_changes_two_lines(self):
        case = shuttle_cases.CASES_DIR / "TAPEOUT-SHUTTLE-04"
        before = (case / "input" / "info.yaml").read_text(encoding="utf-8").splitlines()
        after = (case / "expected" / "hand" / "info.yaml").read_text(encoding="utf-8").splitlines()
        changed = [a for a, b in zip(before, after) if a != b]
        self.assertEqual(len(before), len(after))
        self.assertEqual([line.split(":")[0].strip() for line in changed], ["tiles", "top_module"])

    def test_tile_pins_follow_the_template_pitch(self):
        pins = dict(shuttle_cases.lay.tile_pins(14674, 276, 11152))
        self.assertEqual(len(pins), 43)
        self.assertEqual(pins["ena"], (14659, 11052, 14689, 11152))   # 146.74 um, the 1x1 DEF
        self.assertEqual(pins["uo_out[0]"][0] + 15, 9430)             # 94.30 um
        self.assertEqual(pins["uio_oe[0]"][0] + 15, 5014)             # 50.14 um


class PackageTreeTest(unittest.TestCase):
    def test_self_test_passes(self):
        self.assertEqual(package_tree.self_test(io.StringIO()), 0)

    def test_registered(self):
        self.assertIn("package-tree", COMPARATORS)
        self.assertIn("package-tree", PAIRWISE)
        self.assertIn("program-verdicts", COMPARATORS)

    def test_compare_bytes_names_the_paths(self):
        exp = package_tree.LISTING_PAIRS[0][1]
        act = exp.replace(exp.splitlines()[0], b"0" * 64 + b"  gds/top.gds")
        result = compare_bytes(exp, act, "package-tree")
        self.assertFalse(result.equal)
        self.assertEqual(result.detail, "changed gds/top.gds")

    def test_listing_is_sha256sum_format(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "b").mkdir()
            (root / "b" / "x").write_bytes(b"x")
            (root / "a.txt").write_bytes(b"")
            lines = package_tree.listing(root).decode().splitlines()
        self.assertEqual([line.split("  ")[1] for line in lines], ["a.txt", "b/x"])
        self.assertTrue(lines[0].startswith("e3b0c44298fc1c14"))


class DriverTest(unittest.TestCase):
    PRECHECK = "\n".join([
        "def main():",
        '    yaml_data = yaml.safe_load(open(yaml_file))',
        shuttle_validate.SELECTION_START,
        '    tiles = project_cfg.get("tiles", "1x1")',
        '    template_def = f"../tech/{tech}/def/tt_block_{tiles}_pg.def"',
        shuttle_validate.SELECTION_END,
        "    return template_def",
    ])

    def test_selection_block_is_the_programs_lines(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "precheck.py"
            path.write_text(self.PRECHECK, encoding="utf-8")
            block = shuttle_validate.selection_block(path)
            path.write_text("def main():\n    pass\n", encoding="utf-8")
            with self.assertRaises(shuttle_validate.CaptureError):
                shuttle_validate.selection_block(path)
        self.assertTrue(block.startswith('project_cfg = yaml_data.get("project", {})\n'))
        self.assertNotIn("logging.info", block)

    def test_tt_results_normalised_in_order(self):
        xml = ('<testsuites><testsuite name="Tiny Tapeout Prechecks"><testcase name="Magic DRC" time="3.2"/>'
               '<testcase name="Pin check" time="0.1"><error message="pin x missing">trace</error></testcase>'
               "</testsuite></testsuites>")
        self.assertEqual(shuttle_validate.normalise_tt_results(xml),
                         [{"check": "Magic DRC", "verdict": "pass"}, {"check": "Pin check", "verdict": "fail"}])

    def test_cf_project_normalised_in_order(self):
        text = ('{"precheck": {"checks": {"topcell_check": {"status": "pass", "duration_s": 1.2}, '
                '"gpio_defines": {"status": "fail", "details": "..."}}}}')
        self.assertEqual(shuttle_validate.normalise_cf_project(text),
                         [{"check": "topcell_check", "verdict": "pass"}, {"check": "gpio_defines", "verdict": "fail"}])

    def test_tree_listing_marks_directories(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "IHP__X" / "doc").mkdir(parents=True)
            (root / "IHP__X" / "doc" / "info.json").write_bytes(b"{}\n")
            listing = shuttle_validate.tree_listing(root).splitlines()
        self.assertEqual(listing[:2], ["d IHP__X/", "d IHP__X/doc/"])
        self.assertTrue(listing[2].startswith("f ") and listing[2].endswith(" IHP__X/doc/info.json"))

    def test_gds_hash_is_taken_after_the_mask(self):
        manifest = {"outputs": [{"path": "expected/magic/t.gds", "comparator": "stream-hierarchy",
                                 "masks": ["gds-mod-dates"]}]}
        gdsgen = shuttle_cases.lay.gdsgen

        def stream(modified: int) -> bytes:
            return gdsgen.library("t", [gdsgen.structure("t", [], created=0, modified=modified)], modified=modified)

        first, second = stream(1_000_000), stream(2_000_000)
        self.assertNotEqual(first, second)
        self.assertEqual(shuttle_validate.masked_sha256(manifest, "magic/t.gds", first),
                         shuttle_validate.masked_sha256(manifest, "magic/t.gds", second))
        self.assertNotEqual(shuttle_validate.masked_sha256({}, "magic/t.gds", first),
                            shuttle_validate.masked_sha256({}, "magic/t.gds", second))

    def test_def_head_keeps_the_statements_through_diearea(self):
        text = "VERSION 5.8 ;\nDESIGN t ;\nDIEAREA ( 0 0 ) ( 161000 111520 ) ;\nPINS 1 ;\nEND PINS\nEND DESIGN\n"
        self.assertEqual(shuttle_validate.def_head(text),
                         "VERSION 5.8 ;\nDESIGN t ;\nDIEAREA ( 0 0 ) ( 161000 111520 ) ;\nEND DESIGN\n")
        with self.assertRaises(shuttle_validate.CaptureError):
            shuttle_validate.def_head("VERSION 5.8 ;\n")

    def test_validate_reports_not_run_without_tools(self):
        entry = shuttle_validate.validate_pending("gf180mcu-precheck")(Path("."), Path("."), "gf180mcuD")
        self.assertEqual(entry[0]["verdict"], "not-run")


class ProgramPinsTest(unittest.TestCase):
    """pins.toml [program_tools.*] and the program-tool stage of the Containerfile agree (task 5.1)."""

    def test_full_shas_licences_and_containerfile_args(self):
        args = dict(re.findall(r"^ARG (\w+)=(\S+)$", CONTAINERFILE.read_text(encoding="utf-8"), re.MULTILINE))
        tools = load_pins()["program_tools"]
        self.assertEqual(sorted(tools), ["caravel_golden", "cf_precheck", "gf180mcu_precheck",
                                         "gf180mcu_project_template", "open_silicon_mpw", "tt_support_tools",
                                         "ttsky_verilog_template"])
        for name, pin in tools.items():
            with self.subTest(tool=name):
                self.assertRegex(pin["commit"], FULL_SHA)
                self.assertEqual(pin["licence"], "Apache-2.0")
                self.assertEqual(args[f"{name.upper()}_COMMIT"], pin["commit"])
                self.assertEqual(args[f"{name.upper()}_REPO"], pin["repo"])
        self.assertEqual(args["WITH_PROGRAM_TOOLS"], "0")

    def test_precheck_python_pins(self):
        """Q-TAPEOUT-101 (a), task 8.6: the pinned CPython 3.12 and the cf-precheck requirements."""
        text = CONTAINERFILE.read_text(encoding="utf-8")
        args = dict(re.findall(r"^ARG (\w+)=(\S+)$", text, re.MULTILINE))
        python = load_pins()["program_tools_python"]
        self.assertEqual(args["PYTHON312_URL"], python["url"])
        self.assertEqual(args["PYTHON312_SHA256"], python["sha256"])
        requirements = re.findall(r'^ARG CF_(?:SDIST_)?REQUIREMENTS="([^"]+)"$', text, re.MULTILINE)
        self.assertEqual(sorted(" ".join(requirements).split()), sorted(python["cf_requirements"]))

    def test_spec_pins_match(self):
        """The commits are the ones the spec's Purpose cites."""
        spec = shuttle_cases.SPEC.read_text(encoding="utf-8")
        tools = load_pins()["program_tools"]
        for name in ("tt_support_tools", "cf_precheck", "gf180mcu_precheck", "open_silicon_mpw",
                     "ttsky_verilog_template"):
            self.assertIn(tools[name]["commit"], spec, name)

    def test_workflow_job_builds_the_variant(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("  shuttle-validate:\n", text)
        self.assertIn("--build-arg WITH_PROGRAM_TOOLS=1", text)
        self.assertIn("tools/golden/shuttle_validate.py capture", text)


if __name__ == "__main__":
    unittest.main()
