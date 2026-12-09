#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Sign an update manifest (hefesto-update/1) and print its signature line.

Capability hefesto-product-operations "Update manifest and verification";
openspec/changes/m13-operations design D7, D9, Q-TAPEOUT-136, -137.

The signature line is `<key id> <base64 Ed25519 signature of the exact
manifest bytes>`, the content of `<channel>.json.sig`. The key is read from
the file given with --key (`<key id> <64 hex digits of the private seed>`);
no key is ever embedded here. Release manifests are signed only in the
release job with the user's secret key; tests use
tests/data/ops/keys/test-ed25519.key (TEST ONLY).

Usage:
    sign_manifest.py --key KEYFILE MANIFEST            # print the line
    sign_manifest.py --key KEYFILE MANIFEST -o SIGFILE  # write it

Needs the `cryptography` package.
"""
from __future__ import annotations

import argparse
import base64
import re
import sys
from pathlib import Path

KEY_LINE = re.compile(r"^([A-Za-z0-9._-]{1,64}) ([0-9a-f]{64})\s*$")


def read_key(path: Path) -> tuple[str, bytes]:
    """The key id and the 32-byte private seed of a key file."""
    match = KEY_LINE.match(path.read_text(encoding="ascii"))
    if not match:
        raise ValueError(f"{path}: expected `<key id> <64 hex digits>`")
    return match.group(1), bytes.fromhex(match.group(2))


def signature_line(manifest: bytes, key_id: str, seed: bytes) -> str:
    """The detached signature line of `manifest`, with its final newline."""
    try:
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
    except ImportError as error:  # pragma: no cover - environment check
        raise SystemExit("sign_manifest.py needs the `cryptography` package") from error
    signature = Ed25519PrivateKey.from_private_bytes(seed).sign(manifest)
    return f"{key_id} {base64.b64encode(signature).decode('ascii')}\n"


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--key", required=True, type=Path, help="key file: <key id> <64 hex digits>")
    parser.add_argument("manifest", type=Path)
    parser.add_argument("-o", "--output", type=Path, help="write the signature line to this file")
    args = parser.parse_args(argv)
    key_id, seed = read_key(args.key)
    line = signature_line(args.manifest.read_bytes(), key_id, seed)
    if args.output:
        args.output.write_text(line, encoding="ascii")
    else:
        sys.stdout.write(line)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
