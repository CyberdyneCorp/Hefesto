# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The live cases' tools of the librelane-fixtures job (openspec/changes/m10-digital-flow task 6.5; live.py): the PDK
store layout, the ldo cell, the DF-MS-09 design variant and the two checks, on hand-made folders. Nothing here runs
LibreLane, Docker or hefesto-cli.

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN / "librelane_fixtures"))

import live  # noqa: E402

FIXTURE_SPM = REPO / "tests/golden/DIGITAL/fixtures/librelane-3.0.17/sky130A/spm/runs/fixture/final"
VERILOG = """module SPM_example #(
    parameter BITS = 32
)(
`ifdef USE_POWER_PINS
    inout vccd1,
`endif
    input wb_clk_i,
    input wb_rst_i
);
    assign x = 1;
endmodule
"""
PIN = {"pdk": {"family": "sky130", "variant": "sky130A", "release": "sky130-8afc8346a57fe1ab7934ba5a6056ea8b43078e71"}}


def write_run(run: Path, status: str, metrics: str, def_text: str = "") -> None:
    (run / "final" / "def").mkdir(parents=True, exist_ok=True)
    (run / "hefesto-run.json").write_text(json.dumps({"schema": 1, "status": status}))
    (run / "final" / "metrics.json").write_text(metrics)
    (run / "final" / "def" / "SPM_example.def").write_text(def_text)


