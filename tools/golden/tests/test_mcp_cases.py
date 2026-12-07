# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Tests of the MCP golden tooling (m11-agent-mcp-server tasks 14.1-14.3): the generated cases, the
``mcp-transcript`` comparator and the scripted client, the last against a protocol-only stand-in server
(fake_mcp_server.py), so the hand-derived transcripts, the driver and the comparator agree."""
from __future__ import annotations

import io
import json
import os
import stat
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE.parent / "authoring"))

import mcp_cases  # noqa: E402
from compare import mcp_transcript  # noqa: E402
from mcp_client import replay, workspace  # noqa: E402

FAKE = HERE / "fake_mcp_server.py"
FAKE_CASES = [f"MCP-PROTO-{n:02d}" for n in (*range(1, 19), 24)] + ["MCP-SAFE-01", "MCP-SAFE-02"]


class GeneratedCases(unittest.TestCase):
    def test_committed_cases_match_a_fresh_write(self):
        self.assertEqual(mcp_cases.check(), [])

    def test_case_ids_and_counts(self):
        ids = [c.id for c in mcp_cases.all_cases()]
        self.assertEqual(len(ids), len(set(ids)))
        expected = ([f"MCP-PROTO-{n:02d}" for n in range(1, 25)] + [f"MCP-TOOL-{n:02d}" for n in range(1, 37)]
                    + [f"MCP-SAFE-{n:02d}" for n in range(1, 11)] + [f"MCP-E2E-{n:02d}" for n in range(1, 5)]
                    + [f"MCP-RUN-{n:02d}" for n in range(1, 13)])
        self.assertEqual(sorted(ids), sorted(expected))
        self.assertEqual([s.id for s in mcp_cases.magic_specs()], [f"MCP-MAGIC-{n:02d}" for n in range(1, 9)])

    def test_every_transcript_parses_and_every_expectation_has_a_reference(self):
        for case in mcp_cases.all_cases():
            transcript = mcp_transcript.parse_transcript(case.transcript())
            for step in transcript.steps:
                if "expect" in step:
                    self.assertTrue(step.get("ref"), f"{case.id}: an expected line without its reference")

    def test_parity_cases_have_scripts_and_run_in_both_settings(self):
        for case in mcp_cases.all_cases():
            if case.parity:
                self.assertTrue(case.script, case.id)
            if case.family == "tool":
                self.assertEqual(case.compat, "both", case.id)

    def test_equivalent_scripts_follow_design_d9(self):
        self.assertEqual(mcp_cases.script_for("paint", {"layer": "metal1", "rects": [[0, 0, 2, 0.5]]}),
                         ["box values 0um 0um 2um 0.5um", "paint metal1"])
        self.assertEqual(mcp_cases.script_for("save_cell", {"cell": "t", "path": "t.mag"}), ["save t"])


class Comparator(unittest.TestCase):
    def test_self_test_passes(self):
        self.assertEqual(mcp_transcript.self_test(io.StringIO()), 0)

    def test_registered(self):
        from compare import COMPARATORS, PAIRWISE

        self.assertIn(mcp_transcript.NAME, COMPARATORS)
        self.assertIn(mcp_transcript.NAME, PAIRWISE)

    def test_canonical_form_masks_version_and_durations(self):
        line = b'{"id":1,"jsonrpc":"2.0","result":{"serverInfo":{"version":"1.2"},"duration_ms":7}}\n'
        self.assertEqual(mcp_transcript.canonicalize(line),
                         b'{"id":1,"jsonrpc":"2.0","result":{"duration_ms":"<masked>",'
                         b'"serverInfo":{"version":"<masked>"}}}\n')


class Workspace(unittest.TestCase):
    def test_project_file_and_mag_records(self):
        text = workspace.project_text(False, {"confidential": "true"})
        self.assertEqual(json.loads(text)["settings"], {"confidential": "true", "magic-compat": False})
        from mcp_client import checks

        with tempfile.TemporaryDirectory() as tmp:
            mag = Path(tmp) / "c.mag"
            mag.write_text("magic\ntech sky130A\nmagscale 1 2\ntimestamp 1\n<< checkpaint >>\nrect 0 0 420 200\n"
                           "<< metal1 >>\nrect 0 0 200 200\nrect 220 0 420 200\n<< end >>\n", encoding="utf-8")
            from decimal import Decimal

            self.assertEqual(checks.mag_records(mag, [100, 0, 300, 600], Decimal("0.005")),
                             "paint\tmetal1\t0.5\t0\t1\t1\npaint\tmetal1\t1.1\t0\t1.5\t1\n")

    def test_mag_equal_ignores_the_agent_property_section(self):
        from mcp_client import checks

        with tempfile.TemporaryDirectory() as tmp:
            plain, agent = Path(tmp) / "a.mag", Path(tmp) / "b.mag"
            plain.write_text("magic\ntimestamp 1\n<< metal1 >>\nrect 0 0 1 1\n<< end >>\n", encoding="utf-8")
            agent.write_text("magic\ntimestamp 2\n<< metal1 >>\nrect 0 0 1 1\n<< properties >>\n"
                             "string HEFESTO_agent v1:client=x\n<< end >>\n", encoding="utf-8")
            self.assertEqual(checks._mag_lines(plain), checks._mag_lines(agent))
            agent.write_text("magic\n<< properties >>\nstring HEFESTO_agent v1\nstring FIXED_BBOX 0 0 1 1\n"
                             "<< end >>\n", encoding="utf-8")
            self.assertIn("<< properties >>", checks._mag_lines(agent))


@unittest.skipIf(os.name == "nt", "the stand-in server is started through a POSIX shell wrapper")
class ClientAgainstStandIn(unittest.TestCase):
    """The protocol transcripts and the not-enabled oracles replayed through the scripted client."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.cli = Path(cls.tmp.name) / "hefesto-cli"
        cls.cli.write_text(f"#!/bin/sh\nexec '{sys.executable}' '{FAKE}' \"$@\"\n", encoding="utf-8")
        cls.cli.chmod(cls.cli.stat().st_mode | stat.S_IXUSR)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_transcripts(self):
        for case_id in FAKE_CASES:
            family = case_id.split("-")[1].lower()
            path = workspace.MCP_ROOT / family / f"{case_id}.jsonl"
            with self.subTest(case=case_id):
                reports = replay.run_case(path, str(self.cli), None, False)
                self.assertEqual([(r.status, r.detail) for r in reports], [("pass", "")])

    def test_fake_clock_cases_are_left_to_their_harness(self):
        path = workspace.MCP_ROOT / "proto" / "MCP-PROTO-21.jsonl"
        self.assertEqual([r.status for r in replay.run_case(path, str(self.cli), None, False)], ["other"])

    def test_a_wrong_reply_fails(self):
        path = workspace.MCP_ROOT / "proto" / "MCP-PROTO-11.jsonl"
        text = path.read_text(encoding="utf-8").replace('"code": -32601', '"code": -32603', 1)
        with tempfile.TemporaryDirectory() as tmp:
            broken = Path(tmp) / "proto" / "MCP-PROTO-11.jsonl"
            broken.parent.mkdir()
            broken.write_text(text, encoding="utf-8")
            reports = replay.run_case(broken, str(self.cli), None, False)
        self.assertEqual(reports[0].status, "fail")
        self.assertIn("-32603", reports[0].detail)


if __name__ == "__main__":
    unittest.main()
