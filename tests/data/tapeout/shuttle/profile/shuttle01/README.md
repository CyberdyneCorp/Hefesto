# TAPEOUT-SHUTTLE-01 inputs (unit-test copies)

Hand-made program profiles for "Program profile format" and "Package input
limits" (openspec/changes/m13-tapeout-shuttle design D13, TAPEOUT-SHUTTLE-01;
oracle: hand-derived). `tests/unit/tapeout/shuttle/profile/validate_test.cpp`
reads them:

| File | Expected |
|---|---|
| `unknown-key.json` | accepted; `/future_key`, `/pdk/foundry_note` and `/package/0/compress_level` kept as unknown members |
| `schema-error.json` | refused, TAPEOUT-SHUTTLE-106 naming `/version` |
| `non-manufacturable.json` | refused, TAPEOUT-SHUTTLE-107 (family not in the catalog) |
| `traversal.json` | refused, TAPEOUT-SHUTTLE-108 naming `../../.ssh/config` |
| `over-deep.json` | refused, TAPEOUT-SHUTTLE-102 (40 nested arrays, deeper than 32) |
