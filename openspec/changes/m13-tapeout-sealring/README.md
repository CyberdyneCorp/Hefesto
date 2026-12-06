# m13-tapeout-sealring

M13 seal ring generation, pulled forward so a design can go to a fab sooner: capability `tapeout-seal-ring` for sky130 (open_pdks `sky130_gen_sealring.py`, exact), IHP sg13g2 (the PDK's Magic cell scripts and `generate_seal.py`, exact; checked against IHP's KLayout PCell) and gf180mcu (native, XOR-equal to the PDK's KLayout generator). The plan covers the recipe registry and input limits, the three generators, "wrap chip" for every recipe, the `sealring` console command (Tcl, console, `hefesto-cli`), the desktop "Tapeout > Seal Ring…" dialog with a live preview, seal ring recognition for fill and sign-off, DRC cleanliness against the reference rings, the TAPEOUT-SEAL golden cases captured in CI, fuzz targets, the `sealring-bench` targets and the exit table.

Fill and density (`m13-tapeout-fill`), the sign-off checklist (`m13-tapeout-signoff`) and shuttle packages (`m13-tapeout-shuttle`) are parallel changes; this one gives them the recognition query and takes the "program supplies its own ring" flag from them (design D11).

**Status: plan drafted 2026-12-02; decisions approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); gate G0 passed 2026-12-02.**
- Q-TAPEOUT-11, -12 and -13 (cited by the spec) and the twelve rows this plan raised, Q-TAPEOUT-32 to -43, carry `Status: approved 2026-12-02` and a `Resolution:` line in `docs/decisions/open-questions/TAPEOUT.md`. Q-TAPEOUT-13 and -33 are conditional rules settled by the golden capture (task 2.6).
- The spec amendments are written directly into `openspec/specs/tapeout-seal-ring/spec.md` (design "Spec changes"), so the change has `skip_specs: true` and no delta folder.
- `check_milestone_readiness.py --milestone M13` reports no `tapeout-seal-ring` entry.

Sections 2–15 of `tasks.md` may start (design D1).

**Round 2 (2026-12-06):** IHP cells and assembly (tasks 6.1, 6.3), `sealring wrap` and `sealring find` (8.2; 8.1 for sky130 and IHP), the Seal Ring dialog's view model (11.1), Q-TAPEOUT-33 verified (fix) and -71 implemented, Q-TAPEOUT-190 raised and approved; the KLayout captures (2.5) were dispatched; the gf180mcu generator (7.1) and the Raven dialog (11.2) moved to round 3.
