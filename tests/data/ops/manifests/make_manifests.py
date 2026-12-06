#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Regenerate the test update manifests and their signature files.

openspec/changes/m13-operations tasks.md 8.4: the manifests of this folder
are signed with the TEST ONLY key (tests/data/ops/keys/test-ed25519.key) by
tools/ops/sign_manifest.py. Run from anywhere:

    python3 tests/data/ops/manifests/make_manifests.py

The output is deterministic (Ed25519 signatures are deterministic), so a
rerun changes nothing unless this script or the key changes.
"""
from __future__ import annotations

import hashlib
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(ROOT / "tools" / "ops"))

import sign_manifest  # noqa: E402  (tools/ops/sign_manifest.py)

KEY = ROOT / "tests" / "data" / "ops" / "keys" / "test-ed25519.key"
FEED = "https://127.0.0.1:8443"
# Every artifact is 4096 zero bytes, so tests can rebuild it in memory.
DIGEST = hashlib.sha256(bytes(4096)).hexdigest()


def artifacts(version: str) -> list[dict]:
    out = []
    for platform, arch, kind, ext in (
        ("macos", "arm64", "macos-zip", "macos-arm64.zip"),
        ("linux", "x86_64", "appimage", "x86_64.AppImage"),
        ("linux", "aarch64", "appimage", "aarch64.AppImage"),
        ("linux", "x86_64", "deb", "amd64.deb"),
        ("linux", "aarch64", "deb", "arm64.deb"),
    ):
        out.append({
            "platform": platform,
            "arch": arch,
            "kind": kind,
            "url": f"{FEED}/artifacts/hefesto-{version}-{ext}",
            "size": 4096,
            "sha256": DIGEST,
        })
    return out


def manifest(channel: str, version: str, published: str) -> dict:
    return {
        "format": "hefesto-update/1",
        "channel": channel,
        "version": version,
        "published": published,
        "minimum_os": {"macos": "14.0", "linux": "2.28"},
        "notes_url": f"{FEED}/notes/{version}.html",
        "key_id": "hefesto-test-ed25519",
        "artifacts": artifacts(version),
    }


CASES = {
    "stable.json": manifest("stable", "1.2.0", "2026-12-01T00:00:00Z"),
    "stable-old.json": manifest("stable", "1.1.9", "2026-11-01T00:00:00Z"),
    "beta.json": manifest("beta", "1.3.0-beta.2", "2026-12-02T00:00:00Z"),
}


def main() -> int:
    key_id, seed = sign_manifest.read_key(KEY)
    for name, content in CASES.items():
        data = (json.dumps(content, indent=2) + "\n").encode("ascii")
        (HERE / name).write_bytes(data)
        (HERE / (name + ".sig")).write_text(sign_manifest.signature_line(data, key_id, seed), encoding="ascii")
    # "Manifest altered after signing": one byte of the version changed, the
    # original signature kept.
    original = (HERE / "stable.json").read_bytes()
    altered = original.replace(b'"version": "1.2.0"', b'"version": "1.3.0"', 1)
    assert altered != original
    (HERE / "stable-altered.json").write_bytes(altered)
    (HERE / "stable-altered.json.sig").write_bytes((HERE / "stable.json.sig").read_bytes())
    return 0


if __name__ == "__main__":
    sys.exit(main())
