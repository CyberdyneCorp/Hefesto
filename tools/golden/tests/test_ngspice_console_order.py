# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The reference ngspice console of the SCHEM-SIM and SIM capture drivers keeps ngspice's own line order.

Both drivers send ngspice's stdout and stderr to one log. With a block-buffered stdout, stderr notes land
wherever stdout happens to be flushed, and ngspice flushes stdout on a CPU-time timer when it prints its
'Reference value' progress text (frontend/outitf.c), so SCHEM-SIM-10's ngspice.txt put its
'Note: v1: dc value used for op ...' lines at a different place on some runs. The drivers now run ngspice
under ``stdbuf -oL`` and set ``norefvalue`` in the run's .spiceinit.

[cap:hefesto-testing-strategy][req:Golden compatibility suite]
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
sys.path.insert(0, str(GOLDEN / "authoring"))

import schem_cases  # noqa: E402
import sim_cases  # noqa: E402

SCHEM_DRIVER = REPO / "tests" / "golden" / "SCHEM" / "cases" / "SCHEM-SIM-10" / "input" / "run.sh"
SIM_DRIVER = REPO / "tests" / "golden" / "SIM" / "cases" / "SIM-ENG-01" / "input" / "run.sh"
# A transient whose voltage source makes ngspice print a stderr note in the middle of its stdout console.
DECK = """* console order
v1 in 0 dc 1 pulse(0 1 1n 1n 1n 5n 10n)
r1 in out 1k
c1 out 0 1p
.control
tran 0.1n 20n
echo "CSV done,1"
.endc
.end
"""
NOTE = "Note: v1: dc value used for op instead of transient time=0 value."
CAN_RUN = shutil.which("ngspice") is not None and shutil.which("stdbuf") is not None


def drivers() -> list[Path]:
    return sorted((REPO / "tests" / "golden" / "SCHEM" / "cases").glob("SCHEM-SIM-*/input/run.sh")) + sorted(
        (REPO / "tests" / "golden" / "SIM" / "cases").glob("*/input/run.sh"))


def shell_function(script: str, name: str) -> str:
    match = re.search(rf"^{name}\(\) \{{\n.*?^\}}\n", script, re.MULTILINE | re.DOTALL)
    assert match, name
    return match.group(0)


class NgspiceConsoleOrderTest(unittest.TestCase):
    def test_every_merged_ngspice_run_is_line_buffered(self):
        for path in drivers():
            text = path.read_text(encoding="utf-8")
            for line in text.splitlines():
                if re.search(r"\bngspice -b\b", line) and not line.lstrip().startswith("#"):
                    with self.subTest(driver=str(path.relative_to(REPO)), line=line):
                        self.assertIn("stdbuf -oL ngspice -b", line)

    def test_generated_spiceinit_drops_the_timed_progress_text(self):
        self.assertIn('echo "set norefvalue"', schem_cases.SIM_DRIVER_HEAD)
        self.assertIn('echo "set norefvalue"', sim_cases.PROLOGUE)
        self.assertIn('echo "set norefvalue"', shell_function(SCHEM_DRIVER.read_text(encoding="utf-8"), "spice"))
        self.assertIn('echo "set norefvalue"', shell_function(SIM_DRIVER.read_text(encoding="utf-8"), "init"))

    def _run(self, functions: str, call: str, work: Path) -> None:
        script = "\n".join(["set -e", f"cd {work}", functions.replace("/work/", f"{work}/"), call, ""])
        subprocess.run(["sh", "-c", script], check=True, capture_output=True, timeout=120,
                       env={**os.environ, "LC_ALL": "C"})

    def _assert_program_order(self, console: str) -> None:
        # ngspice prints 'Circuit:' (stdout) while it parses the deck and the note (stderr) when the transient
        # starts: a block-buffered stdout writes 'Circuit:' only at exit, after the note.
        self.assertIn(NOTE, console)
        self.assertLess(console.index("Circuit: * console order"), console.index(NOTE), console)
        self.assertLess(console.index(NOTE), console.index("CSV done,1"), console)
        self.assertNotIn("Reference value", console)

    @unittest.skipUnless(CAN_RUN, "needs ngspice and stdbuf on PATH")
    def test_schem_sim_spice_console_in_program_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            (work / "out").mkdir()
            (work / "out" / "d.cir").write_text(DECK, encoding="utf-8")
            spice = shell_function(SCHEM_DRIVER.read_text(encoding="utf-8"), "spice")
            self._run(f"mkdir -p {work}/runs\n: > out/ngspice.txt\n" + spice, "spice simulate d.cir", work)
            console = (work / "out" / "ngspice.txt").read_text(encoding="utf-8")
            self.assertTrue(console.startswith("== simulate: exit 0\n"), console)
            self._assert_program_order(console)

    @unittest.skipUnless(CAN_RUN, "needs ngspice and stdbuf on PATH")
    def test_sim_ng_console_in_program_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            (work / "input" / "ref").mkdir(parents=True)
            (work / "out").mkdir()
            (work / "input" / "ref" / "d.cir").write_text(DECK, encoding="utf-8")
            text = SIM_DRIVER.read_text(encoding="utf-8")
            functions = shell_function(text, "init") + shell_function(text, "ng")
            self._run(": > out/values.csv\n: > out/messages.txt\n: > out/exit.csv\n" + functions, "ng d d", work)
            self._assert_program_order((work / "runs" / "d.log").read_text(encoding="utf-8"))
            self.assertEqual((work / "out" / "values.csv").read_text(encoding="utf-8"), "done,1\n")


if __name__ == "__main__":
    unittest.main()
