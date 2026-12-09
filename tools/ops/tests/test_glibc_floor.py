# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The Linux packages agree on the glibc floor (m13-operations task 16.2;
spec hefesto-build-and-distribution: glibc 2.31 or later).

Regression (review of PR #189, finding 7): the .deb declared
libc6 (>= 2.28) while AppRun refuses glibc < 2.31, so the .deb installed on
hosts where spawns with a working folder fail (posix_spawn_file_actions_
addchdir_np is glibc 2.29).

Run with: python3 -m unittest discover -s tools/ops/tests -v
"""
from __future__ import annotations

import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]


def apprun_floor() -> str:
    text = (REPO / "packaging" / "linux" / "AppRun").read_text(encoding="utf-8")
    match = re.search(r"^min_glibc=([0-9.]+)$", text, re.MULTILINE)
    assert match, "AppRun has no min_glibc line"
    return match.group(1)


def deb_floor() -> str:
    text = (REPO / "packaging" / "linux" / "deb" / "control.in").read_text(encoding="utf-8")
    match = re.search(r"libc6 \(>= ([0-9.]+)\)", text)
    assert match, "control.in has no libc6 dependency"
    return match.group(1)


class GlibcFloorTest(unittest.TestCase):
    def test_deb_and_appimage_share_the_floor(self) -> None:
        self.assertEqual(deb_floor(), apprun_floor())

    def test_floor_is_the_spec_floor(self) -> None:
        self.assertEqual(apprun_floor(), "2.31")


if __name__ == "__main__":
    unittest.main()
