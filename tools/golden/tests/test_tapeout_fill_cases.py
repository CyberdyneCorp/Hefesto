# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The TAPEOUT fill and density cases (authoring/tapeout_fill_cases.py), the KLayout deck harness
(authoring/tapeout_fill_klayout.py), the [pdk_scripts.*] pins and their image fetch (m13-tapeout-fill
tasks 4.1, 4.2, 4.4; design D16).

cap:hefesto-testing-strategy req:Golden compatibility suite
cap:tapeout-fill-and-density req:sky130 stepped density check
"""
from __future__ import annotations

import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN / "authoring"))
sys.path.insert(0, str(GOLDEN / "container"))
sys.path.insert(0, str(GOLDEN))

import fetch_pdk_scripts  # noqa: E402
import tapeout_fill_cases as cases  # noqa: E402
import tapeout_fill_klayout as harness  # noqa: E402
from compare import COMPARATORS  # noqa: E402
from goldenlib import gds  # noqa: E402
from goldenlib.case import load_case  # noqa: E402
from goldenlib.pins import load_pins  # noqa: E402

# design D1 gate G1 and task 4.4: what is captured from a reference tool now, and what is wired for replay.
CAPTURED = {"TAPEOUT-FILL-01", "TAPEOUT-FILL-02", "TAPEOUT-FILL-03", "TAPEOUT-FILL-04", "TAPEOUT-FILL-05",
            "TAPEOUT-FILL-06", "TAPEOUT-FILL-08", *(f"TAPEOUT-FILL-DEN-0{i}" for i in range(1, 8)),
            "TAPEOUT-FILL-DEN-10"}
WIRED = {"TAPEOUT-FILL-07", "TAPEOUT-FILL-09", "TAPEOUT-FILL-10", "TAPEOUT-FILL-11", "TAPEOUT-FILL-DEN-08",
         "TAPEOUT-FILL-DEN-09"}


def inventory_ids() -> list[str]:
    text = (REPO / "tests" / "golden" / "TAPEOUT" / "CASES.md").read_text(encoding="utf-8")
    return re.findall(r"^\| (TAPEOUT-FILL-[A-Z0-9-]+) \|", text, re.MULTILINE)


def spec_headings() -> set[str]:
    text = (REPO / "openspec" / "specs" / cases.CAPABILITY / "spec.md").read_text(encoding="utf-8")
    return set(re.findall(r"^### Requirement: (.+?)\s*$", text, re.MULTILINE))


def structures(data: bytes) -> dict[str, list]:
    """Each structure's elements as (kind, layer, datatype, xy) of a GDS written by gdsgen."""
    out, current, element = {}, None, {}
    for record in gds.records(data):
        name, values = record.name, record.values()
        if name == "STRNAME":
            current = values[0] if isinstance(values[0], str) else values[0].decode()
            out[current] = []
        elif name in ("BOUNDARY", "SREF"):
            element = {"kind": name}
        elif name in ("LAYER", "DATATYPE", "XY", "SNAME"):
            element[name] = values
        elif name == "ENDEL":
            out[current].append(element)
    return out


def area_um2(elements: list, layer: tuple[int, int]) -> float:
    total = 0.0
    for element in elements:
        if element.get("LAYER") == (layer[0],) and element.get("DATATYPE") == (layer[1],):
            xs, ys = element["XY"][0::2], element["XY"][1::2]
            total += (max(xs) - min(xs)) * (max(ys) - min(ys)) / 1e6
    return total


class InventoryTest(unittest.TestCase):
    def test_every_row_is_authored_once(self):
        self.assertEqual(sorted(cases.case_ids()), sorted(inventory_ids()))
        self.assertEqual(len(cases.case_ids()), 21)

    def test_captured_and_wired_sets(self):
        self.assertEqual(set(cases.capturable()), CAPTURED)
        self.assertEqual({c.id for c in cases.all_cases() if c.capture_blocked}, WIRED)

    def test_requirements_are_headings(self):
        headings = spec_headings()
        for case in [*cases.all_cases(), *cases.tcl_specs()]:
            with self.subTest(case=case.id):
                self.assertTrue(case.requirements)
                self.assertLessEqual(set(case.requirements), headings)

    def test_committed_cases_are_what_the_script_writes(self):
        self.assertEqual(cases.check(), [])

    def test_tcl_gds_outputs_mask_the_modification_dates(self):
        # The cross-platform determinism job compares replay outputs byte for byte after their masks;
        # `gds datestamp 0` leaves the run's modification dates in BGNLIB and BGNSTR.
        for spec in cases.tcl_specs():
            for source in spec.outputs:
                if source.endswith(".gds"):
                    with self.subTest(case=spec.id, output=source):
                        self.assertIn("gds-mod-dates", spec.output_masks.get(source, []))

    def test_committed_deviation_block_is_current(self):
        text = cases.DEVIATIONS.read_text(encoding="utf-8")
        self.assertIn(cases.deviation_block(), text)

    def test_every_captured_case_replays_or_is_deferred(self):
        deferred = {c.id for c in cases.deferred_cases()}
        self.assertLessEqual(cases.REPLAYED, CAPTURED)
        self.assertEqual(deferred | cases.REPLAYED, CAPTURED)
        self.assertFalse(deferred & cases.REPLAYED)

    def test_manifests_validate_with_the_comparators(self):
        for case_id in cases.case_ids():
            with self.subTest(case=case_id):
                case = load_case(cases.CASES_DIR / case_id, COMPARATORS)
                self.assertEqual(case.capability, cases.CAPABILITY)

    def test_binary_inputs_stay_under_64_kb(self):
        for path in cases.CASES_DIR.glob("TAPEOUT-FILL-*/input/*.gds"):
            with self.subTest(path=path.name):
                self.assertLess(path.stat().st_size, 64 * 1024)


