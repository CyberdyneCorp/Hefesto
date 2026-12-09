# TEST ONLY update signing key

**TEST ONLY. Never use this key to sign a real release.** The private key is
public in this repository on purpose.

- `test-ed25519.key`: `<key id> <64 hex digits>`, the Ed25519 private seed.
- `test-ed25519.pub`: `<key id> <64 hex digits>`, the Ed25519 public key.

The key id is `hefesto-test-ed25519`. Builds configured with
`HEFESTO_OPS_TEST_KEYS=ON` (the test presets in `CMakePresets.json`) embed the
public key into the update key ring (`src/core/src/ops/update/sources.cmake`,
Q-TAPEOUT-137); release and packaging builds never set it, and `package.yml`
asserts that no packaged binary contains the public key bytes.

`tools/ops/sign_manifest.py` signs a manifest with a key file given on the
command line; `tests/data/ops/manifests/make_manifests.py` regenerates the
test manifests and their signature files with this key.
