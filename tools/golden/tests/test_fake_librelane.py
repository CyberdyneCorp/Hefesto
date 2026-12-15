# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Self-test of the scripted fake ``librelane`` (tools/golden/fake_librelane/; openspec/changes/m10-digital-flow
task 6.4): version query, step-directory naming against the committed 3.0.17 fixture, growth step by step, exit
statuses, the deferred-error shape, resume, and signal handling with timestamps."""
from __future__ import annotations

import json
import os
import signal
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
GOLDEN = HERE.parent
REPO = GOLDEN.parents[1]
FAKE = GOLDEN / "fake_librelane" / "fake_librelane.py"
FIXTURE = REPO / "tests" / "golden" / "DIGITAL" / "fixtures" / "librelane-3.0.17" / "sky130A" / "spm" / "runs" / "fixture"

sys.path.insert(0, str(FAKE.parent))
import fake_librelane  # noqa: E402


class FakeLibreLaneTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.design = Path(self.tmp.name).resolve() / "spm"
        self.design.mkdir()
        (self.design / "config.yaml").write_text("DESIGN_NAME: spm\n", encoding="utf-8")

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def scenario(self, **members) -> dict:
        path = Path(self.tmp.name) / "scenario.json"
        path.write_text(json.dumps(members), encoding="utf-8")
        return {**os.environ, "FAKE_LIBRELANE_SCENARIO": str(path)}

    def run_fake(self, env: dict, *args: str, timeout: int = 60) -> subprocess.CompletedProcess:
        return subprocess.run([sys.executable, str(FAKE), *args], cwd=self.design, env=env, capture_output=True,
                              text=True, timeout=timeout, check=False)

    def flow(self, env: dict, tag: str = "RUN_T", *extra: str) -> subprocess.CompletedProcess:
        return self.run_fake(env, "--manual-pdk", "--pdk-root", "/pdks", "--pdk", "sky130A", "--run-tag", tag, *extra,
                             str(self.design / "config.yaml"))

    def events(self, tag: str = "RUN_T") -> list[dict]:
        text = (self.design / "runs" / tag / "fake-events.jsonl").read_text(encoding="utf-8")
        return [json.loads(line) for line in text.splitlines()]

    def test_bare_version(self) -> None:
        done = self.run_fake(self.scenario(version="3.1.0"), "--bare-version")
        self.assertEqual((done.returncode, done.stdout), (0, "3.1.0\n"))
        failed = self.run_fake(self.scenario(version="", version_exit=3, version_stderr="broken"), "--bare-version")
        self.assertEqual(failed.returncode, 3)
        self.assertIn("broken", failed.stderr)

    def test_slug_matches_the_fixture_naming(self) -> None:
        steps = json.loads(fake_librelane.STEPS_ASSET.read_text(encoding="utf-8"))["flows"]["Classic"]["steps"]
        slugs = {fake_librelane.step_slug(s["id"]) for s in steps}
        names = [d.name for d in FIXTURE.iterdir() if d.is_dir() and d.name[0].isdigit()]
        self.assertEqual(len(names), 76)
        for name in names:
            self.assertIn(name.split("-", 1)[1], slugs, name)
        self.assertEqual(fake_librelane.step_slug("OpenROAD.GlobalRouting"), "openroad-globalrouting")
        self.assertEqual(fake_librelane.step_slug("A  b..c$d"), "a-b-cd")

    def test_full_classic_flow_with_padding_and_final(self) -> None:
        done = self.flow(self.scenario(step_delay=0))
        self.assertEqual(done.returncode, 0, done.stderr)
        run = self.design / "runs" / "RUN_T"
        self.assertTrue((run / "39-openroad-globalrouting" / "state_out.json").is_file())
        self.assertTrue((run / "01-verilator-lint").is_dir())
        self.assertTrue((run / "final" / "metrics.json").is_file())
        argv = json.loads((run / "fake-argv.json").read_text(encoding="utf-8"))
        self.assertEqual((argv["cwd"], argv["argv"][-1]), (str(self.design), str(self.design / "config.yaml")))

    def test_statuses(self) -> None:
        self.assertEqual(self.flow(self.scenario(steps=3, step_delay=0, exit=1, deferred_error=True)).returncode, 1)
        run = self.design / "runs" / "RUN_T"
        self.assertTrue((run / "final" / "metrics.json").is_file())
        self.assertGreater((run / "error.log").stat().st_size, 0)
        self.assertEqual(self.flow(self.scenario(steps=5, step_delay=0, fail_at=2), "RUN_F").returncode, 1)
        self.assertFalse((self.design / "runs" / "RUN_F" / "final").exists())
        self.assertFalse((self.design / "runs" / "RUN_F" / "2-yosys-jsonheader").exists())  # padded to one digit
        self.assertTrue((self.design / "runs" / "RUN_F" / "2-checker-linttimingconstructs").is_dir())

    def test_resume_continues_after_the_last_finished_step(self) -> None:
        self.flow(self.scenario(steps=4, step_delay=0, fail_at=3))
        self.flow(self.scenario(steps=4, step_delay=0))
        starts = [e["ordinal"] for e in self.events() if e["event"] == "step"]
        self.assertEqual(starts, [1, 2, 3, 3, 4])

    def test_fixture_replay_copies_real_directories(self) -> None:
        done = self.flow(self.scenario(fixture=str(FIXTURE), step_delay=0))
        self.assertEqual(done.returncode, 0, done.stderr)
        run = self.design / "runs" / "RUN_T"
        self.assertEqual(sorted(d.name for d in run.iterdir() if d.name[0].isdigit()),
                         sorted(d.name for d in FIXTURE.iterdir() if d.is_dir() and d.name[0].isdigit()))
        self.assertTrue((run / "final" / "metrics.json").is_file())

    def test_ignored_interrupt_then_termination(self) -> None:
        env = self.scenario(steps=3, step_delay=0, hang_at=2, signals={"SIGINT": "ignore", "SIGTERM": "exit"})
        proc = subprocess.Popen([sys.executable, str(FAKE), "--run-tag", "RUN_S", str(self.design / "config.yaml")],
                                cwd=self.design, env=env)
        events = self.design / "runs" / "RUN_S" / "fake-events.jsonl"
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline and (not events.exists() or "hang" not in events.read_text()):
            time.sleep(0.05)
        proc.send_signal(signal.SIGINT)
        time.sleep(0.3)
        self.assertIsNone(proc.poll())
        proc.send_signal(signal.SIGTERM)
        self.assertEqual(proc.wait(timeout=30), 128 + signal.SIGTERM)
        kinds = [(e["event"], e.get("signal")) for e in self.events("RUN_S")]
        self.assertIn(("signal", "SIGINT"), kinds)
        self.assertEqual(kinds[-2:], [("signal", "SIGTERM"), ("exit", None)])
        times = [e["t"] for e in self.events("RUN_S")]
        self.assertEqual(times, sorted(times))


if __name__ == "__main__":
    unittest.main()
