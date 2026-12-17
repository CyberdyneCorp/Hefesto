# M13 decision table: seal ring generation

The change `openspec/changes/m13-tapeout-sealring` (capability `tapeout-seal-ring`) cites three open questions that were open before the plan (Q-TAPEOUT-11, -12, -13), twelve that the plan raised (Q-TAPEOUT-32 to -43), five raised by round 1 (Q-TAPEOUT-70 to -74), one raised by round 2 (Q-TAPEOUT-198) and two raised by round 3 (Q-TAPEOUT-300, -301). This table lists the rows raised or settled in rounds 2 and 3; the plan's rows are listed in the change's design ("Decisions this design depends on").

| Group | Count |
|---|---|
| Entries cited by the spec before the plan (Q-TAPEOUT-11..13) | 3 |
| New entries raised by the plan (Q-TAPEOUT-32 to -43) | 12 |
| Entries raised by round 1 (Q-TAPEOUT-70 to -74) | 5 |
| Entries raised by round 2 (Q-TAPEOUT-198) | 1 |
| Entries raised by round 3 (Q-TAPEOUT-300, -301) | 2 |

**Status: approved.** Every row carries `Status: approved <date> (...)` and a `- Resolution:` line in `docs/decisions/open-questions/TAPEOUT.md`; the rows of the plan and of round 1 were approved on 2026-12-02 the round 2 row on 2026-12-06 and the round 3 rows on 2026-12-17, each with its recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation").

Q-TAPEOUT-198 is numbered outside the range the round was given (Q-TAPEOUT-125..134): `m13-operations` took Q-TAPEOUT-125 to -155 on main before this round fetched it. Integration renumbered it from Q-TAPEOUT-190, which the sign-off round-2 rows (Q-TAPEOUT-190..197) also took.

## Rows settled or raised in round 2

| Row | Topic | Approved option | Status | Resolution | Implemented by | Spec requirement |
|---|---|---|---|---|---|---|
| Q-TAPEOUT-33 | `generate_seal.py` adds the separation twice to a square frame's height | fix in both modes (the conditional rule's fix branch) | approved 2026-12-02; Verified 2026-12-06 | The capture of TAPEOUT-SEAL-10 (runs 46914302611, 46919627609, 46919635295) shows the open, taller ring; Hefesto's square frame uses `u2i(H) + separation`; SEAL-10 is a decided deviation. | R2 IHP (`ihp/assembly.cpp`, task 6.3); GOLDEN (`deviations.toml`, task 2.6) | IHP seal ring assembly |
| Q-TAPEOUT-34 | Square test of the frame | fix in both modes: internal units | approved 2026-12-02 | `ihp::assemble` compares `u2i(W)` and `u2i(H)`; SEAL-11 is a decided deviation (cell names). | R2 IHP (task 6.3) | IHP seal ring assembly |
| Q-TAPEOUT-71 | `TAPEOUT-SEALRING-004` on the default path | (a) warn with and without `-exact`, both modes | approved 2026-12-02; implemented 2026-12-06 | `request_warnings` warns for any sky130 size whose half and full sizes round apart (1000.005 µm). | R2 RECIPE (`recipe/validate.cpp`) | Seal ring input validation |
| Q-TAPEOUT-72 | `sealring generate` writes files only | (a) amend the spec: `generate` writes, `wrap` reads the ring | approved 2026-12-02; spec text 2026-12-06 | "Seal ring command" amended. | R2 CMD (spec) | Seal ring command |
| Q-TAPEOUT-198 | Recognising a gf180mcu ring without a Magic layer for 167/5 | (a) by the reference top cell name (`sealring`) only, both modes | approved 2026-12-06 | `gf180mcuD-cifin.tech` ignores 167/5, so the session never holds the marker; `find_seal_ring` matches the recipes' top cell names. | R2 WRAP (`place/place.cpp`, task 8.2) | Seal ring recognition |

Still open for later rounds: Q-TAPEOUT-13's `Verified` line (TAPEOUT-SEAL-07's KLayout capture, task 2.6), which decides task 6.4.

## Rows settled or raised in round 3

| Row | Topic | Approved option | Status | Resolution | Implemented by | Spec requirement |
|---|---|---|---|---|---|---|
| Q-TAPEOUT-300 | Storing gf180mcu references too large to commit (TAPEOUT-SEAL-08, -16) | (a) a compact oracle: the `stream-geometry-digest` of each stream in `expected/`, the raw stream's SHA-256 in `provenance.json` | approved 2026-12-17 | `compare/geometry_digest.py` and `capture.py` `stored_outputs`; SEAL-08 and -16 compare through the digest. | R3 GOLDEN (`tools/golden`) | Native gf180mcu seal ring |
| Q-TAPEOUT-301 | The Magic view of a generated gf180mcu ring | (a) a GDS-backed vendor view only (no paint), Hefesto's own GDS stream, both modes | approved 2026-12-17 | `sealring.mag` holds `FIXED_BBOX`, `GDS_FILE`, `GDS_START`, `GDS_END`; `gds write` copies `sealring.gds`. | R3 GF (`gf180/ring.cpp`, `gf180/gf180.cpp`, task 7.1) | Native gf180mcu seal ring |