class LayoutTest(unittest.TestCase):
    def test_caravel_like_chip_has_one_hole_per_tile(self):
        holes = cases.tile_holes((0.0, 0.0, 2920.0, 3520.0))
        self.assertEqual(len(holes), 30)  # spec "Tile count and names": 5 x 6 tiles
        last = holes[-1]  # tile (4, 5): 120 x 20 um, the hole at its middle
        self.assertEqual(last, (2856.0, 3506.0, 2864.0, 3514.0))

    def test_blocked_chip_leaves_the_holes_free(self):
        hole = (100.0, 100.0, 112.0, 112.0)
        top = structures(cases.blocked_chip("chip", (0.0, 0.0, 700.0, 700.0), [hole]))["chip"]
        for layer in cases.SKY_BLOCKS:
            self.assertAlmostEqual(area_um2(top, layer), 700.0 * 700.0 - 144.0)
        self.assertAlmostEqual(area_um2(top, cases.SKY_BOUND), 700.0 * 700.0)

    def test_offset_chip_keeps_its_origin(self):
        top = structures(cases.caravel_like((100.0, 100.0)))["chip"]
        bound = next(e for e in top if e.get("LAYER") == (235,))
        self.assertEqual((min(bound["XY"][0::2]), min(bound["XY"][1::2])), (100_000, 100_000))

    def test_uniform_density_tiles(self):
        top = structures(cases.density_chip(700.0, 700.0, cases.uniform))["chip"]
        for layer, fraction in cases.UNIFORM.items():
            self.assertAlmostEqual(area_um2(top, cases.SKY_DRAWN[layer]) / 490000.0, fraction, places=3)

    def test_every_tile_spans_its_whole_width(self):
        """check_density.py measures a tile over its content's bbox: a left and a right strip in each."""
        for _tx, _ty, tile in cases.tiles(735.0, 700.0):
            left = any(r[0] == tile[0] for layer in ("LI1", "MET2") for r in cases.strips(tile, 0.3, layer))
            right = any(r[2] == tile[2] for layer in ("MET1", "MET3") for r in cases.strips(tile, 0.3, layer))
            self.assertTrue(left and right)

    def test_sparse_oracle(self):
        """Q-TAPEOUT-5: the reference counts tile (3, 3) as full MET1 coverage; the true window does not."""
        oracle = cases.sparse_oracle()
        self.assertEqual(oracle["reference_text"], "0.505")
        self.assertAlmostEqual(oracle["true_value"], (99 * 0.5 * 4900 + 100) / 490000)
        self.assertTrue(oracle["flagged"])

    def test_vendor_gds_range_is_its_structure(self):
        data, start, end = cases.vendor_gds()
        names = [r.name for r in gds.records(data[start:end])]
        self.assertEqual(names[0], "BGNSTR")
        self.assertEqual(names[-1], "ENDSTR")

    def test_gf_steps_cover_0_to_100_percent(self):
        tops = structures(cases.gf_density_tops())
        self.assertEqual(len(tops), 101)
        self.assertEqual(area_um2(tops["den_000"], cases.GF_DENSITY["Metal1"]), 0.0)
        self.assertAlmostEqual(area_um2(tops["den_025"], cases.GF_DENSITY["COMP"]) / 1e6, 0.25)
        self.assertAlmostEqual(area_um2(tops["den_100"], cases.GF_BOUNDARY) / 1e6, 1.0)

    def test_precheck_chip_overlap(self):
        top = structures(cases.precheck_chip())["chip"]
        unmerged = area_um2(top, cases.SKY_DRAWN["MET2"]) + area_um2(top, cases.SKY_MET2FILL)
        self.assertAlmostEqual(unmerged / 1e6, cases.PRECHECK_ORACLE["m2.pd.1d"]["unmerged"])


