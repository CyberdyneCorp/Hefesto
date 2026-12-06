# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Tests of packaging/common/stage.py (m13-operations task 16.1).

Run with: python3 -m unittest discover -s tools/ops/tests -v
"""
from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
_SPEC = importlib.util.spec_from_file_location("stage", REPO / "packaging" / "common" / "stage.py")
stage = importlib.util.module_from_spec(_SPEC)
sys.modules["stage"] = stage  # dataclasses look their module up
_SPEC.loader.exec_module(stage)

MANIFEST = """
schema = "hefesto-stage/1"

[[executable]]
name = "hefesto-cli"
build_path = "src/cli/hefesto-cli"

[[technology]]
name = "minimum"
builtin = true

[[technology]]
name = "scmos"
source = "assets/technologies/scmos.tech"
optional = true

[[asset]]
source = "assets/fonts"
dest = "fonts"

[[asset]]
source = "assets/templates"
dest = "templates"
optional = true

[[licence]]
source = "LICENSE"
"""


def _write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


class StageTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        root = Path(self._tmp.name)
        self.source, self.build, self.out = root / "src", root / "build", root / "stage"
        self.manifest = root / "manifest.toml"
        _write(self.manifest, MANIFEST)
        _write(self.source / "LICENSE", "Apache-2.0\n")
        _write(self.source / "assets/fonts/A.ttf", "font a")
        _write(self.source / "assets/fonts/sub/B.ttf", "font b")
        _write(self.source / "assets/not-listed/secret.txt", "outside the manifest")
        _write(self.source / "README.md", "outside the manifest")
        _write(self.build / "src/cli/hefesto-cli", "#!binary")
        _write(self.build / "CMakeCache.txt", "outside the manifest")
        _write(self.build / "src/cli/libhefesto_cli.a", "outside the manifest")

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def _plan(self):
        return stage.read_plan(self.manifest, self.source, self.build, set())

    def _staged(self) -> set[str]:
        return {p.relative_to(self.out).as_posix() for p in self.out.rglob("*") if p.is_file()}

    def test_stages_every_entry_and_nothing_else(self) -> None:
        record = stage.stage(self._plan(), self.out, strict=False)
        expected = {"bin/hefesto-cli", "assets/fonts/A.ttf", "assets/fonts/sub/B.ttf", "licenses/LICENSE"}
        self.assertEqual(self._staged(), expected | {"stage-manifest.json"})
        self.assertEqual({f["path"] for f in record["files"]}, expected)
        self.assertEqual(record["builtin_technologies"], ["minimum"])
        self.assertEqual(record["skipped_optional"], ["scmos", "assets/templates"])

    def test_stage_manifest_records_size_and_digest(self) -> None:
        stage.stage(self._plan(), self.out, strict=False)
        record = json.loads((self.out / "stage-manifest.json").read_text(encoding="utf-8"))
        lic = next(f for f in record["files"] if f["path"] == "licenses/LICENSE")
        self.assertEqual(lic["size"], len("Apache-2.0\n"))
        self.assertEqual(lic["sha256"], hashlib.sha256(b"Apache-2.0\n").hexdigest())

    def test_optional_entry_is_staged_when_present(self) -> None:
        _write(self.source / "assets/templates/empty/template.json", "{}")
        record = stage.stage(self._plan(), self.out, strict=False)
        self.assertIn("assets/templates/empty/template.json", self._staged())
        self.assertEqual(record["skipped_optional"], ["scmos"])

    def test_missing_required_entry_fails_and_writes_nothing(self) -> None:
        (self.build / "src/cli/hefesto-cli").unlink()
        with self.assertRaisesRegex(stage.StageError, "hefesto-cli"):
            stage.stage(self._plan(), self.out, strict=False)
        self.assertFalse(self.out.exists())

    def test_strict_refuses_missing_optional_entries(self) -> None:
        with self.assertRaisesRegex(stage.StageError, "scmos"):
            stage.stage(self._plan(), self.out, strict=True)

    def test_existing_staging_folder_is_refused(self) -> None:
        self.out.mkdir()
        with self.assertRaisesRegex(stage.StageError, "already exists"):
            stage.stage(self._plan(), self.out, strict=False)

    @unittest.skipUnless(hasattr(os, "symlink"), "needs symbolic links")
    def test_symbolic_link_inside_an_asset_is_refused(self) -> None:
        os.symlink(self.source / "README.md", self.source / "assets/fonts/link.ttf")
        with self.assertRaisesRegex(stage.StageError, "symbolic link"):
            stage.stage(self._plan(), self.out, strict=False)

    def test_unknown_schema_is_refused(self) -> None:
        _write(self.manifest, 'schema = "other/1"\n')
        with self.assertRaisesRegex(stage.StageError, "schema"):
            self._plan()

    def test_cli_skips_an_executable_on_request(self) -> None:
        (self.build / "src/cli/hefesto-cli").unlink()
        code = stage.main(["--source", str(self.source), "--build", str(self.build), "--out", str(self.out),
                           "--manifest", str(self.manifest), "--skip-executable", "hefesto-cli"])
        self.assertEqual(code, 0)
        self.assertNotIn("bin/hefesto-cli", self._staged())


class RepositoryManifestTest(unittest.TestCase):
    """The real manifest names existing sources for every required entry."""

    def test_required_sources_exist(self) -> None:
        plan = stage.read_plan(stage.DEFAULT_MANIFEST, REPO, Path("/nonexistent-build"), set())
        missing = [e.label for e in plan.entries
                   if not e.optional and not e.dest.parts[0] == "bin" and not e.origin.exists()]
        self.assertEqual(missing, [])
        self.assertIn("minimum", plan.builtin)
        names = {e.label for e in plan.entries if e.dest.parts[0] == "bin"}
        self.assertEqual(names, {"hefesto", "hefesto-cli", "hefesto-simd"})


if __name__ == "__main__":
    unittest.main()
