# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Unit tests of tests/e2e/beta/run_beta.py (m9-lvs-simulation task 20.2)."""
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("run_beta", HERE.parent / "run_beta.py")
BETA = importlib.util.module_from_spec(SPEC)
sys.modules["run_beta"] = BETA
SPEC.loader.exec_module(BETA)


def touch(root: Path, rel: str) -> Path:
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("x", encoding="utf-8")
    return path


class EngineBin(unittest.TestCase):
    def test_engine_keeps_the_adapter_runpath_layout(self):
        # Regression (M9 R10): the adapter's Linux runpath is $ORIGIN/../../third_party/ngspice, so a copy
        # of the adapter in a flat <work>/bin could not load libngspice-hefesto (worker exit status 4).
        with tempfile.TemporaryDirectory() as tmp:
            build = Path(tmp) / "build"
            cli = touch(build, "src/cli/hefesto-cli")
            touch(build, "src/simd/hefesto-simd")
            touch(build, "src/simd/hefesto-ngspice-adapter.so")
            touch(build, "third_party/ngspice/libngspice-hefesto.so.47")
            work = Path(tmp) / "work"
            runner = BETA.engine_cli(str(cli), work)
            self.assertIsNotNone(runner)
            for name in ("hefesto-cli", "hefesto-simd", "hefesto-ngspice-adapter.so"):
                self.assertTrue((runner.parent / name).is_file(), name)
            runpath = runner.parent / ".." / ".." / "third_party" / "ngspice" / "libngspice-hefesto.so.47"
            self.assertTrue(runpath.is_file())

    def test_install_layout_keeps_the_library_beside_the_adapter(self):
        with tempfile.TemporaryDirectory() as tmp:
            prefix = Path(tmp) / "prefix"
            cli = touch(prefix, "bin/hefesto-cli")
            touch(prefix, "bin/hefesto-simd")
            touch(prefix, "lib/hefesto-ngspice-adapter.so")
            touch(prefix, "lib/libngspice-hefesto.so.47")
            runner = BETA.engine_cli(str(cli), Path(tmp) / "work")
            self.assertTrue((runner.parent / "libngspice-hefesto.so.47").is_file())

    def test_no_engine_no_bin(self):
        with tempfile.TemporaryDirectory() as tmp:
            cli = touch(Path(tmp) / "build", "src/cli/hefesto-cli")
            self.assertIsNone(BETA.engine_cli(str(cli), Path(tmp) / "work"))


if __name__ == "__main__":
    unittest.main()


class SchematicProbe(unittest.TestCase):
    SCH = "v {xschem version=3.4.5}\nC {nfet.sym} 0 0 0 0 {name=M1 lab=x}\nC {lab_pin.sym} 0 0 0 0 {name=p1 lab=Y}\n" \
          "C {res.sym} 0 0 0 0 {name=R1}\n"

    def check(self, place: str) -> list[str]:
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "beta_inv.sch").write_text(self.SCH, encoding="utf-8")
            return BETA.check_schematic_probe(Path(tmp), f"BETA probe2 {place}\n")

    def test_missing_schematic_place_fails_now_the_gap_is_closed(self):
        # M9 R10: `lvs probe net 2 Y` gives the schematic place of an in-memory .sch, so no place fails.
        self.assertFalse(BETA.SCHEMATIC_PROBE_KNOWN_GAP)
        self.assertEqual(self.check("{layout beta_inv 0 0}"), ["lvs probe net 2 Y gave no schematic place"])

    def test_device_with_a_pin_on_the_net_is_accepted(self):
        self.assertEqual(self.check("{schematic beta_inv.sch instance 0}"), [])

    def test_label_of_the_net_is_accepted(self):
        self.assertEqual(self.check("{schematic beta_inv.sch instance 1}"), [])

    def test_other_instance_fails(self):
        self.assertEqual(len(self.check("{schematic beta_inv.sch instance 2}")), 1)


