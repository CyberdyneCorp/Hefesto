# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The librelane-fixtures job's tools (openspec/changes/m10-digital-flow task 6.3; Q-DIGITAL-32, -20, -21): pruning,
normalization, the image reference and the catalogue writer, on hand-made run directories and stand-in flow classes.
Nothing here runs LibreLane or Docker.

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import decimal
import enum
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN / "librelane_fixtures"))
sys.path.insert(0, str(GOLDEN / "authoring"))

import catalogue  # noqa: E402
import gdsgen  # noqa: E402
import job  # noqa: E402

WORKFLOW = REPO / ".github" / "workflows" / "golden-capture.yml"


def write_run(root: Path, files: dict[str, bytes]) -> None:
    for rel, data in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_bytes(data)


RUN = {
    "resolved.json": b'{"DESIGN_NAME": "spm"}\n',
    "flow.log": b"[12:03:09] INFO Starting 2026-12-03 12:03:09\nDRT elapsed time = 12.5s, peak memory = 512.3 MB\n",
    "warning.log": b"",
    "error.log": b"",
    "tmp/scratch.txt": b"x",
    "01-verilator-lint/config.json": b"{}",
    "01-verilator-lint/state_in.json": b"{}",
    "01-verilator-lint/state_out.json": b'{"metrics": {}}',
    "01-verilator-lint/runtime.txt": b"0:00:01.234\n",
    "01-verilator-lint/verilator-lint.log": b"lint ok at 12:03:10\n",
    "01-verilator-lint/spm.nl.v": b"module spm; endmodule\n",
    "39-openroad-globalrouting/spm.odb": b"\0odb",
    "39-openroad-globalrouting/reports/congestion.rpt": b"Date: Thu Dec  3 12:03:09 2026\ncells 4\n",
    "final/gds/spm.gds": gdsgen.library("spm", [gdsgen.structure("spm", [], created=1764763389)]),
    "final/odb/spm.odb": b"\0odb",
    "final/lef/spm.lef": b"MACRO spm\nEND spm\n",
    "final/spef/nom_/spm.nom.spef": b'*SPEF "IEEE 1481-2009"\n*DATE "Thu Dec 3 12:03:09 2026"\n',
    "final/metrics.json": b'{"route__drc_errors": 0}\n',
    "final/klayout_gds/spm.klayout.gds": b"\0" * 64,
}


