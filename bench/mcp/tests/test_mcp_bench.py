# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Unit tests of bench/mcp (no hefesto-cli needed): the cell generator, the pacer, the pipelined client
against a stub server and the gate verdicts.

Run: python3 -m unittest discover -s bench/mcp/tests -v

cap:agent-mcp-server req:Cancellation, time limits and progress
"""
from __future__ import annotations

import json
import shutil
import sys
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))

import callgrind_drc  # noqa: E402
import cells  # noqa: E402
import desktop_probe  # noqa: E402
import mcp_bench  # noqa: E402
import mcp_gate  # noqa: E402
from pipeclient import Client  # noqa: E402

# A stand-in server: answers every request line with {"result": {}} after one progress notification.
STUB = """
import json, sys
for line in sys.stdin:
    m = json.loads(line)
    if "id" not in m:
        continue
    print(json.dumps({"jsonrpc": "2.0", "method": "notifications/progress",
                      "params": {"progressToken": m["id"], "progress": 1}}), flush=True)
    print(json.dumps({"jsonrpc": "2.0", "id": m["id"], "result": {}}), flush=True)
"""


class CellsTest(unittest.TestCase):
    def test_grid_has_n_squared_rects(self):
        lines = list(cells.grid_lines(4))
        self.assertEqual(sum(line.startswith("rect ") for line in lines), 16)
        self.assertEqual(lines[:5], ["magic", "tech sky130A", "magscale 1 2", "timestamp 0", "<< metal1 >>"])
        self.assertEqual(lines[-1], "<< end >>")

    def test_grid_is_deterministic(self):
        with tempfile.TemporaryDirectory() as tmp:
            a = cells.write_grid(Path(tmp) / "a.mag", 10).read_bytes()
            b = cells.write_grid(Path(tmp) / "b.mag", 10).read_bytes()
        self.assertEqual(a, b)

    def test_bbox_and_rects(self):
        self.assertEqual(cells.grid_bbox_um(1000), [0.0, 0.0, 599.9, 599.9])
        rects = cells.rects_um(250, columns=100)
        self.assertEqual(len(rects), 250)
        self.assertEqual(rects[101], [1.0, 1.0, 1.5, 1.5])


class ClientTest(unittest.TestCase):
    def test_pipelined_requests_and_progress(self):
        client = Client([sys.executable, "-c", STUB], None, None)
        self.addCleanup(client.proc.stdout.close)
        messages = [client.request(client.next_id(), "ping") for _ in range(200)]
        client.send_many(messages)
        for m in messages:
            self.assertEqual(client.response(m["id"], 30).body["result"], {})
        progress = client.wait(lambda b: b.get("method") == "notifications/progress", 30)
        self.assertEqual(progress.body["params"]["progressToken"], messages[0]["id"])
        self.assertGreater(client.finish(), 0)  # peak RSS of the stub, in bytes


class PacerTest(unittest.TestCase):
    def test_window_is_respected(self):
        pacer = mcp_bench.Pacer(calls=10, window_s=0.2)
        start = time.perf_counter()
        for _ in range(3):
            pacer.admit(10)
        self.assertGreaterEqual(time.perf_counter() - start, 0.39)


class GateTest(unittest.TestCase):
    GATES = {"workloads": {"tools-list": {"target": "<= 5 ms", "checks": [["seconds", "<=", 0.005]]},
                           "start-initialize": {"target": "<= 1 s", "checks": [["seconds", "<=", 1.0]],
                                                "machines": ["m3pro"]}},
             "pending": {"view-image-inv": "round 2"}}

    def test_pass_miss_and_information(self):
        result = {"machine": "runner", "workloads": {"tools-list": {"status": "ok", "seconds": 0.001},
                                                     "start-initialize": {"status": "ok", "seconds": 3.0}}}
        rows, ok = mcp_gate.evaluate(result, self.GATES)
        self.assertTrue(ok)  # start-up gates only on the M3 Pro
        self.assertEqual([r["verdict"] for r in rows], ["pass", "miss", "pending"])
        result["machine"] = "m3pro"
        self.assertFalse(mcp_gate.evaluate(result, self.GATES)[1])

    def test_failed_or_missing_workload_is_a_miss(self):
        result = {"machine": "runner", "workloads": {"tools-list": {"status": "failed", "error": "x"}}}
        self.assertFalse(mcp_gate.evaluate(result, self.GATES)[1])
        self.assertFalse(mcp_gate.evaluate({"machine": "runner", "workloads": {}}, self.GATES)[1])

    def test_record_keeps_other_machines(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "baseline.json"
            path.write_text(json.dumps({"comment": "c", "machines": {"m3pro": {"run": "local"}}}), encoding="utf-8")
            mcp_gate.record({"machine": "runner", "workloads": {}}, path, "123", "abc")
            data = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(set(data["machines"]), {"m3pro", "runner"})
        self.assertEqual(data["comment"], "c")

    def test_gates_file_covers_d20(self):
        gates = json.loads((HERE / "gates.json").read_text(encoding="utf-8"))
        measured = set(gates["workloads"])
        self.assertEqual(len(measured) + len(gates["pending"]), 14)
        self.assertEqual(gates["pending"], {})  # round 3: every D20 row is measured
        self.assertEqual(measured, set(mcp_bench.WORKLOADS) | set(desktop_probe.ROWS))
        self.assertEqual(gates["workloads"]["desktop-frame-time"]["machines"], ["m3pro"])
        self.assertNotIn("machines", gates["workloads"]["desktop-approval-latency"])
        self.assertEqual(gates["workloads"]["drc-check-callgrind"]["checks"], [["ratio", "<=", 1.01]])
        # Q-AGENT-72 changed how view_image is measured, not its targets.
        self.assertEqual(gates["workloads"]["view-image-inv"]["checks"], [["seconds", "<=", 0.05]])
        self.assertEqual(gates["workloads"]["view-image-1m"]["checks"], [["seconds", "<=", 0.5]])


class FakeViewClient:
    """Answers view_image with the next of ``times`` (seconds) and records the calls."""

    def __init__(self, times: list[float]):
        self.times, self.calls = list(times), []

    def call(self, name, arguments, timeout_s=600.0):
        self.calls.append((name, arguments))
        return self.times.pop(0), {"result": {"content": []}}


class ViewImageTest(unittest.TestCase):
    """Q-AGENT-72: 3 discarded warm-up calls, the gate on the median of 15 timed calls, max as information."""

    def test_warmups_are_excluded_and_the_median_is_gated(self):
        warmups = [0.5, 0.2, 0.1]  # first-call caches: slow, never part of the gated value
        timed = [0.020] * 7 + [0.030] * 7 + [0.090]  # one slow outlier among the timed calls
        client = FakeViewClient(warmups + timed)
        record = mcp_bench.timed_view_calls(client, "sky130_fd_sc_hd__inv_1")
        self.assertEqual(len(client.calls), 18)
        self.assertEqual(record["warmup_s"], warmups)
        self.assertEqual(record["calls"], 15)
        self.assertEqual(record["seconds"], 0.030)
        self.assertEqual(record["max_s"], 0.090)
        self.assertEqual(record["p90_s"], 0.030)
        gates = json.loads((HERE / "gates.json").read_text(encoding="utf-8"))
        verdict, _ = mcp_gate.check_row("view-image-inv", gates["workloads"]["view-image-inv"],
                                        {"status": "ok", **record})
        self.assertEqual(verdict, "pass")  # the median, not the maximum or a warm-up, is gated

    def test_a_slow_median_still_misses(self):
        record = mcp_bench.timed_view_calls(FakeViewClient([0.01] * 3 + [0.051] * 15), "sky130_fd_sc_hd__inv_1")
        gates = json.loads((HERE / "gates.json").read_text(encoding="utf-8"))
        verdict, _ = mcp_gate.check_row("view-image-inv", gates["workloads"]["view-image-inv"],
                                        {"status": "ok", **record})
        self.assertEqual(verdict, "miss")

    def test_an_error_result_fails_the_row(self):
        client = FakeViewClient([])
        client.call = lambda *a, **k: (0.01, {"result": {"isError": True}})
        with self.assertRaises(mcp_bench.BenchError):
            mcp_bench.timed_view_calls(client, "grid1m")


class CallgrindTest(unittest.TestCase):
    """Q-AGENT-73: the drc-check-callgrind row."""

    def test_instruction_total_and_ratio(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "callgrind.out"
            path.write_text("# callgrind format\nversion: 1\nevents: Ir\nfn=main\n1 5\nsummary: 1234567\n"
                            "totals: 1234567\n", encoding="utf-8")
            self.assertEqual(callgrind_drc.instructions(path), 1234567)
            path.write_text("events: Ir\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                callgrind_drc.instructions(path)
        self.assertAlmostEqual(callgrind_drc.ratio_record(1010, 1000)["ratio"], 1.01)

    def test_skipped_without_valgrind_is_information_off_the_runner(self):
        record = mcp_bench.drc_check_callgrind(None, None)  # no workspace is touched when skipped
        self.assertEqual(record["status"], "skipped")
        gates = json.loads((HERE / "gates.json").read_text(encoding="utf-8"))
        spec = {"workloads": {"drc-check-callgrind": gates["workloads"]["drc-check-callgrind"]}}
        result = {"machine": "m3pro", "workloads": {"drc-check-callgrind": record}}
        rows, ok = mcp_gate.evaluate(result, spec)
        self.assertTrue(ok)
        self.assertEqual((rows[0]["verdict"], rows[0]["gating"]), ("skipped", False))
        result["machine"] = "runner"
        self.assertFalse(mcp_gate.evaluate(result, spec)[1])  # skipped is never a pass where it gates

    def test_equivalent_script_is_the_tools(self):
        # tools/run/run_tools.cpp drc_check: `box values` of the cell's bounding box (internal units), then drc.
        self.assertEqual(callgrind_drc.equivalent_script((-38, -48, 78974, 14736)).splitlines(),
                         [f"load {callgrind_drc.CELL}", "box values -38i -48i 78974i 14736i", "drc check",
                          "drc catchup", "puts [drc list count total]", "drc listall why"])

    def test_bbox_script_grows_the_box_by_the_drc_halo(self):
        # Q-AGENT-47: drc_check without region checks the bounding box grown by the halo (630i on sky130A).
        lines = callgrind_drc.BBOX_SCRIPT.splitlines()
        self.assertEqual(lines[1:4], ["select top cell", "box grow c 630i", "set f [open bbox.txt w]"])

    def test_bbox_is_parsed_from_box_values(self):
        self.assertEqual(callgrind_drc.parse_bbox("-38 -48 78974 14736\n"), (-38, -48, 78974, 14736))
        with self.assertRaises(ValueError):
            callgrind_drc.parse_bbox("")


PROBE_OK = """import json
print(json.dumps({"workloads": {
    "desktop-frame-time": {"status": "ok", "p99_s": 0.012, "median_s": 0.008, "frames": 600,
                           "reads_per_s": 100.0, "renderer": "lavapipe"},
    "desktop-approval-latency": {"status": "ok", "frames": 1, "latency_s": 0.016}}}))