LYRDB = """<?xml version="1.0" encoding="utf-8"?>
<report-database>
 <categories>
  <category><name>'AFil.g2'</name><description>Min. Activ coverage</description><categories/></category>
  <category><name>'M1.k'</name><description>Max. global Metal1</description><categories/></category>
 </categories>
 <items>
  <item><category>'AFil.g2'</category><cell>chip</cell><values>
   <value>polygon: (400,0;400,800;1200,800;1200,0)</value>
   <value>text: 'Local Density Window Violation'</value>
   <value>text: 'window_bbox_um    : (400.000,0.000) - (1200.000,800.000)'</value>
   <value>text: 'ratio_percent     : 12.500'</value>
  </values></item>
  <item><category>'AFil.g2'</category><cell>chip</cell><values>
   <value>polygon: (0,0;0,800;800,800;800,0)</value>
   <value>text: 'window_bbox_um    : (0.000,0.000) - (800.000,800.000)'</value>
   <value>text: 'ratio_percent     : 10.000'</value>
  </values></item>
  <item><category>'M1.k'</category><cell>chip</cell><values>
   <value>polygon: (0,0;0,1000;1000,1000;1000,0)</value>
   <value>text: 'Global Density Violation'</value>
   <value>text: 'ratio_percent     : 80.000'</value>
  </values></item>
 </items>
</report-database>
"""
CONSOLE = ("2026-12-02: Memory Usage (1K) : Executing rule AFil.g\n"
           "2026-12-02: Memory Usage (1K) : Executing rule AFil.g2\n"
           "2026-12-02: Memory Usage (1K) : Executing rule M1.k\n"
           "2026-12-02: Memory Usage (1K) : Executing rule M1.4\n"
           "2026-12-02: Memory Usage (1K) : Metal1 ratio: 25.0 %\n"
           "li1_ca_density is 0.7\nm2_ca_density is 0.35\n")


class HarnessTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.report = self.tmp / "chip.lyrdb"
        self.report.write_text(LYRDB, encoding="utf-8")

    def test_ihp_projection(self):
        rules = harness.projection("ihp", CONSOLE, self.report)
        self.assertEqual([r["id"] for r in rules], ["AFil.g", "AFil.g2", "M1.k", "M1.4"])
        self.assertEqual(rules[0], {"id": "AFil.g", "pass": True})
        self.assertEqual(rules[1]["failing_windows"], [
            {"origin": [0.0, 0.0], "size": [800.0, 800.0], "value": 0.1},
            {"origin": [400.0, 0.0], "size": [800.0, 800.0], "value": 0.125}])
        self.assertEqual(rules[2], {"id": "M1.k", "value": 0.8, "pass": False})

    def test_mpw_projection(self):
        rules = harness.projection("mpw-precheck", CONSOLE, self.report)
        self.assertEqual(rules, [{"id": "li1.pd.1d", "value": 0.3, "pass": True},
                                 {"id": "m2.pd.1d", "value": 0.65, "pass": True}])

    def test_rule_observations_give_scope_and_bound(self):
        observations = harness.RuleObservations()
        extent = (0.0, 0.0, 1000.0, 1000.0)
        for density in (0.24, 0.25, 0.30):
            text = LYRDB if density < 0.25 else LYRDB.replace("'M1.k'</category>", "'other'</category>")
            self.report.write_text(text, encoding="utf-8")
            observations.add(density, CONSOLE, self.report, extent)
        rule = observations.rule("M1.k")
        self.assertEqual((rule["scope"], rule["min"]), ("global", 0.25))
        self.assertEqual(rule["deck"]["fired_at"], [0.24])
        self.assertEqual(observations.rule("AFil.g2")["scope"], "region")
        self.assertEqual(observations.rule("M1.4")["deck"]["layer"], "Metal1")

    def test_bound_inference(self):
        self.assertEqual(harness._bound([0.0, 0.1], [0.3, 0.5]), {"min": 0.3})
        self.assertEqual(harness._bound([0.71, 0.9], [0.5, 0.7]), {"max": 0.7})
        self.assertEqual(harness._bound([0.1, 0.9], [0.5]), {})
        self.assertEqual(harness._bound([], [0.5]), {})

    def test_klayout_argv(self):
        argv = harness.klayout_argv("gf180mcu", "input/steps.gds", "den_025", "den_025.lyrdb")
        self.assertEqual(argv[:4], ["klayout", "-b", "-r", "/opt/ref/share/pdk_scripts/gf180mcu_fd_pv/klayout/drc/"
                                    "gf180mcu.drc"])
        self.assertIn("topcell=den_025", argv)
        self.assertIn("decks=density", argv)

    def test_copied_harness_is_current(self):
        for path in cases.CASES_DIR.glob("TAPEOUT-FILL-*/input/klayout_density.py"):
            self.assertEqual(path.read_text(encoding="utf-8"), cases.HARNESS.read_text(encoding="utf-8"))


