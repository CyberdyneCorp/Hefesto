# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Unit tests of bench/mcp (no hefesto-cli needed): the cell generator, the pacer, the pipelined client
against a stub server and the gate verdicts.

Run: python3 -m unittest discover -s bench/mcp/tests -v

cap:agent-mcp-server req:Cancellation, time limits and progress
"""
from __future__ import annotations

import json
import sys
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))

import cells  # noqa: E402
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
        self.assertEqual(measured, set(mcp_bench.WORKLOADS))


if __name__ == "__main__":
    unittest.main()