"""
PROBE_PARTIAL = """import json, sys
print(json.dumps({"workloads": {"desktop-frame-time": {"status": "error", "reason": "no window"}}}))
sys.exit(1)
"""


class DesktopProbeTest(unittest.TestCase):
    """The desktop rows come from the probe; without one they are pending, never passed."""

    def probe(self, text: str) -> str:
        tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, tmp)
        path = Path(tmp) / "hefesto-bench-mcp-desktop"
        path.write_text(f"#!{sys.executable}\n{text}", encoding="utf-8")
        path.chmod(0o755)
        return str(path)

    @staticmethod
    def gate(rows: dict, machine: str) -> tuple[list[dict], bool]:
        gates = json.loads((HERE / "gates.json").read_text(encoding="utf-8"))
        spec = {"workloads": {name: gates["workloads"][name] for name in desktop_probe.ROWS}}
        return mcp_gate.evaluate({"machine": machine, "workloads": rows}, spec)

    def test_probe_rows_are_merged_and_gated(self):
        rows = desktop_probe.run(self.probe(PROBE_OK))
        self.assertEqual(rows["desktop-frame-time"]["renderer"], "lavapipe")
        self.assertEqual(rows["desktop-approval-latency"]["frames"], 1)
        verdicts, ok = self.gate(rows, "runner")
        self.assertTrue(ok)
        # The frame time gates on the M3 Pro only (runner lavapipe frames are information).
        self.assertEqual([(r["verdict"], r["gating"]) for r in verdicts], [("pass", False), ("pass", True)])
        self.assertTrue(self.gate(rows, "m3pro")[1])
        rows["desktop-frame-time"]["p99_s"] = 0.02
        self.assertTrue(self.gate(rows, "runner")[1])
        self.assertFalse(self.gate(rows, "m3pro")[1])

    def test_absent_probe_is_pending_never_passed(self):
        for probe in (None, "/nonexistent/hefesto-bench-mcp-desktop"):
            rows = desktop_probe.run(probe)
            self.assertEqual({r["status"] for r in rows.values()}, {"pending"})
            verdicts, ok = self.gate(rows, "runner")
            self.assertFalse(ok)  # the approval-latency row gates everywhere
            self.assertEqual([r["verdict"] for r in verdicts], ["pending", "pending"])

    def test_failed_or_partial_probe_is_an_error(self):
        rows = desktop_probe.run(self.probe(PROBE_PARTIAL))
        self.assertEqual(rows["desktop-frame-time"], {"status": "error", "reason": "no window"})
        self.assertEqual(rows["desktop-approval-latency"]["status"], "error")
        silent = desktop_probe.run(self.probe("import sys; sys.exit(3)"))
        self.assertEqual({r["status"] for r in silent.values()}, {"error"})
        self.assertEqual([r["verdict"] for r in self.gate(rows, "m3pro")[0]], ["failed", "failed"])

    def test_bench_merges_the_probe_rows(self):
        args = mcp_bench.parse_args(["--hefesto-cli", "x", "--json", "y", "--only",
                                     "--desktop-probe", self.probe(PROBE_OK)])
        workspace = type("W", (), {"project": None, "env": None})()  # no headless workload runs
        results = mcp_bench.run_all(workspace, args)
        self.assertEqual(set(results), set(desktop_probe.ROWS))
        self.assertEqual(results["desktop-frame-time"]["p99_s"], 0.012)


if __name__ == "__main__":
    unittest.main()