class PruneTest(unittest.TestCase):
    def test_kept_paths_are_the_ones_hefesto_reads(self):
        kept = [rel for rel in RUN if job.keep(rel)]
        self.assertEqual(sorted(kept), sorted([
            "resolved.json", "flow.log", "warning.log", "error.log", "01-verilator-lint/config.json",
            "01-verilator-lint/state_in.json", "01-verilator-lint/state_out.json", "01-verilator-lint/runtime.txt",
            "01-verilator-lint/verilator-lint.log", "39-openroad-globalrouting/reports/congestion.rpt",
            "final/gds/spm.gds", "final/lef/spm.lef", "final/spef/nom_/spm.nom.spef", "final/metrics.json",
            "final/klayout_gds/spm.klayout.gds"]))

    def test_cap_removes_secondary_views_first(self):
        sizes = {"final/gds/spm.gds": 10, "final/klayout_gds/a.gds": 10, "final/mag_gds/a.gds": 10, "flow.log": 1}
        kept, by_rule, for_cap = job.plan_prune(sizes, cap=21)
        self.assertEqual(for_cap, ["final/klayout_gds/a.gds"])
        self.assertEqual(by_rule, [])
        self.assertIn("final/gds/spm.gds", kept)
        with self.assertRaises(SystemExit):
            job.plan_prune({"final/gds/spm.gds": 100}, cap=10)

    def test_cap_then_drops_the_largest_step_logs(self):
        sizes = {"final/gds/spm.gds": 10, "01-a/a.log": 30, "02-b/reports/b.rpt": 20, "02-b/state_out.json": 5}
        kept, _, for_cap = job.plan_prune(sizes, cap=36)
        self.assertEqual(for_cap, ["01-a/a.log"])
        self.assertIn("02-b/state_out.json", kept)

    def test_prune_writes_a_normalized_tree_with_pruned_txt(self):
        with tempfile.TemporaryDirectory() as tmp:
            design, out = Path(tmp) / "spm", Path(tmp) / "out"
            write_run(design, {"config.yaml": b"DESIGN_NAME: spm\n", "src/spm.v": b"module spm; endmodule\n"})
            write_run(design / "runs" / "fixture", RUN)
            summary = job.prune(design / "runs" / "fixture", design, out)
            run = out / "runs" / "fixture"
            pruned = (run / "PRUNED.txt").read_text(encoding="utf-8")
            self.assertEqual(summary["kept"], 15)
            self.assertTrue((out / "config.yaml").is_file() and (out / "src" / "spm.v").is_file())
            self.assertFalse((run / "final" / "odb").exists())
            self.assertFalse((run / "39-openroad-globalrouting" / "spm.odb").exists())
            for removed in ("final/odb/spm.odb", "tmp/scratch.txt", "01-verilator-lint/spm.nl.v"):
                self.assertIn(removed, pruned)
            log = (run / "flow.log").read_bytes()
            self.assertNotIn(b"12:03:09", log)
            self.assertIn(b"elapsed time = <t>", log)
            self.assertIn(b"peak memory = <m>", log)
            self.assertEqual((run / "01-verilator-lint" / "runtime.txt").read_bytes(), b"0:00:00.000\n")
            self.assertIn(b'*DATE "<date>"', (run / "final/spef/nom_/spm.nom.spef").read_bytes())
            self.assertIn(b"Thu Jan  1 00:00:00 1970", (run / "39-openroad-globalrouting/reports/congestion.rpt")
                          .read_bytes())
            first = job.sums(out)
            job.prune(design / "runs" / "fixture", design, Path(tmp) / "again")
            self.assertEqual(job.sums(Path(tmp) / "again"), first)

    def test_run_to_run_noise_is_masked(self):
        """The differences seen between runs 47271057091 and 47271060836."""
        log = (b"[INFO DRT-0267] cpu time = 00:00:07, elapsed time = 00:00:01, memory = 151.35 (MB), peak = 151.00 (MB)\n"
               b"    Elapsed: 0.01s  Memory: 484.00M\n- Verilator: Walltime 0.031 s (elab=0.006); alloced 28.035 MB\n"
               b"ABC: + read_library /tmp/yosys-abc-tfpXGk/stdcells.genlib\n")
        self.assertEqual(job.normalize("a.log", log),
                         b"[INFO DRT-0267] cpu time = <t>:00:00, elapsed time = <t>:00:00, memory = <m>, peak = <m>\n"
                         b"    Elapsed: <t>  Memory: <m>\n- Verilator: Walltime <t> (elab=<t>); alloced <m>\n"
                         b"ABC: + read_library /tmp/<tmp>/stdcells.genlib\n")
        report = b'"invocation": "stat -json -liberty /design/runs/fixture/tmp/a4b36f124510459fafb941676d24eea4.lib "'
        self.assertIn(b"/tmp/<tmp>", job.normalize("06-y/reports/stat.json", report))
        self.assertEqual(job.normalize("final/mag/spm.mag", b"magic\ntimestamp 1796360824\n"), b"magic\ntimestamp 0\n")
        self.assertEqual(job.stable_name("tmp/6a7ace6a35e64f6d8c4f2c11b0ebb63a.lib"), "tmp/<uuid>.lib")
        self.assertEqual(job.stable_name("55-s/min/_env_ThreadPoolExecutor-4_2.tcl"), "55-s/min/_env_ThreadPoolExecutor-N.tcl")

    def test_gds_dates_are_zeroed(self):
        data = gdsgen.library("spm", [gdsgen.structure("spm", [], created=1764763389)])
        fixed = job.normalize_gds(data)
        offset, dated = 0, 0
        while offset + 4 <= len(fixed):
            length, rtype = struct.unpack(">HH", fixed[offset:offset + 4])
            if length < 4:
                break
            if rtype in job.GDS_DATE_RECORDS:
                self.assertEqual(fixed[offset + 4:offset + 28], bytes(24))
                dated += 1
            offset += length
        self.assertEqual(dated, 2)
        self.assertEqual(len(fixed), len(data))

    def test_report_values_are_not_masked_like_logs(self):
        report = b"data arrival time = 5.12\nat 12:34:56\n"
        self.assertEqual(job.normalize("01-x/reports/sta.rpt", report), report)
        self.assertNotEqual(job.normalize("01-x/x.log", report), report)


