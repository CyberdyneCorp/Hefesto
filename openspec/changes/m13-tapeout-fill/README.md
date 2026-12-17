# m13-tapeout-fill

M13 fill generation and density checks (`tapeout-fill-and-density`), pulled forward so a design can go to a fab sooner: sky130 tiled fill and the stepped density check, byte-identical to the open_pdks scripts through Magic; the gf180mcu `metfill` style through `cif paint`; native lattice fill for IHP sg13g2 and gf180mcu, checked against the PDKs' KLayout decks in CI; density rule sets per PDK with window and global rules, boundary selection and the IHP backup windows; JSON, table and reference-text reports; the `fillgen` and `density` commands and `hefesto-cli --fill`/`--density`; and the desktop Fill & Density panel with a density heat map and the dimmed fill overlay. Golden cases TAPEOUT-FILL-01..11 and TAPEOUT-FILL-DEN-01..10 (`tests/golden/TAPEOUT/`), captured in CI only.

Seal rings, the sign-off checklist (with its external KLayout runner) and shuttle packages are the parallel changes `m13-tapeout-sealring`, `m13-tapeout-signoff` and `m13-tapeout-shuttle`; they consume this change's `status()`, `check()`, `gds_layers` option and `reserved` regions (design D4). The `tapeout` core area skeleton is shared by the four (design D3).

**Status: plan drafted 2026-12-02; decisions approved 2026-12-02; gate G0 passed 2026-12-02.**
- Every row the capability cites (Q-TAPEOUT-4..10, -16) and the nine new rows (Q-TAPEOUT-44..52) were approved with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); each has a `Resolution:` line in `docs/decisions/open-questions/TAPEOUT.md`.
- The living spec carries the answers (six requirements amended, five added; 18 in total) and the change has `skip_specs: true`.
- `check_milestone_readiness.py --milestone M13` lists no `tapeout-fill-and-density` entry.

Round 1 (tasks sections 2, 3, 4, 6.1–6.2 and 10.1) may start.

Round 2 (2026-12-06, branch `m13-tapeout-round2-fill`): RECIPE 4.5, RULES 6.3-6.5, REPORT 6.6, FILLCELL 7.2 and the no-fill marks of 7.3, COMMANDS 9.1-9.2 (density and the non-generating fillgen subcommands, `--density`, `--fill`). TAPEOUT-FILL-DEN-02, -03, -05, -06 and -10 replay; rows Q-TAPEOUT-235..238 approved 2026-12-06 under the standing rule. The fill flows (5.1-5.4), `apply()` (7.1), obstructions (7.3), native fill (8) and the desktop (10.2-10.4) are deferred to round 3; see tasks.md "As landed (round 2, 2026-12-06)".

Round 3 (2026-12-17, branch `m13-tapeout-round3-fill`): SKYFILL 5.1-5.3, GFFILL 5.4, FILLCELL 7.1-7.3 and `fillgen run [<layout>]`/`clear` and `--fill <layout>` (9.1, 9.2). TAPEOUT-FILL-01, -02 and -04 replay; TAPEOUT-FILL-08 is a Q-TAPEOUT-49 deviation (equal to the reference outside the no-fill instance); 6.2 ticked on re-check (DEN-02..05 replay). Rows Q-TAPEOUT-310..316 approved 2026-12-17 under the standing rule. Native fill (8), the desktop (10.2-10.4), PERF (11) and the exit (12) remain; see design D1 "As landed in round 3".
