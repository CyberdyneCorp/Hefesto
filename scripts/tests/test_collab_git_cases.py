# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The real-git cases work in the folder that scripts/collab_git_cases.py gives them, on macOS too."""

import os
import subprocess
import tempfile
import unittest
from pathlib import Path

CASES = Path(__file__).resolve().parents[2] / "tests" / "golden" / "COLLAB" / "cases"

# macOS's mktemp takes the user's own temporary folder, not TMPDIR, when it gets no template.
MACOS_MKTEMP = """#!/bin/sh
if [ "$#" -eq 1 ] && [ "$1" = -d ]; then
  mkdir -p "$OUTSIDE/tmp.1" && echo "$OUTSIDE/tmp.1"
else
  PATH="$REAL_PATH" exec mktemp "$@"
fi
"""


class WorkFolder(unittest.TestCase):
    def test_every_case_works_below_tmpdir(self):
        scripts = sorted(CASES.glob("COLLAB-GIT-*/input/steps.sh"))
        self.assertEqual(len(scripts), 3)
        for script in scripts:
            line = next(row for row in script.read_text(encoding="utf-8").splitlines() if row.startswith("work="))
            with self.subTest(script=script.parts[-3]), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                for name in ("bin", "inside", "outside"):
                    (root / name).mkdir()
                fake = root / "bin" / "mktemp"
                fake.write_text(MACOS_MKTEMP, encoding="utf-8")
                fake.chmod(0o755)
                env = dict(os.environ, TMPDIR=str(root / "inside"), OUTSIDE=str(root / "outside"),
                           REAL_PATH=os.environ["PATH"], PATH=f"{root / 'bin'}{os.pathsep}{os.environ['PATH']}")
                done = subprocess.run(["sh", "-euc", f'{line}\nprintf %s "$work"'], env=env, capture_output=True,
                                      text=True, check=True)
                self.assertEqual(Path(done.stdout).parent, root / "inside")
                self.assertTrue(Path(done.stdout).is_dir())


if __name__ == "__main__":
    unittest.main()
