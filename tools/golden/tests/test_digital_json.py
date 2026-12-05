# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The digital-json comparator of the DIGITAL golden cases (openspec/changes/m10-digital-flow design D16, task 6.2).

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import io
import sys
import unittest
from pathlib import Path

GOLDEN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(GOLDEN))

from compare import COMPARATORS, PAIRWISE, compare_bytes, digital_json  # noqa: E402


class DigitalJsonTest(unittest.TestCase):
    def test_registered_with_arguments(self):
        for name in ("digital-json", "digital-json:keys", "digital-json:tol=1e-6/0", "digital-json:keys,tol=0/1"):
            with self.subTest(name=name):
                self.assertIn(name, COMPARATORS)
                self.assertIn(name, PAIRWISE)
        for bad in ("digital-json:", "digital-json:tol=x", "digital-json:tol=-1/0", "digital-json:keys,keys",
                    "digital-json:sorted"):
            with self.subTest(name=bad):
                self.assertNotIn(bad, COMPARATORS)
                self.assertNotIn(bad, PAIRWISE)

    def test_self_test_passes(self):
        self.assertEqual(digital_json.self_test(io.StringIO()), 0)

    def test_numbers_keep_their_source_text(self):
        self.assertFalse(compare_bytes(b"[1e3]", b"[1000]", "digital-json").equal)
        self.assertFalse(compare_bytes(b"[0.30]", b"[0.3]", "digital-json").equal)
        self.assertTrue(compare_bytes(b"[0.30]", b"[0.3]", "digital-json:tol=0/0").equal)
        self.assertEqual(digital_json.canonical(b'{"a":0.30,"b":[]}'), b'{\n "a": 0.30,\n "b": []\n}\n')

    def test_difference_names_the_json_path(self):
        exp = b'{"views": {"lib": {"*_tt_025C_1v80": [{"path": "lib/__tt_025C_1v80/spm.lib", "bytes": 10}]}}}'
        act = exp.replace(b'"bytes": 10', b'"bytes": 11')
        result = compare_bytes(exp, act, "digital-json")
        self.assertFalse(result.equal)
        self.assertIn('$.views.lib["*_tt_025C_1v80"][0].bytes: expected 10, got 11', result.detail)

    def test_keys_mode_sorts_members_at_every_depth(self):
        exp = b'{"a": {"x": 1, "y": [ {"q": 1, "p": 2} ]}, "b": 2}'
        act = b'{"b": 2, "a": {"y": [{"p": 2, "q": 1}], "x": 1}}'
        self.assertFalse(compare_bytes(exp, act, "digital-json").equal)
        self.assertTrue(compare_bytes(exp, act, "digital-json:keys").equal)

    def test_tolerance_keeps_infinities_and_nan_exact(self):
        tol = "digital-json:tol=1/1"
        self.assertTrue(compare_bytes(b"[Infinity, NaN]", b"[Infinity, NaN]", tol).equal)
        self.assertFalse(compare_bytes(b"[Infinity]", b"[-Infinity]", tol).equal)
        self.assertFalse(compare_bytes(b"[NaN]", b"[0]", tol).equal)

    def test_literals_are_not_numbers(self):
        self.assertFalse(compare_bytes(b"[true]", b"[1]", "digital-json:tol=1/1").equal)
        self.assertFalse(compare_bytes(b"[null]", b'["null"]', "digital-json").equal)

    def test_trailing_data_is_not_json(self):
        self.assertTrue(digital_json.canonical(b'{} {}').startswith(b"<not json>"))
        self.assertTrue(compare_bytes(b'{} {}', b'{} {}', "digital-json").equal)
        self.assertFalse(compare_bytes(b'{}', b'{} x', "digital-json").equal)


if __name__ == "__main__":
    unittest.main()
