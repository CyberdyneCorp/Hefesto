# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Unit tests of tests/e2e/beta/run_beta.py (m9-lvs-simulation task 20.2)."""
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("run_beta", HERE.parent / "run_beta.py")
BETA = importlib.util.module_from_spec(SPEC)
sys.modules["run_beta"] = BETA
SPEC.loader.exec_module(BETA)


def touch(root: Path, rel: str) -> Path:
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("x", encoding="utf-8")
    return path


class EngineBin(unittest.TestCase):
    def test_engine_keeps_the_adapter_runpath_layout(self):
        # Regression (M9 R10): the adapter's Linux runpath is $ORIGIN/../../third_party/ngspice, so a copy
        # of the adapter in a flat <work>/bin could not load libngspice-hefesto (worker exit status 4).
        with tempfile.TemporaryDirectory() as tmp:
            build = Path(tmp) / "build"
            cli = touch(build, "src/cli/hefesto-cli")
            touch(build, "src/simd/hefesto-simd")
            touch(build, "src/simd/hefesto-ngspice-adapter.so")
            touch(build, "third_party/ngspice/libngspice-hefesto.so.47")
            work = Path(tmp) / "work"
            runner = BETA.engine_cli(str(cli), work)
            self.assertIsNotNone(runner)
            for name in ("hefesto-cli", "hefesto-simd", "hefesto-ngspice-adapter.so"):
                self.assertTrue((runner.parent / name).is_file(), name)
            runpath = runner.parent / ".." / ".." / "third_party" / "ngspice" / "libngspice-hefesto.so.47"
            self.assertTrue(runpath.is_file())

    def test_install_layout_keeps_the_library_beside_the_adapter(self):
        with tempfile.TemporaryDirectory() as tmp:
            prefix = Path(tmp) / "prefix"
            cli = touch(prefix, "bin/hefesto-cli")
            touch(prefix, "bin/hefesto-simd")
            touch(prefix, "lib/hefesto-ngspice-adapter.so")
            touch(prefix, "lib/libngspice-hefesto.so.47")
            runner = BETA.engine_cli(str(cli), Path(tmp) / "work")
            self.assertTrue((runner.parent / "libngspice-hefesto.so.47").is_file())

    def test_no_engine_no_bin(self):
        with tempfile.TemporaryDirectory() as tmp:
            cli = touch(Path(tmp) / "build", "src/cli/hefesto-cli")
            self.assertIsNone(BETA.engine_cli(str(cli), Path(tmp) / "work"))


if __name__ == "__main__":
    unittest.main()
