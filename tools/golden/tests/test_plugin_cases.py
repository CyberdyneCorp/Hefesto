# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Tests of the PLUGIN golden authoring (m13-plugins tasks 11.1, 11.4): the committed cases equal a fresh
write, the case lists are design D22's R1 and R2 rows, and the Magic references follow the fixture algorithms."""
from __future__ import annotations

import sys
import tempfile
import tomllib
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE.parent / "authoring"))

import plugin_cases  # noqa: E402
from goldenlib.case import load_case  # noqa: E402


class GeneratedCases(unittest.TestCase):
    def test_committed_cases_match_a_fresh_write(self):
        self.assertEqual(plugin_cases.check(), [])

    def test_case_list_is_the_r1_row_of_design_d22(self):
        ids = [c.id for c in plugin_cases.magic_cases()] + [c.id for c in plugin_cases.hand_cases()]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(sorted(ids), sorted(plugin_cases.R1_IDS))
        self.assertEqual(len(ids), 38)

    def test_case_list_is_the_r2_row_of_design_d22(self):
        ids = [c.id for c in plugin_cases.magic_cases_r2()] + [c.id for c in plugin_cases.hand_cases_r2()]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(sorted(ids), sorted(plugin_cases.R2_IDS))
        self.assertEqual(len(ids), 17)
        self.assertFalse(set(ids) & set(plugin_cases.R1_IDS))

    def test_overlay_reference_is_the_save_without_overlay(self):
        case = plugin_cases.magic_cases_r2()[0]
        self.assertEqual(case.id, "PLUGIN-OVL-01")
        self.assertEqual([line for line in case.plugin if line != plugin_cases.DENSITY_ON], case.reference)
        self.assertEqual(case.outputs, ["top.mag"])
        self.assertIn("mag-timestamp", plugin_cases.magic_toml(case))

    def test_r2_cases_waiting_for_other_branches_say_so(self):
        # After the R2 integration only the desktop panel host's parts wait (round 3).
        pending = [c.id for c in plugin_cases.hand_cases_r2() if c.replayed_by.count("pending")]
        self.assertEqual(pending, ["PLUGIN-LIFE-02", "PLUGIN-UI-01"])
        for case in plugin_cases.hand_cases_r2():
            if case.id in pending:
                self.assertIn("round 3", case.replayed_by)

    def test_magic_cases_are_the_g1_references(self):
        self.assertEqual([c.id for c in plugin_cases.magic_cases()],
                         ["PLUGIN-CMD-01", "PLUGIN-CMD-02", "PLUGIN-IO-01", "PLUGIN-DB-02", "PLUGIN-CLI-01",
                          "PLUGIN-ARG-01"])

    def test_every_case_manifest_loads(self):
        for case_dir in sorted(plugin_cases.CASES.iterdir()):
            case = load_case(case_dir)
            self.assertEqual(case.area, "PLUGIN")
            self.assertTrue(case.requirements, case.id)

    def test_hand_cases_are_blocked_and_name_their_check(self):
        for case in [*plugin_cases.hand_cases(), *plugin_cases.hand_cases_r2()]:
            data = tomllib.loads(plugin_cases.hand_toml(case))
            self.assertIn("no Magic reference", data["capture_blocked"])
            self.assertTrue(data["hefesto"]["replayed_by"], case.id)
            self.assertTrue(case.expected, case.id)

    def test_magic_cases_load_the_plugin_from_input(self):
        for case in plugin_cases.all_magic_cases():
            args = case.hefesto_args()
            self.assertIn("{input}/plugins", args)
            self.assertIn("--developer-mode", args)
            self.assertEqual(args[args.index("--yes-permissions") + 1], case.perms)
            self.assertTrue(case.requires, case.id)

    def test_stitch_reference_follows_the_fixture(self):
        self.assertEqual(plugin_cases.stitch_step(0.34), 34)
        lines = plugin_cases.stitch_lines("metal1", 40)
        self.assertEqual(len(lines), 80)
        self.assertEqual(lines[:2], ["box 0i 0i 4i 4i", "paint metal1"])
        self.assertEqual(lines[-2:], ["box 1326i 0i 1330i 4i", "paint metal1"])

    def test_csv_reference_paints_each_row(self):
        self.assertEqual(plugin_cases.csv_lines()[:2], ["box 0i 0i 10i 10i", "paint polysilicon"])
        self.assertTrue(plugin_cases.CSV_TEXT.startswith("layer,x1,y1,x2,y2\n"))

    def test_stage_copies_the_installed_form(self):
        with tempfile.TemporaryDirectory() as tmp:
            staging, cases = Path(tmp) / "staging", Path(tmp) / "cases"
            plugin_cases.write_all(cases)
            for plugin in (plugin_cases.VIAFIX, plugin_cases.RECTCSV, plugin_cases.DENSITY):
                (staging / plugin / "1.0.0").mkdir(parents=True)
                (staging / plugin / "1.0.0" / "plugin.json").write_text("{}\n", encoding="utf-8")
            staged = plugin_cases.stage(staging, cases)
            self.assertEqual(len(staged), 7)
            self.assertTrue((cases / "PLUGIN-IO-01/input/plugins" / plugin_cases.RECTCSV / "1.0.0/plugin.json").is_file())
            self.assertEqual(plugin_cases.check(cases), [], "staged plugins are not generated files")

    def test_stage_takes_plugins_from_several_roots(self):
        with tempfile.TemporaryDirectory() as tmp:
            samples, fixture, cases = Path(tmp) / "samples", Path(tmp) / "viafix", Path(tmp) / "cases"
            for case in plugin_cases.all_magic_cases():
                for plugin in case.plugins:
                    root = fixture if plugin == plugin_cases.VIAFIX else samples
                    (root / plugin / "1.0.0").mkdir(parents=True, exist_ok=True)
                    (root / plugin / "1.0.0" / "plugin.json").write_text("{}")
            staged = plugin_cases.stage([samples, fixture], cases)
            self.assertEqual(len(staged), 7)
            for case in plugin_cases.all_magic_cases():
                for plugin in case.plugins:
                    self.assertTrue((cases / case.id / "input" / "plugins" / plugin / "1.0.0" / "plugin.json").is_file())

    def test_stage_refuses_a_missing_plugin(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(FileNotFoundError):
                plugin_cases.stage(Path(tmp) / "none", Path(tmp) / "cases")

    def test_stage_if_built_skips_only_the_case_missing_a_plugin(self):
        # Regression: a missing plugin used to stop --stage --if-built before the later cases were staged.
        with tempfile.TemporaryDirectory() as tmp:
            staging, cases = Path(tmp) / "staging", Path(tmp) / "cases"
            for plugin in (plugin_cases.VIAFIX, plugin_cases.DENSITY):
                (staging / plugin / "1.0.0").mkdir(parents=True)
                (staging / plugin / "1.0.0" / "plugin.json").write_text("{}")
            staged = [p.name for p in plugin_cases.stage(staging, cases, if_built=True)]
            self.assertNotIn("PLUGIN-IO-01", staged)
            self.assertIn("PLUGIN-OVL-01", staged)
            self.assertIn("PLUGIN-ARG-01", staged)
            self.assertEqual(len(staged), 6)


if __name__ == "__main__":
    unittest.main()
