# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The MCP-SDK catalogue, the pinned wheel check and the fake-clock hand-off of mcp_client, without the SDK.

Run from tools/golden: python3 -m unittest discover -s mcp_sdk/tests -t . -v

cap:agent-mcp-server req:Protocol version and capabilities
"""
from __future__ import annotations

import ast
import hashlib
import os
import stat
import sys
import tempfile
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[2]
if str(GOLDEN) not in sys.path:
    sys.path.insert(0, str(GOLDEN))

from mcp_client import replay  # noqa: E402
from mcp_sdk import catalogue, install  # noqa: E402

SPEC = GOLDEN.parents[1] / "openspec" / "specs" / "agent-mcp-server" / "spec.md"
CASES_PY = GOLDEN / "mcp_sdk" / "cases.py"
PROTO = GOLDEN.parents[1] / "tests" / "golden" / "AGENT" / "mcp" / "proto"


class CatalogueTest(unittest.TestCase):
    def test_ids_are_01_to_08(self):
        self.assertEqual([c.id for c in catalogue.CASES], [f"MCP-SDK-{n:02d}" for n in range(1, 9)])

    def test_requirements_are_spec_headings(self):
        headings = {line.removeprefix("### Requirement: ").strip()
                    for line in SPEC.read_text(encoding="utf-8").splitlines() if line.startswith("### Requirement: ")}
        for case in catalogue.CASES:
            for requirement in case.requirements:
                with self.subTest(case=case.id):
                    self.assertIn(requirement, headings)

    def test_every_case_has_its_coroutine(self):
        tree = ast.parse(CASES_PY.read_text(encoding="utf-8"))
        coroutines = {node.name for node in tree.body if isinstance(node, ast.AsyncFunctionDef)}
        for case in catalogue.CASES:
            self.assertIn(case.function, coroutines)

    def test_header_enables_the_case_classes(self):
        header = catalogue.by_id("MCP-SDK-08").header()
        self.assertEqual(header["setup"], [{"enable": {"classes": "read,edit,run"}}])
        self.assertEqual(header["generate"][0]["count"], 300)

    def test_the_sdk_is_not_imported_by_the_catalogue(self):
        self.assertNotIn("import mcp", (GOLDEN / "mcp_sdk" / "catalogue.py").read_text(encoding="utf-8"))


class InstallTest(unittest.TestCase):
    def test_pin_is_read_from_pins_toml(self):
        entry = install.pin()
        self.assertEqual(install.wheel_name(entry), f"mcp-{entry['version']}-py3-none-any.whl")

    def test_wrong_hash_is_refused(self):
        entry = {"url": "https://example.invalid/mcp-0-py3-none-any.whl", "sha256": hashlib.sha256(b"a").hexdigest()}
        install.verify(b"a", entry)
        with self.assertRaises(SystemExit):
            install.verify(b"b", entry)


class FakeClockHandOffTest(unittest.TestCase):
    """mcp_client/replay.py hands MCP-PROTO-19..23 to proto_replay_test.cpp (task 14.8)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def _script(self, name: str, body: str) -> Path:
        path = self.dir / name
        path.write_text(f"#!{sys.executable}\nimport sys\n{body}\n", encoding="utf-8")
        path.chmod(path.stat().st_mode | stat.S_IEXEC)
        return path

    def test_without_the_unit_test_binary_the_case_is_other(self):
        report = replay.run_fake_clock("MCP-PROTO-19", None)
        self.assertEqual(report.status, "other")

    def test_the_binary_verdict_is_reported(self):
        good = self._script("good", "print('All tests passed'); sys.exit(0)")
        bad = self._script("bad", "print('FAILED'); sys.exit(1)")
        none = self._script("none", "print('No test cases matched'); sys.exit(0)")
        self.assertEqual(replay.run_fake_clock("MCP-PROTO-19", good).status, "pass")
        self.assertEqual(replay.run_fake_clock("MCP-PROTO-19", bad).status, "fail")
        self.assertEqual(replay.run_fake_clock("MCP-PROTO-19", none).status, "fail")

    def test_the_binary_is_found_next_to_hefesto_cli(self):
        cli = self.dir / "build" / "src" / "cli" / "hefesto-cli"
        tests = self.dir / "build" / "tests" / "unit" / "mcp" / "hefesto_mcp_tests"
        for path in (cli, tests):
            path.parent.mkdir(parents=True)
            path.write_text("", encoding="utf-8")
        self.assertEqual(replay.find_unit_tests(str(cli), None), tests.resolve())
        self.assertIsNone(replay.find_unit_tests(str(cli), os.fspath(self.dir / "missing")))

    def test_every_fake_clock_transcript_names_its_harness(self):
        for number in range(19, 24):
            path = PROTO / f"MCP-PROTO-{number}.jsonl"
            with self.subTest(case=number):
                self.assertIn('"harness": "fake-clock"', path.read_text(encoding="utf-8").splitlines()[0])


if __name__ == "__main__":
    unittest.main()
