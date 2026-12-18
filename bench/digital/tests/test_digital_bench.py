# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Self-tests of the digital-flow benchmark scripts (m10-digital-flow task 15.1): the generators (small sizes), the
script timer parsing, and the D18 gate (machines, relative limits, failed rows, the callgrind gds write gate, records).

    python3 -m unittest discover -s bench/digital/tests -v
"""
from __future__ import annotations

import importlib.util
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
BENCH = HERE.parent


def load(name: str):
    spec = importlib.util.spec_from_file_location(name, BENCH / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


generate = load("generate")
digital_bench = load("digital_bench")
digital_gate = load("digital_gate")


def gds_records(data: bytes):
    offset = 0
    while offset < len(data):
        length, rtype = struct.unpack(">HH", data[offset:offset + 4])
        yield rtype, data[offset + 4:offset + length]
        offset += length


class GeneratorTest(unittest.TestCase):
    def test_block_gds_is_well_formed_on_grid_and_sized(self):
        plan = generate.BlockPlan("big", 500, 400_000)
        data = generate.block_gds(plan)
        self.assertLessEqual(abs(len(data) - plan.target_bytes), 64)
        names, srefs, coords = [], 0, []
        for rtype, payload in gds_records(data):
            if rtype == 0x0606:
                names.append(payload.rstrip(b"\0").decode())
            elif rtype == 0x0A00:
                srefs += 1
            elif rtype == 0x1003:
                coords += struct.unpack(f">{len(payload) // 4}i", payload)
        self.assertEqual(names[-1], "big")
        self.assertEqual(len(names), len(generate.CELL_WIDTHS) + 1)
        self.assertEqual(srefs, 500)
        self.assertTrue(all(c % 5 == 0 for c in coords))
        self.assertEqual(list(gds_records(data))[-1][0], 0x0400)

    def test_block_is_deterministic_and_inside_the_lef_box(self):
        plan = generate.BlockPlan("big", 300, 200_000)
        self.assertEqual(generate.block_gds(plan), generate.block_gds(plan))
        top = False
        for rtype, payload in gds_records(generate.block_gds(plan)):
            top = top or (rtype == 0x0606 and payload.rstrip(b"\0") == b"big")
            if top and rtype == 0x1003:
                values = struct.unpack(f">{len(payload) // 4}i", payload)
                self.assertTrue(all(0 <= v <= max(plan.width, plan.height) for v in values))
        lef = generate.block_lef(plan)
        self.assertIn(f"SIZE {generate.um(plan.width)} BY {generate.um(plan.height)} ;", lef)
        self.assertEqual(lef.count("  PIN "), generate.PIN_COUNT + 2)

    def test_real8_units(self):
        self.assertEqual(generate.real8(1e-3).hex(), "3e4189374bc6a7f0")
        self.assertEqual(generate.real8(1e-9).hex(), "3944b82fa09b5a54")

    def test_reports_and_runs(self):
        metrics = json.loads(generate.metrics_json(1234))
        self.assertEqual(len(metrics), 1234)
        drc = generate.magic_drc_rpt(1000, rules=7)
        self.assertEqual(sum(1 for line in drc.splitlines() if line.endswith("um") and line.startswith(" ")), 1000)
        self.assertEqual(drc.count("VIOLATED"), 0)
        self.assertEqual(generate.antenna_rpt(321).count("VIOLATED"), 321)
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(generate.write_runs(Path(tmp), 12), 12)
            self.assertEqual(len(list((Path(tmp) / "runs").glob("*/hefesto-run.json"))), 12)
            log = Path(tmp) / "flow.log"
            self.assertGreaterEqual(generate.write_flow_log(log, 50_000), 50_000)
            self.assertEqual(log.stat().st_size, log.stat().st_size)


class TimerTest(unittest.TestCase):
    def test_bench_lines(self):
        self.assertEqual(digital_bench.bench_times("x\nBENCH import 1.5\nBENCH to-full 0.25\n"),
                         {"import": 1.5, "to-full": 0.25})

    def test_error_line_raises(self):
        with self.assertRaises(digital_bench.WorkloadError):
            digital_bench.bench_times("BENCH-ERROR import DIGITAL-BLOCK-001: no LEF\n")

    def test_scripts_trust_the_project_pdk(self):
        # Regression (perf.yml run 49700008282): without --trust-pdk the sky130A startup script is not run
        # (SCRIPT-TRUST-001), the minimum technology loads and every block import fails (DIGITAL-BLOCK-017).
        args = digital_bench.parse_args(["--hefesto-cli", "cli", "--bench", "bench", "--pdk-root", "pdks"])
        argv = digital_bench.Runner(args, Path("work")).script_argv(Path("p"), "puts x\n")
        trust = argv.index("--trust-pdk")
        self.assertEqual(argv[trust + 1], "sky130A")
        self.assertLess(trust, argv.index("-c"))

    def test_placements_are_on_a_clear_grid(self):
        lines = digital_bench.placements().splitlines()
        self.assertEqual(len(lines), 50)
        self.assertEqual(lines[11], "block place spm 200 200 N -name u11")


GATES = {"workloads": {
    "spm-import": {"target": "t", "checks": [["seconds", "<=", 1.0]], "machines": ["m3pro"]},
    "large-import": {"target": "t", "checks": [["seconds", "<=", 10.0]], "machines": ["m3pro"]},
    "rep-to-full": {"target": "t", "checks": [["seconds", "<=", "large-import.seconds"]]},
    "runs-1000": {"target": "t", "checks": [["seconds", "<=", 0.5], ["items", ">=", 1000]]}},
    "callgrind": {"gds-write": {"target": "t", "tolerance": 0.02}}}


def result(machine="runner", **workloads):
    base = {"spm-import": {"status": "ok", "seconds": 2.0}, "large-import": {"status": "ok", "seconds": 20.0},
            "rep-to-full": {"status": "ok", "seconds": 5.0}, "runs-1000": {"status": "ok", "seconds": 0.1,
                                                                            "items": 1000}}
    base.update(workloads)
    return {"machine": machine, "workloads": base}


class GateTest(unittest.TestCase):
    def test_m3pro_rows_are_information_on_the_runner(self):
        rows, ok = digital_gate.evaluate(result(), GATES)
        self.assertTrue(ok)
        by_name = {r["workload"]: r for r in rows}
        self.assertEqual(by_name["spm-import"]["verdict"], "miss")
        self.assertFalse(by_name["spm-import"]["gating"])

    def test_m3pro_rows_gate_on_the_m3pro(self):
        _, ok = digital_gate.evaluate(result("m3pro"), GATES)
        self.assertFalse(ok)

    def test_relative_limit(self):
        _, ok = digital_gate.evaluate(result(**{"rep-to-full": {"status": "ok", "seconds": 25.0}}), GATES)
        self.assertFalse(ok)

    def test_failed_and_missing_rows_miss(self):
        _, ok = digital_gate.evaluate(result(**{"runs-1000": {"status": "failed", "error": "x"}}), GATES)
        self.assertFalse(ok)
        missing = result()
        del missing["workloads"]["large-import"]
        rows, ok = digital_gate.evaluate(missing, GATES)
        self.assertFalse(ok)  # rep-to-full's limit is not measured
        self.assertIn("missing", [r["verdict"] for r in rows])

    def test_scaled_runs_never_gate(self):
        scaled = result("m3pro")
        scaled["scale"] = 100
        _, ok = digital_gate.evaluate(scaled, GATES)
        self.assertTrue(ok)

    def write_profiles(self, folder: Path, hefesto: tuple[int, int], magic: tuple[int, int]) -> None:
        for tool, (base, op) in (("hefesto", hefesto), ("magic", magic)):
            (folder / f"callgrind.{tool}.gdswrite.base").write_text(f"events: Ir\nsummary: {base}\n")
            (folder / f"callgrind.{tool}.gdswrite.op").write_text(f"events: Ir\ntotals: {op}\n")

    def test_callgrind_against_magic_then_the_baseline(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            self.write_profiles(folder, (100, 150), (100, 160))
            row, counts = digital_gate.callgrind_row(folder, GATES, {})
            self.assertEqual((row["verdict"], counts), ("pass", {"hefesto": 50, "magic": 60}))
            row, _ = digital_gate.callgrind_row(folder, GATES, {"callgrind": {"gds-write": {"hefesto": 40}}})
            self.assertEqual(row["verdict"], "miss")
            # Regression (perf.yml run 49732144465): a baseline recorded above Magic's count waived the row.
            self.write_profiles(folder, (100, 400), (100, 160))
            row, _ = digital_gate.callgrind_row(folder, GATES, {"callgrind": {"gds-write": {"hefesto": 300}}})
            self.assertEqual(row["verdict"], "miss")
            self.assertIn("limit=60 (Magic)", row["measured"])
            self.write_profiles(folder, (100, 150), (100, 160))
            (folder / "callgrind.magic.gdswrite.op").unlink()
            row, _ = digital_gate.callgrind_row(folder, GATES, {})
            self.assertEqual(row["verdict"], "missing")

    def test_record_keeps_other_machines(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "baseline.json"
            path.write_text(json.dumps({"machines": {"m3pro": {"run": "local"}}}))
            digital_gate.record(result(), path, "123", "abc", {"hefesto": 50, "magic": 60})
            saved = json.loads(path.read_text())
            self.assertEqual(saved["machines"]["m3pro"], {"run": "local"})
            self.assertEqual(saved["machines"]["runner"]["run"], "123")
            self.assertEqual(saved["callgrind"]["gds-write"]["hefesto"], 50)


if __name__ == "__main__":
    unittest.main()
