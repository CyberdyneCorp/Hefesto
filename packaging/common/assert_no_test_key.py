#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Fail when a package binary contains the TEST ONLY update public key.

m13-operations design D7 and task 16.4: packages are built with
HEFESTO_OPS_TEST_KEYS=OFF, so the test key of tests/data/ops/keys must not be
embedded in any shipped file. The key file may hold the 32 raw bytes, 64 hex
digits or base64 (optionally after a "<name>:" prefix); every one of those
encodings is searched for in every file given (folders are walked).

Usage:
    assert_no_test_key.py --key tests/data/ops/keys/test-ed25519.pub <file or folder>...

Exit status: 0 when the key is absent (or the key file does not exist yet,
which is reported as a notice), 1 when it is found, 2 on a malformed key file.
"""
from __future__ import annotations

import argparse
import base64
import binascii
import sys
from pathlib import Path


class KeyFormatError(Exception):
    """The key file holds no recognisable 32-byte public key."""


def _decode_token(token: str) -> bytes | None:
    token = token.split(":", 1)[-1]
    for decode in (bytes.fromhex, base64.b64decode):
        try:
            raw = decode(token)
        except (ValueError, binascii.Error):
            continue
        if len(raw) == 32:
            return raw
    return None


def _decode_text(text: str) -> bytes | None:
    # The key ring's files are `<key id> <64 hex>`; a bare key is one token.
    for token in text.split():
        raw = _decode_token(token)
        if raw is not None:
            return raw
    return None


def read_key(path: Path) -> bytes:
    """The 32 raw bytes of the public key in `path`."""
    data = path.read_bytes()
    if len(data) == 32:
        return data
    raw = _decode_text(data.decode("ascii", errors="replace"))
    if raw is None:
        raise KeyFormatError(f"{path}: no 32-byte Ed25519 public key (raw, hex or base64)")
    return raw


def needles(key: bytes) -> dict[str, bytes]:
    """The encodings of `key` a build could embed."""
    return {
        "raw bytes": key,
        "lowercase hex": key.hex().encode(),
        "uppercase hex": key.hex().upper().encode(),
        "base64": base64.b64encode(key),
        "base64url": base64.urlsafe_b64encode(key).rstrip(b"="),
    }


def files_under(paths: list[Path]) -> list[Path]:
    found = []
    for path in paths:
        found.extend(sorted(p for p in path.rglob("*") if p.is_file()) if path.is_dir() else [path])
    return found


def find_key(key: bytes, files: list[Path]) -> list[str]:
    """One line per file and encoding where the key occurs."""
    hits = []
    patterns = needles(key)
    for file in files:
        data = file.read_bytes()
        hits.extend(f"{file}: {name}" for name, needle in patterns.items() if needle in data)
    return hits


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--key", type=Path, required=True)
    parser.add_argument("paths", type=Path, nargs="+")
    args = parser.parse_args(argv)
    if not args.key.exists():
        print(f"::notice::{args.key} does not exist yet (CRYPTO task 3.4); "
              "the test-key absence check is skipped. TODO: it runs once the key is on main.")
        return 0
    try:
        key = read_key(args.key)
    except KeyFormatError as err:
        print(f"::error::{err}")
        return 2
    files = files_under(args.paths)
    hits = find_key(key, files)
    for hit in hits:
        print(f"::error::TEST ONLY public key found in {hit}")
    if not hits:
        print(f"test public key absent from {len(files)} files")
    return 1 if hits else 0


if __name__ == "__main__":
    sys.exit(main())