class BrokenSchematic(unittest.TestCase):
    """lvs-broken-sch (task 20.2): the schematic half of the broken-variant cross-probe."""
    PARAMS = "set NMOS_MODEL sg13_lv_nmos\nset PMOS_MODEL sg13_lv_pmos\n"
    SCH = "v {xschem version=3.4.5}\nC {nmos.sym} 0 0 0 0 {name=M1}\nC {pmos.sym} 0 0 0 0 {name=M2}\n" \
          "C {lab_pin.sym} 0 0 0 0 {name=p1 lab=Y}\n"

    def test_netlist_with_the_cut_passes(self):
        text = "XM1 Y A VSS VSS sg13_lv_nmos w=0.74u\nXM2 Y_CUT A VDD VDD sg13_lv_pmos w=1.12u\n"
        self.assertEqual(BETA.check_broken_netlist(text, self.PARAMS), [])

    def test_netlist_without_the_cut_fails(self):
        text = "XM1 Y A VSS VSS sg13_lv_nmos w=0.74u\nXM2 Y A VDD VDD sg13_lv_pmos w=1.12u\n"
        self.assertEqual(len(BETA.check_broken_netlist(text, self.PARAMS)), 1)

    def check(self, place: str) -> list[str]:
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "broken").mkdir()
            (Path(tmp) / BETA.BROKEN_SCH).write_text(self.SCH, encoding="utf-8")
            return BETA.check_schematic_probe(Path(tmp), f"BETA probe2 {place}\n", BETA.BROKEN_SCH,
                                              BETA.BROKEN_SCH_DEVICES)

    def test_probe_on_the_nfet_or_a_label_of_y_passes(self):
        self.assertEqual(self.check("{schematic /w/broken/beta_inv.sch instance 0}"), [])
        self.assertEqual(self.check("{schematic /w/broken/beta_inv.sch instance 2}"), [])

    def test_probe_on_the_cut_pfet_fails(self):
        self.assertEqual(len(self.check("{schematic /w/broken/beta_inv.sch instance 1}")), 1)

    def test_probe_in_the_clean_schematic_fails(self):
        self.assertEqual(len(self.check("{schematic /w/beta_inv.sch instance 0}")), 1)


class PdkCellCrossCheck(unittest.TestCase):
    """lvs-pdkcell (task 20.2): the IHP sg13g2_inv_1.sch cross-check."""

    def test_only_ihp(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(BETA.lvs_pdkcell_step("cli", Path(tmp), "sky130", Path(tmp)), 1)

    def test_skips_without_the_set(self):
        with tempfile.TemporaryDirectory() as tmp:
            touch(Path(tmp), "scripts/fetch_pdk.py").write_text('IHP_PIN = "5e6d592e"\n', encoding="utf-8")
            self.assertEqual(BETA.lvs_pdkcell_step("cli", Path(tmp), "ihp", Path(tmp)), BETA.SKIP)

    def test_the_cell_path_is_in_the_pinned_set(self):
        self.assertTrue(BETA.PDK_CELL_SCHEMATIC.startswith("ihp-sg13g2/libs.ref/sg13g2_stdcell/sch/xschem/"))


class PdkCellComparison(unittest.TestCase):
    """check_pdkcell: only the supplies sg13g2_inv_1.sch labels instead of declaring as pins may differ."""
    HEAD = "Netlists match uniquely with port errors.\n\nSubcircuit pins:\n" \
           "Circuit 1: beta_inv            |Circuit 2: sg13g2_inv_1\n--------------|--------------\n"
    TAIL = "--------------------------------\nFinal result: Top level cell failed pin matching.\n"
    CLEAN = '[{"name": ["beta_inv", "sg13g2_inv_1"], "badnets": [], "badelements": []}]'

    def check(self, rows: str, comp_json: str = CLEAN) -> list[str]:
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "comp.out").write_text(self.HEAD + rows + self.TAIL, encoding="utf-8")
            (Path(tmp) / "comp.json").write_text(comp_json, encoding="utf-8")
            return BETA.check_pdkcell(Path(tmp))

    def test_supplies_as_labelled_nodes_pass(self):
        rows = "A   |A\nY   |Y\nVDD |(no pin, node is VDD)\nVSS |(no pin, node is VSS)\n"
        self.assertEqual(self.check(rows), [])

    def test_a_signal_pin_missing_fails(self):
        rows = "A   |(no pin, node is A)\nY   |Y\n"
        self.assertEqual(len(self.check(rows)), 1)

    def test_bad_nets_fail(self):
        bad = '[{"name": ["beta_inv", "sg13g2_inv_1"], "badnets": [["Y"]], "badelements": []}]'
        self.assertEqual(len(self.check("A |A\n", bad)), 1)

    def test_no_match_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "comp.out").write_text("Netlists do not match.\n", encoding="utf-8")
            (Path(tmp) / "comp.json").write_text(self.CLEAN, encoding="utf-8")
            self.assertEqual(BETA.check_pdkcell(Path(tmp)), ["comp.out has no `Netlists match uniquely`"])