class PinAndWorkflowTest(unittest.TestCase):
    def test_image_reference_is_by_digest(self):
        ref = job.image_ref()
        self.assertRegex(ref, r"^ghcr\.io/librelane/librelane@sha256:[0-9a-f]{64}$")

    def test_workflow_job_uses_the_tools(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("  librelane-fixtures:\n", text)
        for needle in ("job.py image-ref", "job.py fetch-pdk", "job.py run", "job.py prune", "catalogue.py",
                       "--network=none", "librelane --bare-version", "inputs.librelane-fixtures"):
            self.assertIn(needle, text)

    def test_licence_next_to_the_fixtures(self):
        licence = REPO / "tests" / "golden" / "DIGITAL" / "fixtures" / "librelane-3.0.17" / "LICENSE"
        self.assertIn("Apache License", licence.read_text(encoding="utf-8")[:200])


class Color(enum.Enum):
    RED = 1


class FakeVar:
    def __init__(self, name, default=None, deprecated=()):
        self.name, self.type, self.default, self.units, self.pdk = name, int, default, None, False
        self.optional, self.description, self.deprecated_names = False, f"{name} doc", list(deprecated)


class FakeStep:
    def __init__(self, step_id, variables=()):
        self.id, self.name, self.config_vars = step_id, step_id.split(".")[-1], list(variables)


class FakeSequential:
    pass


class Classic(FakeSequential):
    config_vars = [FakeVar("RUN_DRT", True)]
    Steps = [FakeStep("Yosys.Synthesis", [FakeVar("SYNTH_STRATEGY", "AREA 0")]),
             FakeStep("OpenROAD.DetailedRouting", [FakeVar("DRT_THREADS", None, [("OLD_DRT", None)])])]
    gating_config_vars = {"OpenROAD.Detailed*": ["RUN_DRT"]}


class FakeFactory:
    flows = {"Classic": Classic, "Other": object}

    def list(self):
        return list(self.flows)

    def get(self, name):
        return self.flows[name]


class CatalogueTest(unittest.TestCase):
    def test_defaults_become_json(self):
        self.assertEqual(catalogue.jsonable(decimal.Decimal("0.50")), "0.50")
        self.assertEqual(catalogue.jsonable(Color.RED), "RED")
        self.assertEqual(catalogue.jsonable(Path("a/b")), "a/b")
        self.assertEqual(catalogue.jsonable((1, {2: float("inf")})), [1, {"2": "inf"}])

    def test_variables_steps_and_gating(self):
        flows = catalogue.sequential_flows(FakeFactory(), FakeSequential)
        self.assertEqual(list(flows), ["Classic"])
        universal = [FakeVar("DESIGN_NAME")]
        variables, per_flow = catalogue.catalogue(flows, universal, lambda t: t.__name__)
        self.assertEqual(list(variables), ["DESIGN_NAME", "RUN_DRT", "SYNTH_STRATEGY", "DRT_THREADS"])
        self.assertEqual(variables["DRT_THREADS"]["deprecated_names"], ["OLD_DRT"])
        self.assertEqual(variables["DRT_THREADS"]["owners"], ["OpenROAD.DetailedRouting"])
        self.assertEqual(variables["RUN_DRT"]["owners"], ["flow:Classic"])
        self.assertEqual(per_flow["Classic"], ["DESIGN_NAME", "RUN_DRT", "SYNTH_STRATEGY", "DRT_THREADS"])
        steps = catalogue.step_lists(flows)["Classic"]
        self.assertEqual(steps["count"], 2)
        self.assertEqual(steps["steps"][1], {"ordinal": 2, "id": "OpenROAD.DetailedRouting", "name": "DetailedRouting",
                                             "gated_by": ["RUN_DRT"]})
        json.dumps(variables)


if __name__ == "__main__":
    unittest.main()