class LiveTest(unittest.TestCase):
    def test_pdk_store_layout_is_idempotent(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "sky130A" / "libs.ref" / "sky130_fd_sc_hd").mkdir(parents=True)
            for _ in range(2):
                target = live.hefesto_pdk(root, PIN)
            self.assertEqual(target, root / "ciel/sky130/versions/8afc8346a57fe1ab7934ba5a6056ea8b43078e71/sky130A")
            self.assertTrue((root / "sky130A").is_symlink())
            self.assertFalse(os.path.isabs(os.readlink(root / "sky130A")))
            self.assertTrue((root / "sky130A" / "libs.ref" / "sky130_fd_sc_hd").is_dir())
            self.assertEqual((root / "ciel/sky130/current").read_text(), "8afc8346a57fe1ab7934ba5a6056ea8b43078e71\n")

    def test_copy_design_of_a_read_only_example_is_writable(self):
        # Regression (golden-capture run 49697798550): the examples copied out of the image's Nix store are
        # read-only, so hefesto-cli could not create .hefesto/runs/live and ms09-variant could not add ldo/.
        with tempfile.TemporaryDirectory() as tmp:
            source, target = Path(tmp) / "spm", Path(tmp) / "live" / "spm"
            (source / "src").mkdir(parents=True)
            (source / "runs" / "fixture").mkdir(parents=True)
            (source / ".hefesto").mkdir()
            (source / "config.yaml").write_text("DESIGN_NAME: spm\n", encoding="ascii")
            (source / "config-tut.json").write_text("{}\n", encoding="ascii")
            (source / "src" / "spm.v").write_text("module spm; endmodule\n", encoding="ascii")
            for path in (source / "src" / "spm.v", source / "config.yaml", source / "src", source):
                path.chmod(0o555 if path.is_dir() else 0o444)
            try:
                self.assertEqual(live.main(["copy-design", str(source), str(target), "--exclude", "config-tut.json"]),
                                 0)
            finally:
                for path in (source, source / "src"):
                    path.chmod(0o755)
            self.assertEqual(sorted(p.relative_to(target).as_posix() for p in target.rglob("*")),
                             ["config.yaml", "src", "src/spm.v"])
            (target / ".hefesto" / "runs" / "live").mkdir(parents=True)
            (target / "src" / "spm.v").write_text("module spm(); endmodule\n", encoding="ascii")
            (target / "ldo").mkdir()

    def test_ldo_cell_and_technology(self):
        with tempfile.TemporaryDirectory() as tmp:
            variant = Path(tmp) / "sky130A"
            (variant / "libs.tech" / "magic").mkdir(parents=True)
            (variant / "libs.tech" / "magic" / "sky130A.tech").write_text("tech\n")
            live.ldo_cell(Path(tmp) / "out", variant)
            mag = (Path(tmp) / "out" / "ldo.mag").read_text()
            self.assertIn("magscale 1 2", mag)
            self.assertIn("port 1 nsew signal input", mag)
            self.assertTrue((Path(tmp) / "out" / "sky130A.tech").is_file())

    def test_ms09_variant(self):
        with tempfile.TemporaryDirectory() as tmp:
            design, package = Path(tmp) / "design", Path(tmp) / "pkg" / "ldo"
            design.mkdir()
            (package / "gds").mkdir(parents=True)
            (design / "config.json").write_text(json.dumps({"DESIGN_NAME": "SPM_example"}))
            (design / "SPM_example.v").write_text(VERILOG)
            (package / "macro.json").write_text(json.dumps({"ldo": {"gds": ["dir::gds/ldo.gds"],
                                                                     "lef": ["dir::lef/ldo.lef"]}}))
            live.ms09_variant(design, package)
            config = json.loads((design / "config.json").read_text())
            self.assertEqual(config["MACROS"]["ldo"]["gds"], ["dir::ldo/gds/ldo.gds"])
            self.assertEqual(config["MACROS"]["ldo"]["instances"],
                             {"u_ldo": {"location": [400, 400], "orientation": "N"}})
            # Regression (golden-capture run 49732149068): Checker.DisconnectedPins stopped the flow on the ldo
            # instance, which has no power pins.
            self.assertEqual(config["IGNORE_DISCONNECTED_MODULES"], ["ldo"])
            live.ms09_variant(design, package)
            self.assertEqual(json.loads((design / "config.json").read_text())["IGNORE_DISCONNECTED_MODULES"], ["ldo"])
            verilog = (design / "SPM_example.v").read_text()
            self.assertIn("output ldo_vout,\n    input wb_clk_i,", verilog)
            self.assertLess(verilog.index("\n);"), verilog.index("ldo u_ldo (.en(wb_rst_i), .vout(ldo_vout));"))
            self.assertTrue((design / "ldo" / "macro.json").is_file())

    def test_run15_against_the_fixture(self):
        fixture = FIXTURE_SPM.joinpath("metrics.json").read_text()
        with tempfile.TemporaryDirectory() as tmp:
            run = Path(tmp) / "run"
            write_run(run, "succeeded", fixture)
            self.assertTrue(live.check_run15(run, FIXTURE_SPM)["pass"])
            write_run(run, "failed", fixture)
            self.assertFalse(live.check_run15(run, FIXTURE_SPM)["pass"])
            changed = json.loads(fixture)
            key = next(k for k, v in changed.items() if isinstance(v, (int, float)) and v not in (0, 1))
            changed[key] = changed[key] * 1.5 + 1
            write_run(run, "succeeded", json.dumps(changed, indent=4))
            result = live.check_run15(run, FIXTURE_SPM)
            self.assertFalse(result["pass"])
            self.assertIn(key, result["difference"])

    def test_ms09_metrics_and_placement(self):
        clean = json.dumps({"magic__drc_error__count": 0, "design__lvs_error__count": 0})
        with tempfile.TemporaryDirectory() as tmp:
            run = Path(tmp) / "run"
            write_run(run, "succeeded", clean, "COMPONENTS 1 ;\n- u_ldo ldo + FIXED ( 400000 400000 ) N ;\n")
            self.assertTrue(live.check_ms09(run)["pass"])
            write_run(run, "succeeded", clean, "COMPONENTS 0 ;\n")
            self.assertFalse(live.check_ms09(run)["pass"])
            write_run(run, "succeeded", json.dumps({"magic__drc_error__count": 2, "design__lvs_error__count": 0}),
                      "- u_ldo ldo + FIXED ( 0 0 ) N ;\n")
            self.assertFalse(live.check_ms09(run)["pass"])


if __name__ == "__main__":
    unittest.main()
