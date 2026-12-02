# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""tools/golden/plot_validate.py: Ghostscript and resvg on the plot files (m10-plot-route task 2.8,
design D2: CI-only tools pinned in pins.toml). The tools are replaced by stub scripts here.

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import contextlib
import io
import json
import re
import stat
import sys
import tempfile
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(GOLDEN))

import plot_validate  # noqa: E402
from goldenlib.pins import load_pins  # noqa: E402

WORKFLOW = GOLDEN.parents[1] / ".github" / "workflows" / "golden-capture.yml"

# A stub gs: writes one page to -sOutputFile; reports a PostScript error for a file containing "BAD",
# and exits 1 for a file containing "EXIT".
FAKE_GS = """#!/usr/bin/env python3
import sys
out = next(a.split("=", 1)[1] for a in sys.argv if a.startswith("-sOutputFile="))
text = open(sys.argv[-1]).read()
if "BAD" in text:
    print("Error: /undefined in foo")
    sys.exit(0)
if "EXIT" in text:
    sys.exit(1)
open(out.replace("%d", "1"), "wb").write(b"P6 1 1 255 xyz")
"""
# A stub resvg: renders unless the file is not well formed (no closing tag).
FAKE_RESVG = """#!/usr/bin/env python3
import sys
text = open(sys.argv[1]).read()
if "</svg>" not in text:
    print("Error: SVG data parsing failed", file=sys.stderr)
    sys.exit(1)
open(sys.argv[2], "wb").write(b"png")
"""


def stub(directory: Path, name: str, text: str) -> str:
    path = directory / name
    path.write_text(text, encoding="utf-8")
    path.chmod(path.stat().st_mode | stat.S_IXUSR)
    return str(path)


class PlotValidateTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.gs = stub(self.root, "gs", FAKE_GS)
        self.resvg = stub(self.root, "resvg", FAKE_RESVG)
        self.files = self.root / "files"
        (self.files / "a").mkdir(parents=True)

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, name: str, text: str) -> Path:
        path = self.files / name
        path.write_text(text, encoding="utf-8")
        return path

    def run_main(self, *args: str) -> tuple[int, str]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
            status = plot_validate.main([*args, "--gs", self.gs, "--resvg", self.resvg])
        return status, out.getvalue()

    def test_good_files_pass(self):
        self.write("a/x.ps", "%!PS\nshowpage\n")
        self.write("v.svg", "<svg></svg>")
        status, text = self.run_main("--ps", str(self.files), "--svg", str(self.files), "--out", str(self.root / "o"))
        self.assertEqual(status, 0, text)
        self.assertIn("2 of 2 files passed.", text)
        verdicts = json.loads((self.root / "o" / "verdicts.json").read_text(encoding="utf-8"))
        self.assertEqual([(Path(v["path"]).name, v["tool"], v["ok"]) for v in verdicts],
                         [("x.ps", "ghostscript", True), ("v.svg", "resvg", True)])
        self.assertTrue((self.root / "o" / "summary.md").is_file())

    def test_postscript_error_fails_even_with_exit_zero(self):
        self.write("a/x.ps", "BAD")
        status, text = self.run_main("--ps", str(self.files))
        self.assertEqual(status, 1)
        self.assertIn("FAIL", text)
        self.assertIn("Error: /undefined", text)

    def test_ghostscript_exit_status_fails(self):
        self.write("x.ps", "EXIT")
        self.assertEqual(self.run_main("--ps", str(self.files / "x.ps"))[0], 1)

    def test_empty_postscript_file_is_skipped(self):
        """MISC-PLOT-11's captured x.ps is empty: Magic crashed after creating it (Q-MISC-103)."""
        self.write("x.ps", "")
        status, text = self.run_main("--ps", str(self.files))
        self.assertEqual(status, 0)
        self.assertIn("empty file, skipped", text)

    def test_known_invalid_magic_capture_passes_only_with_its_error(self):
        """Magic's MISC-PLOT-03 c.ps is invalid PostScript (Q-MISC-42: `(lab(1)` unescaped)."""
        expected = self.files / "MISC-PLOT-03" / "expected"
        expected.mkdir(parents=True)
        self.write("MISC-PLOT-03/expected/c.ps", "BAD")
        status, text = self.run_main("--ps", str(self.files))
        self.assertEqual(status, 0, text)
        self.assertIn("expected PostScript error (Q-MISC-42", text)
        self.write("MISC-PLOT-03/expected/c.ps", "%!PS\nshowpage\n")
        status, text = self.run_main("--ps", str(self.files))
        self.assertEqual(status, 1, text)
        self.assertIn("it rendered", text)

    def test_replayed_file_with_a_known_name_is_not_exempt(self):
        self.write("a/c.ps", "BAD")
        self.assertEqual(self.run_main("--ps", str(self.files))[0], 1)

    def test_svg_parse_error_fails(self):
        self.write("v.svg", "<svg>")
        status, text = self.run_main("--svg", str(self.files))
        self.assertEqual(status, 1)
        self.assertIn("| resvg | FAIL |", text)

    def test_missing_tool_fails(self):
        self.write("x.ps", "%!PS\n")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            status = plot_validate.main(["--ps", str(self.files), "--gs", str(self.root / "no-gs")])
        self.assertEqual(status, 1)
        self.assertIn("not found", out.getvalue())

    def test_nothing_found_fails(self):
        self.assertEqual(self.run_main("--ps", str(self.files))[0], 1)

    def test_svg_paths_only_select_svg_files(self):
        self.write("a/x.ps", "%!PS\n")
        self.write("a/v.svg", "<svg></svg>")
        self.assertEqual([p.name for p in plot_validate.find_files([self.files], ".svg")], ["v.svg"])
        self.assertEqual([p.name for p in plot_validate.find_files([self.files], ".ps")], ["x.ps"])


class PlotValidatePinsTest(unittest.TestCase):
    """Both tools are pinned with an exact version, a checksum and their licence, and are CI-only."""

    def test_ci_tools_are_pinned(self):
        pins = load_pins()["ci_tools"]
        for name in ("ghostscript", "resvg"):
            with self.subTest(tool=name):
                pin = pins[name]
                self.assertRegex(pin["version"], r"^\d+\.\d+\.\d+$")
                self.assertRegex(pin["sha256"], r"^[0-9a-f]{64}$")
                self.assertRegex(pin["upstream_commit"], r"^[0-9a-f]{40}$")
                self.assertIn(pin["version"], pin["url"])
                self.assertTrue(pin["licence"])
                self.assertEqual(pin["use"], "ci-only")

    def test_ci_tool_lines(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(plot_validate.main(["--ci-tool", "resvg"]), 0)
        pin = load_pins()["ci_tools"]["resvg"]
        self.assertEqual(out.getvalue(), f"version={pin['version']}\nurl={pin['url']}\nsha256={pin['sha256']}\n")

    def test_workflow_uses_the_pins(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("plot-validate", re.search(r"options: \[(.*)\]", text).group(1))
        self.assertIn("tools/golden/plot_validate.py", text)
        self.assertIn("--ci-tool ghostscript", text)
        self.assertIn("--ci-tool resvg", text)


if __name__ == "__main__":
    unittest.main()
