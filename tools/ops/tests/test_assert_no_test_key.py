# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Tests of packaging/common/assert_no_test_key.py (m13-operations task 16.4).

Run with: python3 -m unittest discover -s tools/ops/tests -v
"""
from __future__ import annotations

import base64
import contextlib
import importlib.util
import io
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
_SPEC = importlib.util.spec_from_file_location(
    "assert_no_test_key", REPO / "packaging" / "common" / "assert_no_test_key.py")
check = importlib.util.module_from_spec(_SPEC)
sys.modules["assert_no_test_key"] = check
_SPEC.loader.exec_module(check)

KEY = bytes(range(100, 132))


class AssertNoTestKeyTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.bin = self.root / "bin"
        self.bin.mkdir()
        (self.bin / "hefesto-cli").write_bytes(b"\x7fELF" + bytes(64) + b"no key here")

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def _run(self, key_text: bytes | None) -> tuple[int, str]:
        key = self.root / "test-ed25519.pub"
        if key_text is not None:
            key.write_bytes(key_text)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = check.main(["--key", str(key), str(self.bin)])
        return code, out.getvalue()

    def test_key_formats_are_read(self) -> None:
        for text in (KEY, KEY.hex().encode() + b"\n", base64.b64encode(KEY) + b"\n",
                     b"ed25519:" + base64.b64encode(KEY) + b"\n",
                     b"hefesto-test-ed25519 " + KEY.hex().encode() + b"\n"):
            with self.subTest(text=text[:12]):
                path = self.root / "k"
                path.write_bytes(text)
                self.assertEqual(check.read_key(path), KEY)

    def test_repository_test_key_is_read(self) -> None:
        # Regression: the key ring's `<key id> <hex>` file was read as its id.
        path = REPO / "tests" / "data" / "ops" / "keys" / "test-ed25519.pub"
        key_id, hex_key = path.read_text(encoding="ascii").split()
        self.assertEqual(key_id, "hefesto-test-ed25519")
        self.assertEqual(check.read_key(path), bytes.fromhex(hex_key))

    def test_absent_key_passes(self) -> None:
        code, out = self._run(KEY.hex().encode())
        self.assertEqual(code, 0)
        self.assertIn("absent from 1 files", out)

    def test_embedded_raw_key_fails(self) -> None:
        (self.bin / "hefesto").write_bytes(b"prefix" + KEY + b"suffix")
        code, out = self._run(KEY.hex().encode())
        self.assertEqual(code, 1)
        self.assertIn("hefesto: raw bytes", out)

    def test_embedded_base64_key_fails(self) -> None:
        (self.bin / "nested").mkdir()
        (self.bin / "nested" / "release-keys.json").write_bytes(b'{"k":"' + base64.b64encode(KEY) + b'"}')
        code, out = self._run(KEY)
        self.assertEqual(code, 1)
        self.assertIn("release-keys.json: base64", out)

    def test_missing_key_file_is_an_error(self) -> None:
        # Regression (review of PR #189, finding 12): a missing key file
        # passed with a notice, so a moved key turned the check off.
        code, out = self._run(None)
        self.assertEqual(code, 2)
        self.assertIn("::error::", out)

    def test_malformed_key_file_is_an_error(self) -> None:
        code, out = self._run(b"not a key")
        self.assertEqual(code, 2)
        self.assertIn("::error::", out)


if __name__ == "__main__":
    unittest.main()