class PinsTest(unittest.TestCase):
    def test_pdk_scripts_pins(self):
        pins = load_pins()["pdk_scripts"]
        self.assertEqual(pins["open_pdks"]["commit"], "c6df28c1fccb05c286aa0a15e9c4c7dcd8502607")
        self.assertEqual(pins["mpw_precheck"]["commit"], "0941bdc1b62b5c3f99c8683bd11199d330af2ef3")
        for name, pin in pins.items():
            with self.subTest(pin=name):
                self.assertRegex(pin["commit"], r"^[0-9a-f]{40}$")
                self.assertTrue(pin["repo"].startswith("https://"))
                self.assertEqual(pin["install"], f"/opt/ref/share/pdk_scripts/{name}")
                self.assertTrue(pin["paths"] and all(not p.startswith("/") and ".." not in p for p in pin["paths"]))
                for rel, digest in pin.get("sha256", {}).items():
                    # a listed file, or a file under a listed directory
                    self.assertTrue(any(rel == p or rel.startswith(p + "/") for p in pin["paths"]), rel)
                    self.assertRegex(digest, r"^[0-9a-f]{64}$")

    def test_harness_decks_are_pinned(self):
        pins = load_pins()["pdk_scripts"]
        for kind, (pin, rel, _) in harness.DECKS.items():
            with self.subTest(deck=kind):
                self.assertTrue(any(rel == p or rel.startswith(p + "/") for p in pins[pin]["paths"]))

    def test_containerfile_fetches_them(self):
        text = (GOLDEN / "container" / "Containerfile").read_text(encoding="utf-8")
        self.assertIn("COPY pins.toml container/fetch_pdk_scripts.py /opt/src/pdk_scripts/", text)
        self.assertIn("fetch_pdk_scripts.py /opt/src/pdk_scripts/pins.toml", text)

    @unittest.skipIf(shutil.which("git") is None, "git not installed")
    def test_fetch_checks_commit_and_hash(self):
        tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, tmp)
        repo = tmp / "repo"
        (repo / "a").mkdir(parents=True)
        (repo / "a" / "x.py").write_text("print(1)\n", encoding="utf-8")
        (repo / "b.txt").write_text("not fetched\n", encoding="utf-8")
        git = ["git", "-c", "user.name=t", "-c", "user.email=t@t", "-c", "init.defaultBranch=main"]
        subprocess.run([*git, "init", "-q", str(repo)], check=True)
        subprocess.run([*git, "-C", str(repo), "add", "."], check=True)
        subprocess.run([*git, "-C", str(repo), "commit", "-q", "-m", "x"], check=True)
        head = subprocess.run(["git", "-C", str(repo), "rev-parse", "HEAD"], capture_output=True, text=True,
                              check=True).stdout.strip()
        digest = "5ef0f3c6a42f5ab5e6c6c4f06c1b5b3a47b14e4ba78f2c3e7a7f4c1b0a3f9f1e"
        pin = {"repo": repo.as_uri(), "commit": head, "paths": ["a/x.py"], "install": str(tmp / "out"),
               "sha256": {"a/x.py": digest}}
        with self.assertRaisesRegex(fetch_pdk_scripts.FetchError, "SHA-256"):
            fetch_pdk_scripts.fetch("t", pin)
        import hashlib
        pin["sha256"] = {"a/x.py": hashlib.sha256(b"print(1)\n").hexdigest()}
        target = fetch_pdk_scripts.fetch("t", pin)
        self.assertEqual((target / "a" / "x.py").read_text(encoding="utf-8"), "print(1)\n")
        self.assertFalse((target / "b.txt").exists())
        self.assertEqual((target / "PIN").read_text(encoding="utf-8").split()[1], head)


class CiCaptureTest(unittest.TestCase):
    def test_to_capture_skips_blocked_and_captured(self):
        self.assertTrue(cases.to_capture(cases.CASES_DIR / "TAPEOUT-FILL-DEN-02")
                        or (cases.CASES_DIR / "TAPEOUT-FILL-DEN-02" / "expected").is_dir())
        self.assertFalse(cases.to_capture(cases.CASES_DIR / "TAPEOUT-FILL-07"))

    def test_dispatch_lists_the_capturable_cases(self):
        command = cases.dispatch_command()
        self.assertIn("-f mode=capture", command)
        self.assertEqual(command.count("tests/golden/TAPEOUT/cases/"), len(CAPTURED))

    def test_oracles_are_json(self):
        for path in cases.CASES_DIR.glob("TAPEOUT-FILL-*/input/oracle.json"):
            with self.subTest(path=path.parent.parent.name):
                self.assertIsInstance(json.loads(path.read_text(encoding="utf-8")), dict)


if __name__ == "__main__":
    unittest.main()
