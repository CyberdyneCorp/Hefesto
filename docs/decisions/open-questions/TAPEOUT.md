# Open questions: TAPEOUT

Covers capabilities `hefesto-pdk-manager`, `tapeout-fill-and-density`, `tapeout-seal-ring`, `tapeout-signoff-checklist` and `tapeout-shuttle-packages`, and the M13 operations rows (Q-TAPEOUT-125 onward) for `hefesto-product-operations`, `hefesto-onboarding-and-help` and packaging.

Sources:
- open_pdks @ `c6df28c1`
- ciel @ `d2eb3cf1`
- volare @ `13cf10af`
- IHP-Open-PDK @ `5e6d592e`
- mpw_precheck @ `0941bdc1`
- tt-support-tools @ `9d13ff3e`
- wafer.space gf180mcu-precheck @ `9b4e7dab`
- gf180mcu-project-template @ `d99f6e1b`
- LibreLane @ `8494d4fe`

### Q-TAPEOUT-1: Support for KLayout DRC decks (Ruby DSL) in sign-off
- Kind: platform
- Finding: Magic's DRC is the gating DRC in only one place: sky130 sign-off. Even there, the sky130 prechecks also gate on KLayout decks: `sky130A_mr.drc` FEOL, BEOL and offgrid, zero-area, pin-label overlap, and metal minimum clear-area density. The other PDKs gate on KLayout decks:
  - For gf180mcuD, the Tiny Tapeout and Caravel prechecks run only KLayout decks: `gf180mcu.drc`, antenna and density. mpw_precheck's Magic DRC check lists only sky130A/B as supported PDKs.
  - wafer.space runs Magic DRC but sets `ERROR_ON_MAGIC_DRC: False`, so only its KLayout DRC, antenna, density and zero-area steps gate.
  - For IHP sg13g2 and sg13cmos5l, the Tiny Tapeout precheck runs only `ihp-sg13g2.drc` or `ihp-sg13cmos5l.drc`. IHP's density rules exist only as a KLayout deck (`rule_decks/density.drc`).
  - LibreLane's gf180mcu config uses KLayout for DRC, density, antenna, filler, seal ring and LVS.
  - So for gf180mcu and IHP, Hefesto's exact Magic DRC is necessary as a design-time checker but is not sign-off.
- Evidence: mpw_precheck `check_manager/__init__.py:240-270, 448-472, 587-610`; tt-support-tools `precheck/precheck.py:489-560`; gf180mcu-precheck `precheck.py:437-470, 524-527`; open_pdks `gf180mcu/librelane/config.tcl:150-181`; IHP `ihp-sg13g2/libs.tech/klayout/tech/drc/rule_decks/`.
- Constraints:
  - KLayout is GPL. Hefesto is Apache-2.0, so Hefesto cannot link it or embed its DRC engine.
  - The decks are Ruby programs (KLayout DRC DSL, with deep or tiled modes and `-rd` variables). Supporting them means implementing a Ruby subset plus KLayout's region algebra.
  - iPadOS has no subprocess. App Store rules also restrict running downloaded interpreted code.
- Options:
  1. External process on desktop: run the user's `klayout -b -r <deck> -rd …` and import the `.lyrdb` results. On iPadOS these items are not run (or a report produced elsewhere is attached).
  2. A native clean-room interpreter for the subset of the KLayout DRC DSL that the gf180mcu, IHP and sky130 decks use.
  3. Translate each deck into Magic DRC and cifoutput rules, with a per-PDK conformance suite. This is lossy: density, antenna and connectivity-aware rules do not map.
  4. A remote sign-off service.
- Recommendation: (1) now, as specified in `tapeout-signoff-checklist`. Make "ready" depend on the deck items for programs that gate on them. Re-evaluate (2) after measuring how much of the DSL the three PDK decks use. Do not pursue (3) as sign-off. (4) needs a product decision (privacy, cost).
- Decision needed: yes. Product owner to confirm (1) as the v1 position, and decide whether iPadOS may ever show "ready" for gf180 or IHP programs.
- Resolution: decided by P-18 (2026-11-06). External KLayout on desktop; on iPadOS such designs are not marked sign-off ready.

### Q-TAPEOUT-2: Integrity hashes for PDK release assets
- Kind: ambiguity
- Finding: ciel downloads `.tar.zst` assets and does not verify any digest. A version hash identifies the source commit, not the archive content. The static-web manifests have no `sha256` field.
- Evidence: ciel `ciel/manage.py:186-230`, `ciel/source.py:195-218`.
- Options:
  - Hefesto mirrors the assets and publishes signed SHA-256 manifests.
  - Use GitHub's asset `digest` field where available.
  - Ask ciel upstream to add `sha256` to its manifests.
- Recommendation: Hefesto-signed manifests (required by `hefesto-pdk-manager`), and propose an upstream `sha256` field.
- Resolution: platform — the PDK manager verifies every asset against Hefesto-signed SHA-256 manifests (`hefesto-pdk-manager`), uses GitHub's asset `digest` where it exists as an extra check, and a `sha256` field is proposed to ciel upstream (P-14, D-5, approved 2026-11-07, 2026-11-07).

### Q-TAPEOUT-3: Catalog hosting and signing key
- Kind: platform
- Question: Who hosts the PDK and program-profile catalog? Which signature scheme does it use (for example minisign or Ed25519), and how are keys rotated? Do mirrored PDK assets on Hefesto infrastructure meet Apache-2.0 redistribution notices?
- Recommendation: Ed25519-signed index with a pinned public key in the app and a documented rotation procedure. Store the LICENSE and NOTICE files with the mirrored assets.
- Resolution: platform — Hefesto hosts the catalog as an Ed25519-signed index whose public key is pinned in the app, with a documented key rotation procedure; mirrored assets are stored with their LICENSE and NOTICE files (P-14, D-5, approved 2026-11-07, 2026-11-07).

### Q-TAPEOUT-4: sky130 generate_fill tile clamp compares a coordinate with a width
- Kind: bug
- Behavior: the clamp is `if {$xhi > $fullwidth} {set xhi $fullwidth}`, with `fullwidth = xmax − xmin`. When the layout origin is not at 0, tiles are clamped at the wrong place. For `xmin > 0`, the last tile is cut short or becomes degenerate. For `xmin < 0`, the clamp misses.
- Evidence: open_pdks `sky130/custom/scripts/generate_fill.py:236-255`.
- Options:
  - replicate
  - fix (clamp to `xmax`/`ymax`)
- Recommendation: replicate in the exact recipe, because golden outputs depend on it. Warn when `xbase ≠ 0` or `ybase ≠ 0`, and offer a "fixed" recipe variant.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: replicate. The exact sky130 recipe keeps the reference clamp (the tile edge is compared with `xmax − xbase`), so TAPEOUT-FILL-02 matches the capture. Fill warns with `TAPEOUT-FILLGEN-004` when `xbase ≠ 0` or `ybase ≠ 0`. The recipe option `clamp = "extent"` (built-in recipe `sky130-fill-extent`) clamps to `xmax`/`ymax` instead. This is a recipe option, not a `magic-compat` branch, because the behaviour comes from open_pdks, not from Magic.

### Q-TAPEOUT-5: sky130 check_density tile denominator
- Kind: quirk
- Behavior: each 70 µm tile is flattened into cell `tile`, and coverage is measured over that cell's bounding box. That box is the extent of the flattened content, which is not necessarily the 70 µm tile. Tiles with sparse content can therefore report inflated density. The weighting of the last tile by `xfrac` assumes the full tile area.
- Evidence: open_pdks `sky130/custom/scripts/check_density.py:232-268`; Magic `cif/CIFsee.c:425-490`.
- Options:
  - replicate (exact mode)
  - fix (use the tile box as denominator)
- Recommendation: replicate in the exact report, and also compute the true-window density in the native report. Highlight where the two differ. Verify against Magic.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: replicate. The exact report reproduces `check_density.py`, denominator included (the bounding box of the flattened tile content). The native report also gives the true-window density (the 70 µm tile box as denominator), and the JSON flags every window where the two differ by 0.001 or more. For sky130 the sign-off verdict uses the reference values, as the open_pdks flow does; the true-window values are advisory, and the heat map can show either. TAPEOUT-FILL-DEN-05 checks both against Magic.

### Q-TAPEOUT-6: gf180mcu `metfill` obstruction sets look accidental
- Kind: quirk
- Behavior: in the `metfill` style:
  - `difffill` has no obstruction at all.
  - `polyfill` is obstructed by `obstruct_m1`, not by `obstruct_poly`.
  - `met1fill` is obstructed by poly, m1 and m2.
- Evidence: open_pdks `gf180mcu/magic/gf180mcu-cifout.tech:826-904`.
- Options:
  - replicate
  - fix
  - disable diff and poly fill for gf180 until clarified
- Recommendation: replicate geometry generation exactly. In the fill recipe, enable only the metal layers by default until the PDK maintainer confirms. File the issue upstream.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: replicate the geometry. The `metfill` style is evaluated exactly, obstructions included (TAPEOUT-FILL-05, TAPEOUT-FILL-06). The built-in `gf180mcu-metfill` recipe enables only the metal fill layers (met1fill to mettpfill) by default. `difffill` and `polyfill` are generated only when the recipe's `layers` list names them, with warning `TAPEOUT-FILLGEN-010`. A maintainer files the upstream open_pdks issue; it does not block this change.

### Q-TAPEOUT-7: Canonical fill and density for gf180mcu
- Kind: ambiguity
- Finding: there are two incompatible fill flows for gf180mcu:
  - Magic: the `metfill` style
  - KLayout: `libs.tech/klayout/tech/scripts/fill_all.rb`, used by LibreLane and the wafer.space template
- The density limits per window for gf180mcu come from the PDK's `gf180mcu.drc` (decks `density`), which was not captured here. Only the Caravel global COMP ≤ 70% rule was seen.
- Evidence: open_pdks `gf180mcu/librelane/config.tcl:165-181`; mpw_precheck `checks/drc_checks/klayout/gf180mcu_density.lydrc`.
- Recommendation: capture the gf180mcu density rule values from the PDK deck into the profile. Make the native fill target those values. Keep `metfill` as an alternative recipe.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: capture the gf180mcu window density rules (rule name, layer expression, window, step, bounds) from the PDK's KLayout density deck at the pinned PDK version, in CI (TAPEOUT-FILL-DEN-10), into the built-in gf180mcu rule set, with a source trace per rule. The default gf180mcu recipe becomes `native` (`gf180mcu-native`), targeting those values; `metfill` stays as the alternative exact recipe `gf180mcu-metfill`. Until the capture lands, the gf180mcu rule set holds only the Caravel COMP global rule, and native fill targets the window density recorded in the recipe (0.50 for every fill layer). The spec's recipe table is amended accordingly.

### Q-TAPEOUT-8: IHP fill has no Magic reference
- Kind: platform
- Finding: IHP fill exists only as KLayout macros and scripts (`sg13g2_filler_ActGatP.lym`, `sg13g2_filler_Metal.lym`, `sg13g2_filler_TopMetal.lym`, `scripts/filler.py`). The IHP Magic tech has fill layers but no fill style.
- Recommendation: native algorithm (spec'd) validated by IHP density and `*Fil.*` rules. Optionally port `filler.py`'s algorithm clean-room (Apache-2.0) to reach equal output. Decide whether output equality is required.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: native; output equality with IHP's scripts is not required. IHP fill uses the spec's native lattice algorithm with the parameters of Q-TAPEOUT-52. It is validated by IHP's `density.drc` and `*Fil.*` rules, run with KLayout in CI (TAPEOUT-FILL-07) and, on desktop, by the sign-off checklist's external KLayout runner (P-18). Hefesto does not port `filler.py`; that is revisited only if a shuttle requires IHP's own filler output.

### Q-TAPEOUT-9: sky130 fill output GDS layers
- Kind: ambiguity
- Behavior: the fill style in `sky130A-GDS.tech` writes fill to the alternate layers 65/99 to 72/99. The legacy style in `sky130A.tech` writes 23/28, 28/28, 56/28, 36/28, 41/28, 34/28, 51/28 and 59/28. The Tiny Tapeout valid-layer list and the Caravel density deck use the x/28 numbers.
- Evidence: open_pdks `sky130/magic/sky130gds.tech:795-830, 1100-1460`; `sky130/magic/sky130-cifout.tech:1395-1500`; mpw_precheck `met_min_ca_density.lydrc:28-45`.
- Question: Does the foundry or the shuttle accept x/99? Is a remap step expected at merge time?
- Recommendation: verify with a precheck run. Until confirmed, the sky130 recipe uses `sky130A-GDS.tech`, with a profile option to remap to x/28.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: x/99 by default, x/28 on request. The sky130 recipe writes the layers of `sky130A-GDS.tech` (65/99 to 72/99). The recipe option `gds_layers = "x28"` remaps fill output to 23/28, 28/28, 56/28, 36/28, 41/28, 34/28, 51/28 and 59/28 through a mapping table in the recipe. Shuttle profiles whose valid-layer list lacks x/99 (Tiny Tapeout, ChipFoundry Caravel) set the option (capability `tapeout-shuttle-packages` reads it; this change provides it). TAPEOUT-FILL-11 runs the Tiny Tapeout precheck layer check on both outputs in CI. Whether a foundry accepts x/99 directly is an outside confirmation and does not block, because the remap covers both cases.

### Q-TAPEOUT-10: Unmerged area in sky130 precheck density
- Kind: quirk
- Behavior: the KLayout clear-area density check sums `polygons(...).area` in deep mode without merging. Overlapping drawn and fill shapes are therefore counted twice.
- Evidence: mpw_precheck `checks/drc_checks/klayout/met_min_ca_density.lydrc:22-131`.
- Recommendation: Hefesto reports merged density as authoritative. It also reports the unmerged figure when that figure would change the precheck verdict.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: merged is authoritative. Global density uses the merged area. The unmerged sum is also computed; when it would change the precheck verdict, the report shows it with warning `TAPEOUT-DENSITY-006` and the JSON field `unmerged`. TAPEOUT-FILL-DEN-06 compares both against the mpw_precheck KLayout deck.

### Q-TAPEOUT-11: Native gf180mcu seal ring
- Kind: platform
- Finding: the only gf180mcu seal ring generator is the PDK's KLayout `sealring.py` (with `pymacros/sealring_cells`). Its source was not examined here.
- Recommendation: review it as Apache-2.0 source and implement natively. Generate golden GDS with KLayout outside Hefesto for several sizes, and XOR-test against it.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: a native C++ generator written from the reviewed Apache-2.0 source; KLayout is not linked or bundled (P-18). The reference GDS of the gf180mcu TAPEOUT-SEAL cases is produced by the PDK's own KLayout generator inside the golden capture image (KLayout 0.30.0), for the four wafer.space slot sizes and one small square die, and Hefesto's output must XOR to zero against it on every layer, `GUARD_RING_MK` 167/5 included. The reference script and its pin are settled by Q-TAPEOUT-37 (`openspec/changes/m13-tapeout-sealring`, design D7).

### Q-TAPEOUT-12: sky130 seal ring rounding mismatch
- Kind: quirk
- Behavior: half sizes use `round(fwidth·100)` (Python banker's rounding), while full sizes use `int(fwidth·200)` (truncation). For some decimal inputs, `dwidth ≠ 2·swidth` by one unit. An example is a value where `fwidth·200` evaluates to `n − ε`. The mirrored quadrants then misalign by 5 nm.
- Evidence: open_pdks `sky130/custom/scripts/seal_ring_generator/sky130_gen_sealring.py:131-140`.
- Options:
  - replicate
  - fix (snap inputs to the 5 nm grid first, so that both agree)
- Recommendation: replicate. Input validation already snaps W and H to the grid, which avoids the mismatch for valid inputs.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: replicate, in both `magic-compat` modes: `swidth` rounds half to even and `dwidth` truncates, as the reference does. Hefesto's own entry points (the `sealring` command and the Seal Ring dialog) first offer the nearest larger on-grid size (requirement "Seal ring input validation"), so the mismatch is reachable only with `sealring generate … -exact`, which keeps the requested size for reference parity (TAPEOUT-SEAL-03); Hefesto then warns `TAPEOUT-SEALRING-004`, naming the 5 nm quadrant misalignment (`openspec/changes/m13-tapeout-sealring`, design D5).

### Q-TAPEOUT-13: IHP seal ring Magic cells versus KLayout PCell
- Kind: ambiguity
- Finding: IHP's Magic scripts define only `sealring_side` and `sealring_corner` cells. No assembly is given, and the side length defaults to 21600. The flow uses IHP's KLayout `sealring` PCell instead, called by LibreLane `KLayout.SealRing`. LibreLane passes `width = DIE_AREA[3]` and `height = DIE_AREA[2]`, which looks swapped. Whether the Magic cells reproduce the PCell geometry is unknown.
- Evidence: IHP `libs.tech/magic/sealring_side.tcl`, `libs.tech/klayout/python/sg13g2_pycell_lib/ihp/sealring_code.py`; LibreLane `librelane/steps/klayout.py:971-1010`.
- Recommendation: XOR the Magic-cell assembly against the PCell for square and non-square dies. If they differ, follow the PCell.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: verify, as a conditional rule. The Magic-cell assembly is the one the PDK's own `generate_seal.py` builds (Q-TAPEOUT-32). The golden capture runs it in Magic, runs IHP's KLayout `sealring` PCell in KLayout 0.30.0 for a 2 × 2 mm and a 1 × 3 mm die (TAPEOUT-SEAL-07), and XORs the two per GDS layer. If the XOR is empty, Hefesto's IHP ring is the Magic-cell assembly. If it is not, Hefesto's default IHP ring follows the PCell geometry (the ring LibreLane's flow inserts), the Magic-cell assembly stays available as `sealring generate ihp-sg13g2 … -magic` with its exact geometry, and the outcome is recorded here as a `Verified` line with the capture run id before the IHP assembly task starts (`openspec/changes/m13-tapeout-sealring`, task 2.6, design D6). LibreLane's apparent `width`/`height` swap is not reproduced: the capture calls the PCell with the die's real width and height, and a non-square case shows which orientation the PCell draws.

- Verified 2026-12-17 (task 2.6, round 3): the PCell differs. TAPEOUT-SEAL-07 was captured in run 50025353256 once the batch driver gave `sg13g2_pycell_lib` its layer table (the pinned `tech/sg13g2.lyp`, `[pdk_scripts.ihp_sealring_lyp]`; without it every `Layer()` of the PCell raised inside `PCellWrapper.produce` and the cell came out empty, run 47678656056). The per-layer XOR of `generate_seal.py`'s Magic assembly against the PCell, aligned on Metal1 8/0, is non-empty on every drawn layer for both dies (2 × 2 mm: Metal1 XOR 19 219 µm² of 27 111 and 32 448 µm²; 1 × 3 mm: 5 391 µm²; Cont, vias, Passiv and EdgeSeal 39/0 likewise; 39/4 and 189/4 are each on one side only), `xor_2000x2000.txt` and `xor_1000x3000.txt` in `tests/golden/TAPEOUT/cases/TAPEOUT-SEAL-07/expected/`; verify runs 50030986624 and 50031000880 re-capture it. So the default IHP ring is the PCell geometry and `-magic` gives the assembly (task 6.4, Q-TAPEOUT-302); Hefesto's PCell ring matches both captured PCell dies under `stream-geometry` (zero XOR, labels included).

### Q-TAPEOUT-14: Project pin versus global `current` for child processes
- Kind: platform
- Question: When a project pins a version that is not ciel's `current`, how do child tools see it? This covers desktop child tools such as KLayout decks and LibreLane, which read `PDK_ROOT/<variant>`.
- Options:
  - temporarily re-point the symlinks (affects other tools)
  - a private per-run PDK root containing symlinks to the pinned version
  - refuse
- Recommendation: a private per-run root under the project's cache.
- Resolution: platform — a private per-run PDK root under the project's cache, holding symlinks to the pinned version, is passed to desktop child tools; the global `current` symlinks are never re-pointed (P-14, D-5, approved 2026-11-07, 2026-11-07).

### Q-TAPEOUT-15: Unconfirmed program requirements
- Kind: ambiguity
- Findings that could not be confirmed from primary sources:
  - **Caravel/Efabless.** Efabless ceased operations in 2025. ChipFoundry continues Caravel shuttles. The current precheck fork, its required files and its PDK list were not confirmed.
  - **IHP open MPW.** Submission goes through per-run `IHP-GmbH/TO_<run>` repositories, with documentation and a recommended KLayout DRC run. The exact deck level (minimal or maximal), the filler requirement, and the naming and size rules were not confirmed.
  - **wafer.space.** Runs 1 and 2 are documented, and run 3 was not announced as of 2026-11-06. The slot sizes and checks come from `gf180mcu-precheck`. Whether the platform adds fill or a seal ring itself was not confirmed. The template inserts the seal ring with `KLayout.SealRing`.
  - **Tiny Tapeout.** Tile tables change per shuttle and per PDK.
- Recommendation: ship these profiles as catalog data marked "unverified" until a maintainer checks each one against the program's current documentation. Re-verify before each run.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); verified in part 2026-12-02 by the `m13-tapeout-shuttle` plan
- Verified (2026-12-02): ChipFoundry runs Caravel shuttles with its own precheck, cf-precheck @ `fd84d3a6` (check names and order), and caravel_user_project @ `b510613c` (sky130 only; `user_project_wrapper`; `cf precheck`), see Q-TAPEOUT-19. IHP's open MPW now takes designs as submodules of IHP-GmbH/Open-Silicon-MPW @ `18b9e30f` (`IHP__<abbrev><NNNN>` repositories, `doc/info.json`, filler and seal ring required, LVS clean, minimal DRC rules), see Q-TAPEOUT-18. wafer.space announces GF180MCU Run 3 (submission deadline 16 December 2026, the four slot sizes, a seal ring of about 26 µm per side), see Q-TAPEOUT-20. Tiny Tapeout's tt-support-tools head moved to `76fd03a5` (2026-12-02); the profile data stays at the pinned `9d13ff3e`, see Q-TAPEOUT-21. Still unconfirmed: the IHP die-area limit and deadline, ChipFoundry's gf180mcu and OpenFrame programs, who adds fill on wafer.space.
- Resolution: approved 2026-12-02 as recommended. Every built-in profile carries a `verification` record (source URL, commit, date read, and the list of unverified facts); the facts confirmed on 2026-12-02 are verified, every other fact is marked unverified. Export with an unverified fact is allowed; the readiness summary lists each unverified fact with the source to check, and an unverified fact alone does not make a package not ready. The profiles are re-verified before each program run (task in `openspec/changes/m13-tapeout-shuttle`). `tapeout-shuttle-packages` "Program sources and verification".

### Q-TAPEOUT-16: sky130 POLY density is measured but not limited
- Kind: quirk
- Behavior: `check_density.py` prints POLY window and global densities but applies no limit.
- Evidence: open_pdks `sky130/custom/scripts/check_density.py:455-481`.
- Recommendation: replicate. Show POLY as informational.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: replicate. POLY density is measured and printed as `check_density.py` does, with no limit. The native report and the heat map show POLY as informational, with no bound and no failing window.

### Q-TAPEOUT-17: PDK size on iPadOS and App Review
- Kind: platform
- Question: A full sky130A install is several GB. Should iPadOS default to a reduced library set, for example without `sky130_fd_io` GDS? Does App Review accept downloading PDK script content? (See the App Store fallback in `hefesto-scripting`.)
- Recommendation: offer a "layout essentials" set on iPadOS (`libs.tech`, `sky130_fd_pr`, one standard-cell library), and get pre-submission App Review guidance.
- Resolution: platform — iPadOS offers a "layout essentials" set by default (`libs.tech`, `sky130_fd_pr`, one standard-cell library), with the rest optional; pre-submission App Review guidance is requested together with the X-3 inquiry in M4 (P-13, X-3, D-5, approved 2026-11-07, 2026-11-07).
### Q-LEGACY-121: A route after a failed label lookup crashes Magic
- Kind: bug
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended). This is a copy; the entry of record, with its `- Resolution:` line, is Q-LEGACY-121 in `LEGACY.md`.
- Magic behavior: in LEG-MZ-10 the third probe (`iroute route -slabel A -dlabel B` on a cell where A and B are already joined, after `iroute route -foo` and a `-slabel nosuch` lookup that aborted) ends Magic with exit status 139 before any result is printed. The aborted route leaves the mzrouter's global state (start list, marked tiles, estimate plane) to the next `MZInitRoute`; the crash site is not visible from the source alone.
- Evidence: tests/golden/LEGACY/cases/LEG-MZ-10/expected/exit.txt (139); irouter/irRoute.c:463-480 (the `abort` path), mzrouter/mzMain.c:724-875 (`MZ_ALREADY_ROUTED`), mzrouter/mzStart.c:275
- Options: fix (each route owns its engine state; the probe reports the already-routed result) | replicate (not possible: a crash)
- Recommendation: fix in both modes (standing rule: crashes). Every `route::maze::route` call owns its state (requirement "Maze router engine interface", Q-LEGACY-113), so the third probe reports `Zero length route!` and `Route Failed.` (magic-compat ON) or `Already routed.` (OFF), result `Route already routed`. Regression test `regression: LEG-MZ-10's probes after a failed label lookup do not crash` (tests/unit/route/iroute/route_test.cpp, both modes); LEG-MZ-10 is a documented deviation.

### Q-LEGACY-122: `iroute route` coordinates beyond the usable plane
- Kind: bug
- Status: approved 2026-11-30 (standing rule of 2026-11-25 for crafted-input resource limits; raised by M10 round 3 IROUTE)
- Magic behavior: `-sPoint` and `-dRect` words pass `StrIsNumeric` (strtod reads a number) and `cmdParseCoord` converts them to `int`, so `1e300` or `inf` overflow (undefined behaviour in C; Hefesto's coordinate parser wraps to 32 bits) and the router gets a point anywhere in the plane, or beyond the area its blockage planes can hold.
- Evidence: irouter/irCommand.c:1545-1660, commands/CmdSubrs.c:123-342 (`cmdScaleCoord`, `cmdParseCoord`), utils/strdup.c:154-165
- Options: refuse a number whose magnitude exceeds the usable plane, or that is not finite | replicate the wrap
- Recommendation: refuse in both modes with Magic's `Nonnumeric coordinate: <v>` (the first `-dRect` field: `Non coordinate: <v>`); nothing is routed.
- Resolution: refuse in both modes — a `-sPoint`/`-dRect` word whose leading number is not finite or exceeds the usable plane (kPlaneMax) is reported as a nonnumeric coordinate and nothing is routed (branch point `route::iroute::parse_route_coord`; test `regression: a route coordinate outside the usable plane is refused`, tests/unit/route/iroute/route_test.cpp). Approved 2026-11-30 under the standing rule.

### Q-LEGACY-123: `-dRect` corners are ordered by Magic too
- Kind: ambiguity
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended). This is a copy; the entry of record, with its `- Resolution:` line, is Q-LEGACY-123 in `LEGACY.md`.
- Magic behavior: Q-LEGACY-45 assumed `-dRect 10 10 0 0` gives an inverted destination; but `irGetDestRect` passes the rectangle through `GeoTransRect(&EditToRootTransform, ...)`, which orders the corners, so Magic routes to the normalised rectangle.
- Evidence: irouter/irRoute.c:641-646, utils/geometry.c:205-240
- Options: replicate (normalise in both modes) | keep Q-LEGACY-45's ON wording (inverted rectangle)
- Recommendation: replicate: the rectangle is normalised in both modes, so the `-dRect` half of Q-LEGACY-45 has no ON/OFF difference. Test `an inverted -dRect is ordered in both modes`.

### Q-LEGACY-124: `*mzroute dumpEstimates` after a route
- Kind: quirk
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended). This is a copy; the entry of record, with its `- Resolution:` line, is Q-LEGACY-124 in `LEGACY.md`.
- Magic behavior: `MZClean` frees the estimate plane after every route, so `*mzroute dumpEstimates` prints `No estimate plane!` (LEG-MZ-13) unless `*iroute debug noclean true` was set, which skips `MZClean`; the dump names each tile by its address (`tile %p`).
- Evidence: irouter/irRoute.c:474-477, mzrouter/mzEstimate.c:1936-1955, :1979-2020; tests/golden/LEGACY/cases/LEG-MZ-13/expected/stdout.txt
- Options: replicate the plane lifetime and name tiles by their 1-based position (a memory address is not reproducible) | keep the plane after every route with magic-compat OFF
- Recommendation: keep Magic's lifetime in both modes (the plane is kept, `RunControls::keep_estimates`, only while `noclean` is set; without it Magic's two lines) and name each tile by its position in the plane's enumeration order (`tile 1`). Tests in tests/unit/route/diag/diag_test.cpp (ON: `No estimate plane!`; OFF with `noclean`: the tiles).

### Q-LEGACY-125: `*iroute parms` and `*mzroute parms` details
- Kind: quirk
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended). This is a copy; the entry of record, with its `- Resolution:` line, is Q-LEGACY-125 in `LEGACY.md`.
- Magic behavior: `mzPrintRT` prints a spacing for every type slot below TT_MAXTYPES, the unnamed ones as `(null)`; the bloat and effective-width values are recomputed by each route; `TxMore` waits for RETURN; `*mzroute plane` shows a `__BLOCK` cell's blockage plane and `dumpTags` walks the last route's tiles.
- Evidence: mzrouter/mzDebug.c:138-146, :227-260, :285-292; mzrouter/mzTestCmd.c; tests/golden/LEGACY/cases/LEG-MZ-31/expected/stdout.txt
- Options: list the defined types only, as Q-LEGACY-35 for `iroute spacings`; print the pager line without waiting; nothing to show for `plane`/`dumpTags` (the engine keeps no state between calls, design D4) | replicate
- Recommendation: the first option in both modes. LEG-MZ-31 is a documented deviation (its spacing lines only).

### Q-LEGACY-126: What `iroute route` coordinates Magic actually accepts
- Kind: ambiguity
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended). This is a copy; the entry of record, with its `- Resolution:` line, is Q-LEGACY-126 in `LEGACY.md`.
- Magic behavior: Q-LEGACY-45 said Magic rejects suffixed coordinates; `StrIsNumeric` only asks strtod to read a number at the start of the word, so `1um` or `4i` passes and `cmdParseCoord` converts the suffix (LEG-MZ-24 probes `-spoint 1um 1um` and gets `Can not use box for dest:  No Box.`). Only words strtod cannot start (`x`, `(2+3)`) are refused, and a word cmdParseCoord cannot read after its number is taken as 0 with a warning.
- Evidence: utils/strdup.c:154-165, irouter/irCommand.c:1545-1660, tests/golden/LEGACY/cases/LEG-MZ-24/expected/stderr.txt
- Options: keep Q-LEGACY-45 compat as Magic reads it: ON StrIsNumeric then cmdParseCoord; OFF the standard coordinate parser must read the whole word | treat ON as rejecting every suffix
- Recommendation: the first option; the spec scenario "Suffixed coordinates in both settings" is corrected (with ON `1um` is accepted, as LEG-MZ-24 shows). Tests `route coordinates with magic-compat on/off ...`.

### Q-LEGACY-127: The engine's `Zero length route!` with magic-compat OFF
- Kind: quirk
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended). This is a copy; the entry of record, with its `- Resolution:` line, is Q-LEGACY-127 in `LEGACY.md`.
- Magic behavior: an already-routed start prints the mzrouter's `Zero length route!` error, then irRoute's `Route Failed.`.
- Evidence: mzrouter/mzStart.c:275, irouter/irRoute.c:456-462
- Options: OFF prints only Q-LEGACY-42's information `Already routed.` | OFF prints `Zero length route!` and `Already routed.`
- Recommendation: the first option: with magic-compat OFF no error is reported for a start that already connects; ON keeps both of Magic's lines. Tests `already routed with magic-compat on/off ...`.


### Q-TAPEOUT-18: IHP open MPW submission form
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: the spec described IHP submissions as a design folder in a per-run `IHP-GmbH/TO_<run>` repository. On 2026-12-02 the program's public repository is IHP-GmbH/Open-Silicon-MPW: each design is its own repository `IHP__<abbrev><NNNN>` (abbreviation from `ip-categories.json`, four random digits from `gen_structure.py`), added as a submodule under `<Month-Year>/<Category>/` after an issue titled "Request for submission <run> <repository name>". The repository holds `doc/info.json`, `doc/TRL-<kind>.md`, `release/<version>/{gds,netlist,doc}`. Rules: "Filler cells must be generated and included", "A seal ring must be present", "LVS clean against the final netlist", DRC clean with the official SG13G2 KLayout deck "including the minimal rules". The die-area limit is not stated.
- Evidence: Open-Silicon-MPW @ `18b9e30f` `README.md`, `IP-development-steps.md`, `Submission-process.md`, `gen_structure.py`, `ip-categories.json`, `Packaging.md` (QFN64, 18 mm² padframe).
- Options: (a) rewrite the `ihp-openmpw` profile to the Open-Silicon-MPW form: the IP repository tree, `doc/info.json` metadata, fill, seal ring and LVS required, KLayout SG13G2 minimal DRC gating, the issue as the external step; the area limit unverified | (b) keep the `TO_<run>` description | (c) drop the IHP profile until the program publishes an area rule
- Recommendation: (a). It is what the program documents today; the unconfirmed area limit is shown as unverified (Q-TAPEOUT-15) instead of blocking the profile.
- Resolution: approved 2026-12-02 as recommended: (a). `tapeout-shuttle-packages` "Built-in program profiles", "Reproduced program prechecks", "Submission readiness summary" and "IHP Open-Silicon-MPW metadata" amended on 2026-12-02.

### Q-TAPEOUT-19: ChipFoundry Caravel profile
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: Efabless's mpw_precheck is no longer the program's precheck. ChipFoundry's cf-precheck runs, in order, `topcell_check`, `gpio_defines`, `pdn`, `metal_check`, `xor`, `magic_drc` (off unless `--magic-drc`), `klayout_feol`, `klayout_beol`, `klayout_offgrid`, `klayout_metal_minimum_clear_area_density`, `klayout_pin_label_purposes_overlapping_drawing`, `klayout_zero_area`, `spike_check`, `illegal_cellname_check`, `openram_sram_check`, `oeb`, `lvs`. ChipFoundry's caravel_user_project names only Skywater 130 nm. ChipFoundry also publishes OpenFrame and double-wide OpenFrame harnesses; their rules were not read in full.
- Evidence: cf-precheck @ `fd84d3a6` `README.md`; caravel_user_project @ `b510613c` `README.md`; GitHub organisation `chipfoundry` listing, 2026-12-02.
- Options: (a) profile `chipfoundry-caravel` (sky130A only), with cf-precheck's names and order, `magic_drc` non-gating, `gpio_defines`, `pdn` and `openram_sram_check` as `external`; `caravel-user-project` kept as an alias id; no gf180mcu and no OpenFrame profile yet | (b) keep the mpw_precheck list and the gf180mcu variants | (c) also ship OpenFrame profiles, unverified
- Recommendation: (a). It matches the program's current tool; the gf180mcu variants and OpenFrame are not documented, so shipping them would invent rules.
- Resolution: approved 2026-12-02 as recommended: (a). `tapeout-shuttle-packages` "Built-in program profiles" and "Reproduced program prechecks" amended on 2026-12-02.
- Correction: the check names, their order and the `external` list above come from cf-precheck's README; Q-TAPEOUT-104 replaces them with the code's `ALL_CHECKS` names and order (`pdnmulti`, `metalcheck`, `klayout_met_min_ca_density`, `klayout_zeroarea`, `lvs` before `oeb`; `oeb` external).

### Q-TAPEOUT-20: wafer.space seal ring and fill responsibility
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: the program page (read 2026-12-02) announces GF180MCU Run 3 with the 1x1, 0.5x1, 1x0.5 and 0.5x0.5 slots and says usable area is smaller "due to the seal ring (~26µm each side)". It does not say who inserts the seal ring or the fill. The project template inserts the seal ring with LibreLane's `KLayout.SealRing` and fills with the PDK's KLayout script; the precheck checks density.
- Evidence: `https://wafer.space/` (2026-12-02); ws-precheck @ `9b4e7dab` `README.md`; gf180mcu-project-template @ `d99f6e1b`.
- Options: (a) the profile requires the seal ring and fill in the submitted layout (`requires.seal_ring`, `requires.fill` true), as the template produces them; the slot table and Run 3 deadlines are profile data and `notes` | (b) assume the platform adds them and require neither | (c) require the seal ring only
- Recommendation: (a). A layout that already has both passes the precheck either way; a layout without them fails the density check today.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-21: Tiny Tapeout profile data pin
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: tt-support-tools moved from the pinned `9d13ff3e` to `76fd03a5` (2026-12-02). Tile tables, pin templates and check lists change per shuttle (TTSKY, TTIHP, TTGF series). The ttsky template's `info.yaml` (`a42e6662`) lists tiles `1x1, 1x2, 2x2, 3x2, 4x2, 6x2, 8x2` and `yaml_version: 6`.
- Options: (a) keep the profile data at the pinned commit; a CI job (`shuttle-drift`, informative, weekly) reads the tools at their head and reports any change to the tile table, the template DEF names, the check list or `yaml_version`; a maintainer re-pins with a new profile version | (b) follow the head automatically | (c) pin and never check
- Recommendation: (a). The pin keeps golden cases reproducible; the drift report tells a maintainer when a profile update is due.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-22: Program profile delivery before the catalog carries programs
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: the spec distributes profiles through the PDK catalog, but `pdk::Catalog` has no program index today.
- Options: (a) a `ProfileSource` interface with three sources, in priority order: project-local files `<project>/shuttle/profiles/*.json` (marked "project"), the catalog (marked "catalog", through an adapter added when the catalog gains an optional `programs` index, an additive edit of `pdk/catalog`), and the built-in profiles embedded as assets (marked "built-in"); the highest version of an id wins and the source is shown | (b) wait for the catalog | (c) compile profiles into C++
- Recommendation: (a). Profiles stay data, as P-15 requires, and the catalog channel is added without changing the profile model.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-23: Reading and writing Tiny Tapeout `info.yaml`
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: Hefesto has no YAML reader. The spec requires unknown keys to be preserved; the template file carries comments that users rely on.
- Options: (a) a native, bounded YAML-subset reader and writer in `tapeout/shuttle/meta/`: block mappings and sequences, plain, single- and double-quoted scalars, comments, optional `---` markers around one document; edits keep key order, comments and unknown keys; anchors, aliases, tags, flow collections other than `[]` and `{}`, and multiple documents are rejected | (b) add yaml-cpp | (c) regenerate the file, dropping comments
- Recommendation: (a). The subset is what the program's template uses, a native reader stays within the input limits (Q-TAPEOUT-24) and needs no new dependency, and round-tripping keeps the user's comments.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-24: Input limits of shuttle export
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02 for crafted-input resource limits in both modes, with the recommended values); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: shuttle export reads profiles (some project-local, so untrusted), metadata files, a template clone and a manifest, and writes paths taken from profile data.
- Options: (a) the limits of `tapeout-shuttle-packages` "Package input limits" (profile 1 MiB, depth 32, 4 096 array items, 4 096-byte strings; `info.yaml` 256 KiB, 4 096 lines of 4 096 bytes, depth 16, no anchors, aliases, tags or second document; `doc/info.json` 256 KiB, depth 32; manifest 1 MiB, 16 384 lines; package paths relative, no `..`/`.`/empty segment, no NUL, backslash or colon, 255 bytes per segment, 1 024 in all, 256 entries; `.zip` 65 535 entries and under 4 GiB; never write through a symbolic link), in both modes, each with a `TAPEOUT-SHUTTLE` code naming the limit, nothing written | (b) no limits
- Recommendation: (a).
- Resolution: approved 2026-12-02 as recommended: (a). `tapeout-shuttle-packages` "Package input limits".

### Q-TAPEOUT-25: Sign-off result before the checklist lands
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: export and the readiness summary need the sign-off result (`tapeout-signoff-checklist`), which the parallel change `m13-tapeout-signoff` builds and which is not on main.
- Options: (a) a `SignoffPort` interface owned by this change (`run(request) -> SignoffSummary`: ready flag, per item id, program name, result, severity, stale flag, report folder), a stub adapter that reports every program item `not-run` and the package not ready with "sign-off checklist not available in this build", a scripted test adapter, and an adapter to the checklist's API in `tapeout/shuttle/signoff/` once it is on main | (b) wait for the checklist | (c) run a private subset of checks in this change
- Recommendation: (a). Export, validation and the wizard can land and be tested now, the stub can never claim `ready`, and no check is implemented twice.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-26: Seal-ring and fill steps of final assembly before their changes land
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: "Final layout assembly" adds the seal ring and the fill cell when the profile requires them; `m13-tapeout-sealring` and `m13-tapeout-fill` build those generators in parallel.
- Options: (a) `SealRingPort` and `FillPort` interfaces with stub adapters that report "unavailable"; when a required step's port is unavailable, export accepts a seal ring or fill already in the user's layout (detected through the profile's `seal_ring_cell` and `fill_cell` name patterns), else it stops with a `TAPEOUT-SHUTTLE` code naming the step; `-draft` writes the package anyway and the readiness summary says not ready | (b) skip the step silently | (c) refuse every required-step export until both changes land
- Recommendation: (a). Users who made their seal ring and fill with the PDK's own scripts can export today, and nothing incomplete is presented as ready.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-27: Owner of the program profile model
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: "Program profile format" is a requirement of `tapeout-shuttle-packages`, but the checklist (`m13-tapeout-signoff`) reads the profile's `checks`, `requires`, `layers` and `slots`.
- Options: (a) this change owns the profile model and reader (`hefesto/tapeout/shuttle/profile/profile.hpp`) and publishes it as a read-only contract in its round-1 scaffold; the checklist reads it; if the checklist lands an interim profile type first, the adapter of Q-TAPEOUT-25 maps between them and the interim type is retired at the M13 exit | (b) the checklist owns it | (c) two separate models
- Recommendation: (a). The requirement lives in this capability; one model avoids two readers of the same JSON.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-28: `.zip` package format
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: the spec exports a `.zip` archive on iPadOS. Hefesto has a tar writer and zlib, but no ZIP writer.
- Options: (a) a Hefesto ZIP writer on zlib: deflate (method 8), entries sorted by path, every timestamp 1980-01-01 00:00, no extra fields, file mode 0644, no ZIP64 (limits in Q-TAPEOUT-24), `MANIFEST.sha256` included, so identical packages give identical archives; on desktop with `-zip`, on iPadOS always | (b) store-only entries | (c) `.tar.gz`
- Recommendation: (a). Deterministic, readable by every platform's archive tool, and no new dependency.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-29: Port order and directions of the black-box Verilog
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: "Generated companion views" fixes the port set of `src/project.v` but not its order, bus form or what to do with a port that has no `class`.
- Options: (a) bits of one bus (`name[i]`) collapsed to `name[msb:lsb]`; ports in the order of the program's template module when the profile gives one (Tiny Tapeout: `ui_in`, `uo_out`, `uio_in`, `uio_out`, `uio_oe`, `ua`, `ena`, `clk`, `rst_n`, then `VGND`, `VDPWR`, `VAPWR` present), else signal ports sorted by name then power pins; a port with no `class` is written `inout` with a warning; a bus with missing bits stops export naming the bits | (b) LEF pin order | (c) always sorted by name
- Recommendation: (a). It matches the template a reviewer compares against and is deterministic.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-30: Target folder rules
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: the spec writes only the listed files into a template clone and leaves the rest unchanged, but does not say what happens in a non-empty folder that is not a clone, or to files left by a previous export.
- Options: (a) a target is accepted when it is empty, a template clone (the profile's `template_marker` path exists, for example `info.yaml` with `.github/` for Tiny Tapeout), or a folder holding a `MANIFEST.sha256` that Hefesto wrote; files of an earlier manifest that this export no longer lists are reported in the summary and kept; any other non-empty folder is refused; every file is written to a temporary name and renamed, and `MANIFEST.sha256` last | (b) overwrite whatever is there | (c) always require an empty folder
- Recommendation: (a). Nothing the user did not ask for is deleted, a re-export into the same clone works, and an interrupted export never leaves a manifest that matches partial content.
- Resolution: approved 2026-12-02 as recommended: (a).

### Q-TAPEOUT-31: IHP repository name and `doc/info.json` generation
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation); proposed 2026-12-02 by the `m13-tapeout-shuttle` plan
- Finding: the program's `gen_structure.py` draws the four digits at random without a collision check, writes `info.json` with `setdefault` (existing values win), and defaults `process` to `SG13CMOS`.
- Options: (a) Hefesto proposes four random digits (from the platform random source, not seeded) and the user keeps or edits them; an existing `doc/info.json` is merged as the program merges it (existing values win, unknown keys kept); `pdk_version` is always set from the project's PDK pin and `technology` to `IHP`; `process` defaults as the program's does and is editable; the category table is profile data from `ip-categories.json` @ `18b9e30f` | (b) derive the digits from a hash of the top cell name | (c) require the user to type the name
- Recommendation: (a). It produces what the program's own generator produces, and the user decides the final name.
- Resolution: approved 2026-12-02 as recommended: (a). `tapeout-shuttle-packages` "IHP Open-Silicon-MPW metadata".

### Q-TAPEOUT-32: IHP seal ring assembly follows the PDK's `generate_seal.py`
- Kind: ambiguity
- Finding: Q-TAPEOUT-13 and the spec say IHP's Magic scripts give cells only. At the IHP pin `5e6d592e`, `libs.tech/magic/generate_seal.py` (Apache-2.0, written for IHP in 2025) does assemble them. It takes the padframe width and height in µm and an optional extra separation, adds a separation of `u2i(10.8 + 2·extra)` to each dimension, and sets the side length to that sum minus 7000 internal units. It names the side cells `sealring_side` (square frame) or `sealring_side_topbottom` and `sealring_side_leftright` (not square), and places `sealring_corner` and the sides in a new cell `sealring_complete`, with the instance names `sealring_corner_sw|se|nw|ne` and `sealring_side_s|w|e|n`, at fixed offsets (5640, −1360, +2140 internal units). It writes `.mag` files with `writeall force`. The spec's `_h`/`_v` suffixes and its "edge length minus the two corner spans" were a guess.
- Evidence: IHP `ihp-sg13g2/libs.tech/magic/generate_seal.py:96-200`.
- Options:
  - (a) follow `generate_seal.py`: its inputs, separation, cell and instance names, placements and `sealring_complete` top cell; amend the spec
  - (b) keep the spec's own assembly with `_h`/`_v` suffixes
- Recommendation: (a). It is the PDK's Magic-based reference, so it can be captured from Magic in CI and matched exactly; (b) would be a Hefesto invention with no reference.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a). The IHP recipe reproduces `generate_seal.py`'s assembly; `tapeout-seal-ring` "IHP seal ring cells" is amended and "IHP seal ring assembly" is added (`openspec/changes/m13-tapeout-sealring`, design D6). Its two suspect behaviours are Q-TAPEOUT-33 and Q-TAPEOUT-34.

### Q-TAPEOUT-33: `generate_seal.py` adds the separation twice to the height of a square frame
- Kind: bug (to verify)
- Behavior: for a non-square frame the script sets `sealring_iheight = u2i(H) + separation`. For a square frame it sets `sealring_iheight = sealring_iwidth + separation`, and `sealring_iwidth` already includes the separation, so the height gets it twice. The vertical sides still use the side cell of length `iwidth − 7000`, placed from y = 5640, while the north corners are placed at `iheight − 1360`. This reads as a gap of one separation (at least 10.8 µm) between each vertical side and its north corner, and a "square" ring taller than it is wide.
- Evidence: IHP `ihp-sg13g2/libs.tech/magic/generate_seal.py:118-140, 160-175`.
- Options:
  - replicate
  - fix: `sealring_iheight = u2i(H) + separation` in both branches, so a square frame gives a square, closed ring
- Recommendation: verify with the capture (TAPEOUT-SEAL-10, a square 1000 µm frame). If Magic's `sealring_complete` shows the gap or the extra height, fix it in both `magic-compat` modes (a ring with a gap is not a seal ring) and record the case as a documented deviation; if it does not, replicate.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: verify, as a conditional rule: fix in both modes, with a documented TAPEOUT-SEAL-10 deviation, if the capture shows the gap or the taller ring; replicate otherwise. The outcome is recorded here as a `Verified` line with the capture run id (`openspec/changes/m13-tapeout-sealring`, task 2.6, design D6).
- Verified 2026-12-06 (task 2.6): the capture shows the gap. TAPEOUT-SEAL-10 (`generate_seal.py 1000`, Magic) was captured by golden-capture runs 46914302611 (committed expected/), 46919627609 and 46919635295 (identical): `sealring_complete.ring.txt` reads `layer 1/0 components 2 gap 10800` on every metal and the extent is 206440 x 208600 internal units, i.e. the ring is open and taller than wide. So the fix applies in both magic-compat modes: Hefesto's square frame uses `u2i(H) + separation` (`ihp::square_height`, `ihp::kSquareHeightFixed`), its ring is closed and 206440 x 206440 units, and TAPEOUT-SEAL-10 carries the decided deviation in `tests/golden/deviations.toml` (tests "the square frame's height, both branches" and "a square IHP frame is closed in both modes").

### Q-TAPEOUT-34: `generate_seal.py` decides "square" by comparing the argument strings
- Kind: quirk
- Behavior: `frame_width != frame_height` compares the command-line strings, so `1000 1000.0` is treated as not square: the script makes two side cells of the same length, `sealring_side_topbottom` and `sealring_side_leftright`, instead of one `sealring_side`. Apart from Q-TAPEOUT-33, only the cell names differ.
- Evidence: IHP `ihp-sg13g2/libs.tech/magic/generate_seal.py:88-92, 126-140`.
- Options:
  - replicate (compare the strings)
  - fix: compare the parsed values in internal units
- Recommendation: fix, in both modes. Hefesto's inputs are numbers (from the dialog or the command), and cell names must not depend on how a number was typed.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: fix in both modes: the frame is square when its two dimensions are equal in internal units. TAPEOUT-SEAL-11 captures `1000 1000.0` and carries a documented deviation for its cell names (`openspec/changes/m13-tapeout-sealring`, design D6).

### Q-TAPEOUT-35: Where the sky130 seal ring templates come from
- Kind: platform
- Finding: the sky130 generator stretches template `.mag` files and interprets them in the seal-ring-only technology `sky130seal_ring.tech`. open_pdks installs all of them in `<variant>/libs.tech/magic/seal_ring_generator/` (present in the pinned stand-in `5740c4a8` of `c6df28c1`). The iPadOS "layout essentials" set includes `libs.tech` (Q-TAPEOUT-17).
- Options:
  - (a) read the templates and the technology from the PDK version the project pins, read-only; error `TAPEOUT-SEALRING-010` naming the missing file when they are absent
  - (b) bundle a copy of the templates with Hefesto
- Recommendation: (a). The ring then follows the pinned PDK version with no second copy of PDK data to keep in step, and the PDK manager already verifies the files.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a), on every platform (`openspec/changes/m13-tapeout-sealring`, design D5).

### Q-TAPEOUT-36: How the IHP cells are generated: native, PDK Tcl, or both
- Kind: platform
- Finding: the IHP cells are defined by two Tcl scripts: `sealring_side.tcl` (18 rectangles parameterised by `L`) and `sealring_corner.tcl` (219 fixed rectangles). Hefesto embeds Tcl, but on iPadOS PDK scripts may run only from curated packs (`hefesto-scripting` "App Store fallback for iPadOS"). Device PCells already follow a rule: a native generator, byte-identical to the Tcl one, used only for the PDK version it was checked against, with the Tcl generator as the fallback (`hefesto-scripting` "Native PCell generators validated against Tcl").
- Options:
  - (a) the PCell rule: native C++ cells for the pinned IHP version (the corner as a generated, committed table); for any other version, source the PDK's scripts in the project interpreter; CI checks native against Tcl
  - (b) always source the PDK's Tcl scripts
  - (c) native only, for every IHP version
- Recommendation: (a). It works on iPadOS without running PDK scripts, follows the device PCells' rule, and cannot silently diverge from a newer PDK.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a). The native cells are keyed to the SHA-256 of the two scripts at IHP `5e6d592e`; another digest falls back to the scripts or, where scripts may not run, reports `TAPEOUT-SEALRING-011` (`openspec/changes/m13-tapeout-sealring`, design D6).

### Q-TAPEOUT-37: Reference generator and pin for the gf180mcu seal ring
- Kind: platform
- Finding: the spec names "the PDK's KLayout `sealring.py`", run by LibreLane `KLayout.SealRing` (LibreLane `8494d4fe`, `librelane/steps/klayout.py:898-1018`); the wafer.space template inserts it the same way (gf180mcu-project-template `d99f6e1b`). Neither the script's path nor its commit is pinned, and the gf180mcuD data set of `scripts/fetch_pdk.py` holds only `libs.tech/magic`.
- Options:
  - (a) pin the exact script LibreLane `8494d4fe` runs for gf180mcuD, at the PDK version the wafer.space template `d99f6e1b` pins, as a new data set `gf180mcu-sealring` of `fetch_pdk.py`; run it in the capture image with KLayout 0.30.0 for the four wafer.space slot sizes and a small square die; write Hefesto's native generator from that file
  - (b) commit seal ring GDS taken from the wafer.space template's own outputs
- Recommendation: (a). It is reproducible in CI, covers sizes the template never builds, and ties the native code to one reviewed source.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a). Task 2.1 records the path, commit and SHA-256 in `tools/golden/pins.toml`, and here as a `Verified` line, before the native generator starts. Outside a program profile the recipe's ring width is the reference script's default; the wafer.space profile sets 26 µm (`openspec/changes/m13-tapeout-sealring`, design D7).
- Verified 2026-12-02 (task 2.1): wafer.space gf180mcu-project-template `d99f6e1b` pins PDK version `792ef67037d74c8c51811eab3ce23cf793491296` (its Makefile's `PDK_COMMIT`; ciel release `gf180mcu-792ef670…`, open_pdks VERSION 1.0.616). At that version open_pdks `gf180mcu/librelane/config.tcl:181` sets `KLAYOUT_SEALRING_SCRIPT` to `$PDK_ROOT/$PDK/libs.tech/klayout/tech/scripts/sealring.py`, which LibreLane `8494d4fe` `KLayout.SealRing` runs for gf180mcuD (`librelane/steps/klayout.py:898-1018`, `run_generic`: `--input`, `--output`, `--die-width`, `--die-height`). The script is `cells/klayout/scripts/sealring.py` of fossi-foundation/globalfoundries-pdk-libs-gf180mcu_fd_pr @ `5e4be8726e2ae8be099c4131f697a353d6457874`, installed as `gf180mcuD/libs.tech/klayout/tech/scripts/sealring.py`, SHA-256 `84cfcb8e2d5cacb018af11856fe8df07f77f10a5b27a476247d5e2599f800ece` (Apache-2.0); it draws the PCell of `tech/pymacros/sealring_cells` (default metal level Metal5, packaging "bonding", ring 16 µm wide, `GUARD_RING_MK` 167/5 over the whole band). Pinned as `[references.gf180mcu-sealring]` in `tools/golden/pins.toml` and the `gf180mcu-sealring` data set of `scripts/fetch_pdk.py` (tree digest `7c701327…`); see `docs/contributing/sealring-references.md`.

### Q-TAPEOUT-38: "Wrap chip" for IHP and gf180mcu
- Kind: ambiguity
- Finding: the spec defines "wrap chip" only for sky130 (ring at the origin, chip at 6 µm). The IHP and gf180mcu rings have their own inner offsets.
- Options:
  - (a) one "wrap chip" for every recipe: read the chip area from the top cell's boundary, generate the ring for it, create `<top>_sealed`, place the ring at the origin and the top at the recipe's inner offset (sky130 6 µm; IHP the offset at which `generate_seal.py`'s frame starts inside `sealring_complete`; gf180mcu the ring width, 26 µm for wafer.space)
  - (b) sky130 only; the user places IHP and gf180mcu rings by hand
- Recommendation: (a). The same action on every PDK, each offset taken from the reference geometry.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a); requirement "Wrap chip for every recipe" is added to `tapeout-seal-ring` (`openspec/changes/m13-tapeout-sealring`, design D8).

### Q-TAPEOUT-39: Overwriting existing outputs for the IHP and gf180mcu recipes
- Kind: ambiguity
- Finding: the sky130 reference refuses to overwrite its outputs unless forced (spec, "sky130 seal ring assembly"); IHP's `generate_seal.py` always overwrites (`writeall force`); the gf180mcu reference writes a GDS through KLayout.
- Options:
  - (a) one rule for every recipe: an existing target file is left unchanged and named in an error unless `-force` (or the dialog's "Replace") is given
  - (b) replicate each reference (IHP always overwrites)
- Recommendation: (a). An editor must not silently replace user files, and the references are host scripts, not Magic behaviour.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a), in both modes; error `TAPEOUT-SEALRING-020` (`openspec/changes/m13-tapeout-sealring`, design D9).

### Q-TAPEOUT-40: Command and desktop surface of seal ring generation
- Kind: ambiguity
- Finding: the spec describes the generators and "wrap chip" but no command or dialog.
- Options:
  - (a) a Hefesto console command `sealring` (subcommands `recipes`, `generate`, `wrap`, `find`), callable from Tcl, the console and `hefesto-cli` scripts, plus a desktop "Tapeout > Seal Ring…" dialog with recipe, die size, `outer`, separation and placement fields and a live preview of the ring's outline over the chip; the dialog only issues `sealring` commands
  - (b) Tcl procedures that mirror the reference scripts' arguments, and no dialog
- Recommendation: (a). One command layer for scripts, CLI and UI (as `plot` and its export dialog), and a preview so the user sees the ring before any file is written.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a); requirements "Seal ring command" and "Seal Ring dialog" are added to `tapeout-seal-ring` (`openspec/changes/m13-tapeout-sealring`, design D9, D10).

### Q-TAPEOUT-41: Input limits of seal ring generation
- Kind: platform (hardening)
- Finding: the generators take die sizes from the user and read PDK template and script files, and nothing bounds them. A huge die overflows the 32-bit internal coordinates (sky130 `magscale 1 2`: 1 µm = 200 units) and the slot-array counts.
- Options:
  - (a) each die side at most 50 000 µm after the ring is added (above any reticle field); sizes are finite decimals with at most 6 fractional digits; each template or script file at most 4 MiB, 64 MiB in total; the preview computed off the UI thread and cancellable; over a limit the request fails with a coded error and nothing is written
  - (b) no limits beyond the 32-bit range
- Recommendation: (a), in both `magic-compat` modes.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a), in both modes; requirement "Seal ring input limits" is added (`openspec/changes/m13-tapeout-sealring`, design D13).

### Q-TAPEOUT-42: How a placed seal ring is recognised
- Kind: ambiguity
- Finding: fill (obstruction), density (boundary) and the sign-off checklist (ring present) need to know whether and where a top cell has a seal ring, also for rings made outside Hefesto.
- Options:
  - (a) by reference geometry: a child instance of a cell named as a recipe's top cell (`advSeal_6um_gen`, `sealring_complete`, the gf180mcu reference's top cell) or, for gf180mcu, `GUARD_RING_MK` 167/5 shapes; one query, `tapeout::sealring::find_seal_ring`, returns the recipe, the instance and the ring's outer and inner rectangles; no new file property
  - (b) a Hefesto property written into the generated cell's `.mag`
- Recommendation: (a). It also recognises rings made by the reference scripts, and keeps the `.mag` files identical to the references.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a); requirement "Seal ring recognition" is added; m13-tapeout-fill and m13-tapeout-signoff call the query (`openspec/changes/m13-tapeout-sealring`, design D11).

### Q-TAPEOUT-43: How DRC cleanliness of a generated ring is shown
- Kind: ambiguity
- Finding: the spec requires that DRC errors under a ring are reported, not waived, but says nothing about showing that Hefesto's ring itself is clean. Sign-off DRC for gf180mcu and IHP is a KLayout deck (P-18), and the sky130 ring is a GDS-backed abstract view, so Magic DRC does not see its geometry.
- Options:
  - (a) two checks: a golden case per PDK in which Magic's DRC result on the sealed test chip is captured and Hefesto's DRC must report the same; and a CI-only `sealring-validate` mode of `golden-capture.yml` that runs the PDK's KLayout DRC deck (KLayout in the capture image) on the reference ring and on Hefesto's ring, where Hefesto's ring may not report any rule the reference ring does not
  - (b) Magic DRC only
- Recommendation: (a). It shows the ring is as clean as the PDK's own, under the deck the fab gates on, without running KLayout in Hefesto.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (a); requirement "Seal ring DRC cleanliness" is added (`openspec/changes/m13-tapeout-sealring`, design D12).

### Q-TAPEOUT-44: Command names for fill and density
- Kind: ambiguity
- Finding: the spec requires CLI and script access to fill and density but names no command. Magic already has a `fill` command (extend paint across the box, `commands/CmdFI.c`; registered in Hefesto by `db/commands_paint.cpp`), so that name cannot be reused. The open_pdks flows are Python scripts (`generate_fill.py`, `check_density.py`) with their own arguments. The other M13 changes (seal ring, sign-off, shuttle packages) add their own commands.
- Options:
  1. Two native commands, `fillgen` (`run`, `clear`, `status`, `recipe`, `nofill`) and `density` (`check`, `rules`, `report`), plus `hefesto-cli --fill <layout>` and `--density <layout>` for headless runs with the reference scripts' options (`-keep`) and exit status.
  2. One `tapeout` command with `fill` and `density` subcommands, shared with the other M13 changes.
  3. Script commands only, no CLI flags.
- Recommendation: (1). Separate roots avoid a command shared with the parallel M13 changes; the CLI flags make CI use one line, as the open_pdks scripts are. Exit status 0 when every blocking rule passes, 10 when a density rule fails, 1 for other errors (the `--netlist` convention).
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: option (1). `fillgen` and `density` commands, and `hefesto-cli --fill` and `--density` with exit status 0 / 10 / 1. Specified in `tapeout-fill-and-density` "Fill and density commands".

### Q-TAPEOUT-45: Format and location of fill recipes and density rule sets
- Kind: ambiguity
- Finding: the spec says recipes and rule sets are data "shipped in the PDK pack or in Hefesto's PDK profile" but gives no format, schema, lookup order or override.
- Options:
  1. JSON with a `schema` version, bundled as `assets/tapeout/fill/<family>.json` (recipes and rule sets of one PDK family), overridable by a project file named in `hefesto.project` (`tapeout.fill.recipes`); unknown fields rejected; each rule carries its source trace.
  2. TOML, same layout.
  3. Compiled-in C++ tables, no data files.
- Recommendation: (1). JSON is already parsed in the core (nlohmann_json); data files let the PDK pack and the project override values without a rebuild; rejecting unknown fields catches typos in limits that gate tapeout.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: option (1). Lookup order: project file, then the PDK pack's `libs.tech/hefesto/fill.json` when present, then the bundled asset; the first file that defines a recipe or rule id wins for that id. Specified in "Fill recipe and rule-set data".

### Q-TAPEOUT-46: Input and resource limits for fill and density
- Kind: platform
- Finding: fill and density read recipe and rule-set files, project settings, command arguments, `.mag` properties written by Hefesto (the fill digest and the no-fill list) and any layout size. Without caps, a crafted recipe (a 1 nm tile on a 10 mm die) or a huge die can exhaust memory or run for hours, on iPadOS especially.
- Options:
  1. Fixed caps in both modes, each with its own diagnostic and nothing written at the cap: data file 1 MiB; 256 recipes and 1,024 rules per file; 64 fill layers per recipe; tile, window and step sizes 1 µm to 100 mm; halo at most half the tile; 65,536 fill tiles per run; 4,194,304 density tiles or windows per rule; fill shapes per run `tapeout.fill.max-shapes` (default 50,000,000 desktop, 10,000,000 iPadOS; a setting); 65,536 entries in the no-fill list; property values 1 MiB.
  2. No caps beyond memory.
- Recommendation: (1), under the user's standing rule for input limits (fixes in both modes, recommended values).
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; input limits are also pre-approved by the user's standing rule for fuzz and hardening caps)
- Resolution: option (1), in both modes, with diagnostics `TAPEOUT-FILLGEN-003` and `TAPEOUT-DENSITY-007`. Specified in "Fill and density input limits".

### Q-TAPEOUT-47: Intermediate tile data of the sky130 flow
- Kind: platform
- Finding: `generate_fill.py` writes one GDS file per tile and then a top `.gds.gz` whose tiles are read-only abstracts pointing at those files through `GDS_FILE`; it uses temporary script files and removes intermediates unless `-keep` is given. The spec forbids `/tmp` files and subprocesses but does not say where the tile streams live.
- Options:
  1. Hold each tile's GDS stream in memory; spill to the project cache (`<project>/.hefesto/cache/tapeout-fill/`) when the streams exceed 512 MiB; remove the cache files after the final write; `-keep` (and `fillgen run -keep`) writes the tile files next to the output, as the reference does.
  2. Always write tile files next to the output.
  3. Memory only.
- Recommendation: (1). Same output bytes as the reference; bounded memory on iPadOS; no system temporary directory.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: option (1). Specified in "In-process execution on every platform" (amended).

### Q-TAPEOUT-48: How stale fill is detected and persisted
- Kind: ambiguity
- Finding: the spec says fill is stale "whenever any drawn geometry in the top hierarchy changes after generation" and that the sign-off checklist reports it, but not how a change is detected, nor across save and reopen. The cell database has a `modified` flag and timestamps but no edit counter.
- Options:
  1. A SHA-256 digest of the drawn geometry reachable from the top cell (paint per plane and type, uses with their transforms and arrays; labels and the fill cells excluded), computed at generation and stored with the recipe id as the top-cell property `HEFESTO_FILL_DIGEST`. Status queries recompute it on demand (the desktop after each command that modified a cell, debounced); `stale` when it differs, `none` without a fill cell, `current` otherwise.
  2. Compare cell timestamps.
  3. Track edits through the undo log in the session only.
- Recommendation: (1). It survives save, reopen and edits made outside Hefesto; timestamps change on mere saves and miss external edits; undo-log tracking is lost on reopen.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: option (1). Specified in "Fill staleness".

### Q-TAPEOUT-49: Where "no fill over" is stored
- Kind: ambiguity
- Finding: the spec lets the user mark a cell instance "no fill over" but does not say where the mark lives. Magic 8.3.694 `.mag` files keep properties on cell definitions, not on uses.
- Options:
  1. A property on the parent cell, `HEFESTO_NOFILL`, listing the use ids; Magic keeps the property and ignores it; renaming a use updates the list; a deleted use drops out.
  2. Paint `fillblock` (or the PDK's blockage layer) over the instance's bounding box.
  3. A project sidecar file.
- Recommendation: (1). It travels with the layout, stays editable, and does not add geometry that Magic or a foundry would see.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: option (1). Specified in "Fill blockage and protected regions" (amended).

### Q-TAPEOUT-50: Names and location of the density report files
- Kind: ambiguity
- Finding: the spec lists a JSON report, a table and the reference text, but no file names or directory.
- Options:
  1. `<project>/tapeout/density/<top>.json`, `<top>.txt` (table) and, for exact rule sets, `<top>.check_density.log` (the reference text); next to the layout when there is no project; written atomically; `density check -o <dir>` overrides.
  2. Report to the console only.
- Recommendation: (1). The sign-off checklist and shuttle packages can link stable paths.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: option (1). Specified in "Density report" (amended).

### Q-TAPEOUT-51: Who runs the KLayout density decks
- Kind: platform
- Finding: P-18 says KLayout-based density sign-off runs as an external process on desktop. The density rules of IHP, gf180mcu (LibreLane, wafer.space) and the sky130 precheck exist as KLayout decks. Both this capability and `tapeout-signoff-checklist` could own that runner.
- Options:
  1. The sign-off checklist owns the external KLayout runner and its report import; this capability computes native density for every rule set, labels results of KLayout-defined rules "native (not sign-off)", and the Fill & Density panel shows imported deck results next to native ones when the checklist provides them.
  2. This capability runs the density decks itself.
- Recommendation: (1). One external-process runner for all KLayout items; no overlap between the parallel M13 changes.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: option (1). Specified in "KLayout density decks".

### Q-TAPEOUT-52: Lattice parameters of native fill
- Kind: ambiguity
- Finding: the native algorithm places fill "on a fixed lattice anchored at the chip origin" but the spec gives no cell size, pitch or order for IHP or gf180mcu.
- Options:
  1. Per fill layer in the recipe: a square cell size and a pitch (cell size plus the fill-to-fill spacing), with values from the PDK's fill rules and filler macro defaults, each with a source trace; sites visited row-major (y, then x) from the lattice origin; a site is legal when the cell, grown by the fill-to-drawn spacing, misses every obstruction; placement in a window stops at the target density.
  2. A free-form optimiser that maximises uniformity.
- Recommendation: (1). Deterministic and simple to check against the rules; the optimiser can come later behind a recipe option.
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-tapeout-fill`)
- Resolution: option (1). Specified in "Native fill for KLayout-only PDKs" (amended).

### Q-TAPEOUT-53: Sign-off input identity and OASIS input
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: `tapeout-signoff-checklist` "Checklist model" identifies the input by its SHA-256, but does not say which bytes are hashed for a compressed `.gds.gz`, or how the record-level items (cell names, zero-area paths, layer pairs) run on an OASIS input.
- Options:
  - (a) Hash the file bytes exactly as they will be submitted (the compressed bytes for `.gds.gz`), and also record the SHA-256 of the decompressed stream; decode OASIS with Hefesto's OASIS codec (M6) and feed its decoded cells and elements to the same record-level checks as GDS records, through one element-event interface that both sources implement, naming offenders with the OASIS cell names.
  - (b) Hash only the decompressed stream; refuse OASIS input.
  - (c) Hash the file bytes only; check OASIS inputs on the imported layout instead of records.
- Recommendation: (a). The submitted file is what the program receives, so its bytes are the identity; the decompressed hash lets a `.gds` and its `.gds.gz` be recognised as the same layout. Decoding with the M6 codec into one event interface keeps one implementation of every record-level check.
- Resolution: approved 2026-12-02 with (a): the input identity is the SHA-256 of the file bytes as submitted, with the decompressed-stream SHA-256 recorded beside it for `.gds.gz`; OASIS inputs are decoded with the M6 OASIS codec and checked by the same record-level checks as GDS, through one element-event interface.

### Q-TAPEOUT-54: What makes a sign-off result stale
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the spec makes every result stale when the input hash, the PDK pin or the profile version changes. Items also read other inputs (the LVS reference netlist, the LEF, Verilog and pin template, a KLayout deck and its `-rd` variables, the KLayout version, the waiver store), and the open layout can be edited without a new export. Which of these make a result stale, and does a new Hefesto version?
- Options:
  - (a) Run key = input SHA-256 + PDK family, variant and version hash + profile id and version: any change makes every item stale (the spec rule). Each item also records an input fingerprint (the SHA-256 of each extra file it read, the deck path and its SHA-256, the `-rd` variables, the KLayout version string); a change marks only that item stale. A waiver change re-evaluates `ready` without re-running items. Editing the open layout after the export does not make results stale; the panel shows "The open layout differs from the signed-off file" until a new export. A different Hefesto version is recorded and shown, and does not make results stale.
  - (b) Only the spec's three inputs; everything else is the user's responsibility.
  - (c) (a), but any layout edit also makes every item stale.
- Recommendation: (a). It keeps the spec rule, catches an item that would otherwise silently use an old netlist or deck, and does not mark a submitted file stale for edits that are not in it.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-55: Sign-off run folder, run id and retention
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the spec puts each run in `signoff/<run-id>/` but does not define the run id, which run is the current one, how many runs are kept, or where a headless run without a project writes.
- Options:
  - (a) Run id `<UTC yyyymmddThhmmssZ>-<first 12 hex digits of the input SHA-256>`, with `-2`, `-3` … appended on a clash; `signoff/latest.json` names the newest completed run and is replaced atomically; every run is kept until the user deletes it (the panel and `signoff delete <run-id>`); a cancelled or crashed run keeps its folder with `results.json` `"state": "incomplete"`, never counts as current, and is listed as such. Without a project, the headless mode writes to `--out <dir>` (default `./signoff/`). Every file is written through a temporary file and a rename.
  - (b) A sequential integer run id, only the last 10 runs kept.
  - (c) One folder per input hash, overwritten by each run.
- Recommendation: (a). Ids sort by time, name the file they checked and do not collide across machines; nothing is deleted behind the user's back, which matters for a record of what was submitted.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-56: Waiver store format and matching
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the spec keys waivers by item id, rule and marker geometry and says a waiver lapses when the marker no longer matches. The file, the geometry match and the lapse of an item-level waiver are not defined.
- Options:
  - (a) One JSON file `signoff/waivers.json` (`"schema": 1`), entries sorted by item id, rule and geometry, each with a stable waiver id, item id, optional rule, optional marker (the marker's rectangles or polygon in integer database units of the top cell, sorted), reason (non-empty, at most 4 096 bytes), author (the settings user name, may be empty) and creation date. A marker waiver matches only a marker of the same item and rule with exactly the same geometry. An item-level waiver records the SHA-256 of the item's sorted message list when it is made and lapses when that changes. Lapsed waivers stay in the file, are shown as lapsed in every report, and never count toward `ready`. When the profile marks an item not waivable, its waivers are inert and a new one is refused with the spec's message.
  - (b) Tolerance-based geometry match (markers within one grid unit).
  - (c) Waivers stored inside each run folder.
- Recommendation: (a). Exact matching is deterministic and conservative (a moved marker is a new problem until a person looks at it); one file under version control is reviewable; keeping lapsed waivers keeps the history visible.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-57: Sign-off session isolation and execution order
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the Magic DRC, antenna and LVS items read the submitted GDS back. Does that happen in the user's editing session, and may items run in parallel?
- Options:
  - (a) Every run uses its own sign-off session: a fresh editor state with the technology of the pinned PDK (the project pin, or the enabled version headless), in which the GDS is read back; the user's open layout, undo history and DRC state are never touched. The run executes on the task executor, off the UI thread, items one after another in profile order, cancellable between items and inside the DRC, antenna, LVS and KLayout items through their cancel flags. A cancelled run is `incomplete`.
  - (b) Run in the user's session after saving.
  - (c) (a) with items in parallel.
- Recommendation: (a). The submitted file, not the editor state, is what is checked (`tapeout-shuttle-packages` "Final layout assembly" requires the read-back too), and a sequential order keeps reports deterministic and the code simple; parallel items can come later behind the same interface if the benchmarks call for it.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-58: Structural items read GDS records, not the imported layout
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: items 1–8 and the record-based parts of 9 and 10 (top cell, units and origin, boundary and size, cell names, layer pairs, zero-area and off-grid geometry, seal ring and fill presence) could run on Hefesto's imported database or on the GDS records. Import normalises (renames, drops degenerate elements, maps layers through the input style), which would hide what these items look for.
- Options:
  - (a) A streaming pass over the GDS records with the existing `gds/stream` record reader, keeping only the structure table (names, references, per-structure bounding boxes, layer pairs used) and reporting offenders as it goes; the top cell's bounding box is computed through references with their GDS transforms, in integer database units. Memory is bounded by the number of structures and references, not shapes.
  - (b) The imported database.
  - (c) KLayout scripts on desktop only.
- Recommendation: (a). It sees the file as the program's precheck does, works on every platform, and stays fast on large files.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-59: Source of the export-dependent layer and name findings
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: "Layer-map sanity" asks for the Magic types that had no GDS mapping on export and the GDS layers the input style did not read; "Cell-name legality and uniqueness" asks for the names Hefesto renamed on export. A GDS alone does not carry these facts.
- Options:
  - (a) When the run starts from a session that has the checked top cell loaded (the desktop panel, or a script), the checklist computes the dropped types from the loaded layout and the active `cifoutput` style, and takes the renamed names from the `gds write` messages of the export that produced the file, when that export happened in the same session and its output hash equals the input hash; the unread input layers come from the Magic DRC item's read-back. A finding whose source is missing is `not-applicable` with the reason ("no layout loaded", "file not exported in this session"), never a pass.
  - (b) Extend `gds-write` to write an export manifest next to the GDS.
  - (c) Leave these findings out.
- Recommendation: (a) now; (b) is a `gds-write` change for a later milestone if headless users ask for it. (a) needs no edit outside the sign-off area and never invents a result.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-60: Manufacturing grid and valid-layer list sources
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the off-grid item needs the PDK manufacturing grid and the layer item needs the valid-layer list "derived from the PDK's layer properties file". Neither the Magic technology file nor the program profile format carries the grid, and Hefesto has no `.lyp` reader.
- Options:
  - (a) A built-in per-family table (sky130, gf180mcu, ihp-sg13g2 and sg13cmos5l: 5 nm, with each family's `.lyp` path inside `libs.tech/klayout/`) that a checklist profile may override with `manufacturing_grid_nm`; the valid list is read from the pinned PDK's `.lyp` with a small native XML reader that collects each `<source>` layer/datatype pair, then the profile's `valid` additions and `forbidden` entries apply. A PDK without the `.lyp` makes the layer item `not-run`, naming the path it looked for.
  - (b) Both lists as profile data only.
  - (c) Valid pairs from the PDK's Magic `cifoutput` style.
- Recommendation: (a). It follows the spec (derived from the `.lyp`), stays right when the PDK updates its layer list, and the XML reader is shared with the `.lyrdb` import.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-61: KLayout deck invocation contract
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: P-18 runs the user's `klayout` as an external process. The executable lookup, the arguments Hefesto controls, the PDK root the deck sees, timeouts and cancellation are not specified, and the core `platform::ProcessRunner` has no cancellation or timeout.
- Options:
  - (a) Executable: the setting `signoff.klayout_path`, else `klayout` on `PATH`; `klayout -v` runs once per run and its output is recorded (no minimum version is enforced; a deck failure is reported with that version). Arguments are an argv vector, never a shell string: `-b -r <deck> -rd input=<absolute file> -rd report=<absolute lyrdb> -rd topcell=<top>` plus the profile's `-rd` variables; a profile may not set `input`, `report` or `topcell`, its variable names must match `[A-Za-z_][A-Za-z0-9_]*`, and no value may contain NUL or a newline. The deck path and the child's `PDK_ROOT` come from the private per-run PDK root of Q-TAPEOUT-14. The working directory is `signoff/<run-id>/klayout/<item-id>/`, which also keeps the stdout and stderr logs. The sign-off area defines an `ExternalToolRunner` interface with a cancel flag and a timeout (default 4 hours per deck, setting `signoff.klayout_timeout_s`); the CLI and desktop hosts implement it with a process group so that cancelling also stops the deck's children. A non-zero exit or a missing report makes the item `fail` with the log tail; a timeout or a cancel makes it `not-run`.
  - (b) Use `platform::ProcessRunner` as is (no cancel or timeout).
  - (c) Run decks through a shell script the user edits.
- Recommendation: (a). It is the smallest contract that is safe (no shell, reserved variables), reproducible (pinned deck, recorded version) and stoppable.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-62: `.lyrdb` import and reports produced elsewhere
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the spec imports a KLayout report database as checklist results and accepts a report produced elsewhere "that names the same input hash or the same top cell and file size". A `.lyrdb` stores the top cell and the original file name, not a hash or a size. How are categories and geometry mapped, and how is a foreign report matched?
- Options:
  - (a) Each `<item>` becomes a marker with its category path as the rule (`M2.b`), its cell, and its geometry (`box`, `polygon`, `edge`, `edge-pair`, `path`, `text`; µm values converted to the input's database units, rounded half away from zero); categories in the profile item's `informational` list are reported but do not fail the item; the item fails when any other marker exists. Every deck run by Hefesto writes `<report>.meta.json` beside the `.lyrdb` with the input SHA-256 and file size. An attached report is accepted when its sidecar names the input SHA-256, or when its `<top-cell>` equals the input's top cell and the input's file size equals the size its sidecar records or, without a sidecar, the size of the file its `<original-file>` names when that file is readable beside the report; it is then marked "matched by top cell and size". Anything else is refused with the reason.
  - (b) Accept on the top-cell name alone, with a warning.
  - (c) Accept only reports run by Hefesto.
- Recommendation: (a). It honours both spec rules without guessing, and lets a desktop run or a program CI artefact unblock an iPad project when the facts match.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-63: Input limits of the sign-off readers
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; input-limit caps are pre-approved with the recommended value). Raised by the `m13-tapeout-signoff` plan.
- Question: which caps apply to the files and user inputs the checklist reads?
- Options:
  - (a) GDS record pass: the `gds-read` record limits, plus at most 1 000 000 structures, 65 535 bytes per name and 100 000 listed offenders per item (further offenders are counted, not listed); `.lyrdb`: at most 512 MiB, 2 000 000 items, 100 000 categories, XML depth 64, no DTD, no entities beyond the five predefined ones; `.lyp`: at most 16 MiB and 10 000 layer entries; `waivers.json`: at most 16 MiB and 100 000 entries; checklist profile JSON: at most 4 MiB; provider result files (density JSON, LVS JSON, fill and seal ring status): at most 256 MiB each; `results.json` read back for freshness: at most 256 MiB; `signoff` command arguments: the command layer's limits, run ids at most 64 characters of `[0-9A-Za-z-]`; KLayout logs: the last 1 MiB of stdout and of stderr kept. Exceeding a cap fails the item, or refuses the file, with a code naming the cap; nothing crashes or truncates silently. Both modes.
  - (b) No caps beyond the available memory.
- Recommendation: (a). Each cap is far above real files and turns a hostile or corrupt file into a reported error.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-64: Results consumed from fill, density, seal ring, LVS and EM/IR
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the density, fill, seal ring, LVS and EM/IR items depend on capabilities planned in parallel (`m13-tapeout-fill`, `m13-tapeout-sealring`, M9 LVS round 8) or later (`reliability-em-check`). What does the checklist call, and what does it report when a provider is missing?
- Options:
  - (a) The checklist defines one small provider interface per item in its own area (`DensityProvider`, `FillStatusProvider`, `SealRingProvider`, `LvsProvider`, `ReliabilityProvider`), each returning the item result, messages, markers and evidence files; providers register in a registry the session owns. Without a registered provider: density and EM/IR are `not-run` ("not available in this build"); fill presence is checked on the GDS records (a structure named `<top>_fill_pattern` or `<top>_fill` instanced by the top) and its freshness is a `warning` ("fill freshness unknown") unless a provider reports fresh or stale; the seal ring is found on the records (an instance of a recipe top cell, `advSeal_6um_gen`, `sealring_complete` or a cell named in the profile's seal ring cell list, or a shape on the profile's seal ring marker layer, such as gf180mcu `GUARD_RING_MK` 167/5, anywhere in the top hierarchy); LVS runs the built-in `lvs` command in the sign-off session and reads its JSON file (`lvs-reports` "JSON file"), passing only on the unique-match classification. A missing reference netlist makes LVS `not-run`, naming the setting to fix. EM/IR is not in the default order and appears only when a profile enables it. The parallel changes' approved rows fix how the providers work once they land: the seal ring provider calls `tapeout::sealring::find_seal_ring` on the sign-off session's read-back (Q-TAPEOUT-42), so the record fallback uses the same recognition rule; the fill provider reports freshness from the fill digest `HEFESTO_FILL_DIGEST` of the loaded project layout (Q-TAPEOUT-48), which a GDS alone does not carry; the density provider runs the density rules in-process on the sign-off session's read-back and links its report files (named as Q-TAPEOUT-50 names them) as evidence, and a density report produced earlier is never taken as a result, because it does not identify the file it measured; and the KLayout density decks are ordinary deck items of the checklist (Q-TAPEOUT-51), whose latest results the Fill & Density panel may read from the run folder.
  - (b) Call the other areas' internals directly.
  - (c) Leave the dependent items `not-run` until every provider exists.
- Recommendation: (a). The change stays inside its area, the parallel changes plug in without editing it, and no item reports a pass it did not check.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-65: Checklist profile interface and the generic profiles
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the program profile model belongs to `m13-tapeout-shuttle` (Q-TAPEOUT-27 (a)), whose header is not on main yet. What does the checklist read meanwhile, where do the fields the checklist needs beyond the published format live, and which checklist runs when no program is selected?
- Options:
  - (a) The checklist reads the shuttle change's program profile model (`hefesto/tapeout/shuttle/profile/profile.hpp`) as a read-only contract. Until that header is on main, MODEL uses an interim `ChecklistProfile` with only the fields the checklist reads, named as in the program profile JSON (`pdk`, `top`, `slots`, `layers`, `requires`, `checks`), and the shuttle change's sign-off adapter (Q-TAPEOUT-25) maps between the two; INTEGRATION retires the interim type at the M13 exit, as Q-TAPEOUT-27 says. The fields the checklist needs beyond the published format (manufacturing grid, a deck's `informational` categories, seal ring marker layer and cell names, pin template path) are requested from the shuttle change as additive optional fields; until they exist, a built-in per-family table supplies them. Generic profiles: one per supported PDK (`generic-sky130`, `generic-gf180mcu`, `generic-ihp-sg13g2`, version 1), data files in the program profile format under `assets/tapeout/signoff/profiles/`, with the spec's default order, no top rule or die area, LVS blocking when a reference netlist is set and `not-applicable` otherwise, the KLayout decks of the spec's table for that PDK as gating items, Magic DRC gating on sky130 and `warning` elsewhere, antenna per "Antenna check item", seal ring and fill not required, every item waivable. A profile can also be loaded from a JSON file given to the `signoff` command.
  - (b) A separate checklist profile model that the shuttle change converts into (rejected by Q-TAPEOUT-27 as two models).
  - (c) No sign-off without a program profile.
- Recommendation: (a). It follows Q-TAPEOUT-27 (one model, owned by the capability whose requirement defines it), lets the checklist land before the shuttle header, gives a useful check before a program is chosen, and keeps every program rule in data.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-66: Report formats in detail
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the spec lists `results.json`, `results.md` and `results.xml` but not how each result maps to JUnit, how determinism is kept, or the JSON layout.
- Options:
  - (a) `results.json`: `"schema": 1`, keys in a fixed order, and every non-deterministic value (start and end time, durations, host name) inside one `"timing"` object per level so that a comparison drops only those; the run key, `state`, `ready`, the blocking item ids, then the items in run order with `id`, `title`, `category`, `severity`, `program_name`, `result`, `stale`, `fingerprint`, `waivers`, `messages` (sorted as each item defines) and `evidence` (paths relative to the run folder). `results.md`: the spec's `| Check | Result |` table, then one section per item that did not pass, with its first 50 messages. `results.xml`: one `testsuite` per run and one `testcase` per item, named by the program check name or else the title; a blocking `fail` gives `<error>`; a `fail` of a warning item and a `warning` give `<system-out>` with the messages; `not-run`, `not-applicable` and an unresolved `external` give `<skipped message=…>`; `waived` gives a passing testcase with a `waived` property; the `testsuite` `errors` count equals the blocking failures.
  - (b) Map every non-pass to `<failure>`.
- Recommendation: (a). CI fails exactly when the run is not `ready`, and the timing split makes "deterministic apart from timestamps and durations" testable byte for byte.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-67: Sign-off command and headless mode
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the scenario "CI-friendly output" needs a headless entry point, and scripts need a command. Neither is named, nor are the exit codes.
- Options:
  - (a) A Hefesto command `signoff` (native, not a Magic command) with subcommands `run [-profile <id|file.json>] [-out <dir>] [-lef <f>] [-verilog <f>] [-netlist <f>] <file>`, `status [<run-id>]`, `list`, `report <run-id>`, `waive <item> [-rule <r>] [-marker <n>] -reason <text>`, `unwaive <waiver-id>`, `attach <item> <report.lyrdb>`, `delete <run-id>` and `profiles`; Tcl results are lists (`status` returns `ready` or `not-ready` and the blocking item ids). The CLI gains `hefesto-cli --signoff <file> [--profile <id|file>] [--out <dir>]`, which runs headless and exits 0 when the run is `ready`, 1 when it completed but is not `ready`, 2 on a usage or input error (unreadable file, unknown profile) and 3 when the run could not complete (cancelled, internal error).
  - (b) A CLI flag only.
  - (c) A separate executable.
- Recommendation: (a). The command serves scripts, the console and the M11 agent alike, the CLI flag maps onto it, and distinct exit codes let CI tell "not ready" from "broken".
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-68: Desktop Sign-off panel scope
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: where does the desktop show sign-off, and what can the user do there?
- Options:
  - (a) A dockable Sign-off panel (Window > Sign-off; the "Sign-off" row of the DRC panel, which today says it arrives in M13, opens it): profile picker; the file to check (the project's last export by default, or a chosen file); Run and Cancel with per-item progress; the checklist in run order with result chips, stale state and severity; a details pane per item with messages, markers (selecting one zooms the canvas to it, on a marker overlay owned by the panel, when the open layout has the checked top cell), evidence files, and the waive and attach actions; the run history; "Open report folder". A banner shows "The open layout differs from the signed-off file" (Q-TAPEOUT-54) and, without `klayout`, which deck items need a desktop with KLayout. iPadOS screens are M14; this change builds the view model so that M14 only draws it.
  - (b) A modal dialog with the results table only.
  - (c) Console only.
- Recommendation: (a), with the board drawn first per the design system (`docs/design/mockups/Signoff.dc.html`).
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-69: Inputs of the pin and power-pin items
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-signoff` plan.
- Question: the pin item compares the submitted LEF and GDS pins against a DEF template, and the power-pin item reads the Verilog. Where do these files come from, which readers parse them, and what happens when one is missing?
- Options:
  - (a) The template DEF path comes from the checklist profile (the shuttle change selects it); the LEF and Verilog paths come from the run request (the shuttle change passes its package files; the command takes `-lef` and `-verilog`; the panel uses the project's last `lef write` output and `src/project.v` when present). DEF and LEF are parsed with Hefesto's `def read` and `lef read` readers in the sign-off session; the Verilog top-module ports are read through the M9 Verilog reader's public header, read-only. GDS pins are the label texts on the profile's pin layers. Without a template the pin item is `not-applicable`; when the profile requires a LEF or Verilog file that was not given, the item fails with "required file not provided".
  - (b) Parse the files with separate readers in the sign-off area.
- Recommendation: (a). It reuses the readers that already match Magic and the M9 netlist code, and never passes an item whose input is missing.
- Resolution: approved 2026-12-02 with (a).

<!-- Q-TAPEOUT-80..93: raised by m13-tapeout-signoff round 1. Numbered from 80 to stay clear of the rows that m13-tapeout-fill, -shuttle and -sealring raise in parallel from 70. -->

### Q-TAPEOUT-80: Does a `not-applicable` blocking item count toward `ready`?
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (CORE).
- Question: Requirement "Checklist model" names only `pass` and `waived` as satisfying a blocking item. A generic profile with no pin template or no reference netlist then could never be `ready`.
- Options:
  - (a) `not-applicable` satisfies a blocking item, like `pass`.
  - (b) Follow the text literally; only `pass` and `waived` count.
- Recommendation: (a). `not-applicable` is only given when the profile does not ask for the check; it never stands for a missing input (that is `not-run` or a failure).
- Resolution: approved 2026-12-02 with (a). Spec scenario "Not-applicable blocking item"; test of the same name in `tests/unit/tapeout/signoff/run/run_test.cpp`.

### Q-TAPEOUT-81: Does a `warning` result on a blocking item block `ready`?
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (CORE).
- Question: some blocking items end in `warning` rather than `fail`, for example fill presence when freshness is unknown. Is that run `ready`?
- Options:
  - (a) No: a blocking item must be `pass`, `not-applicable` or `waived`; a `warning` blocks and can be waived.
  - (b) Yes: `warning` never blocks.
- Recommendation: (a). It follows the spec text and keeps an unknown state from passing silently; the user can waive it.
- Resolution: approved 2026-12-02 with (a). Spec scenario "Warning on a blocking item"; test of the same name.

### Q-TAPEOUT-82: A profile that leaves out a required default item
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (CORE).
- Question: a profile may drop only optional items. What happens when it leaves out one of items 1 to 8?
- Options:
  - (a) Insert the item back before the first later default item of the profile (at the end when there is none).
  - (b) Refuse the profile.
- Recommendation: (a). Program profiles list the program's own checks; refusing them for omitting Hefesto's structural items would make every such profile restate them.
- Resolution: approved 2026-12-02 with (a). Spec scenario "Required item missing from a profile"; test of the same name.

### Q-TAPEOUT-83: Which cells count as PDK library cells for the prefix rule
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (STRUCT).
- Question: library cell names often start with a family namespace (`sg13g2_inv_1` in `sg13g2_stdcell`), not the full library name.
- Options:
  - (a) Exempt names that start with a `libs.ref` library name or with its family namespace (the library name up to and including its first `_`).
  - (b) Exempt only names that start with the full library name.
- Recommendation: (a). It matches how the PDKs name their cells. The cost is that a user cell named `sky130_*` is also exempt.
- Resolution: approved 2026-12-02 with (a). Spec scenario "PDK library cells of IHP are exempt by their family namespace"; test of the same name.

### Q-TAPEOUT-84: Message of the file-stem top-name rule
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (STRUCT).
- Question: which text does the top-name item give when the top must equal the file stem?
- Options:
  - (a) `expected <stem>, got <top>`, the same form as the literal rule and the Tiny Tapeout oracle.
  - (b) A separate text naming the file.
- Recommendation: (a).
- Resolution: approved 2026-12-02 with (a). Requirement "Top-cell rules"; test "top name by pattern and by file stem".

### Q-TAPEOUT-85: Strict GDS framing in the structural pass
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (STRUCT).
- Question: Magic's reader tolerates an element outside a structure, a missing ENDEL or ENDSTR, and a stream without ENDLIB. Does sign-off?
- Options:
  - (a) No: fail item 1 with TAPEOUT-SIGNOFF-100, which stops the run.
  - (b) Tolerate them as Magic does.
- Recommendation: (a). The file is what the foundry receives, and its readers need not be lenient. Native, the same in both `magic-compat` modes.
- Resolution: approved 2026-12-02 with (a). Spec scenario "Malformed stream framing"; test of the same name.

### Q-TAPEOUT-86: What the top bounding box includes
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (STRUCT).
- Question: does the box include text positions, and how are path outlines and non-Manhattan transforms bounded?
- Options:
  - (a) Include text positions, as KLayout's bbox does; Manhattan path outlines exact, with interior joins extended by the half-width; non-Manhattan transforms and segments rounded outward.
  - (b) Shapes only.
- Recommendation: (a). It matches the program prechecks, which use KLayout's bbox.
- Resolution: approved 2026-12-02 with (a). Requirement "Boundary and size"; tests "path_box follows the path outline" and "transform_box applies Manhattan transforms exactly and others outward".

### Q-TAPEOUT-87: Which points the off-grid check tests
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (STRUCT).
- Question: are text positions and reference origins vertices for the off-grid check?
- Options:
  - (a) Test BOUNDARY, BOX and PATH centerline vertices only.
  - (b) Also test text positions and reference origins.
- Recommendation: (a). Texts and placements are not mask geometry; off-grid placed shapes are found through the shapes themselves.
- Resolution: approved 2026-12-02 with (a). Spec scenario "Text off grid"; test of the same name.

### Q-TAPEOUT-88: Large OASIS repetitions in the structural pass
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (STRUCT).
- Question: expanding an OASIS shape repetition can produce millions of instances. How does the pass report them?
- Options:
  - (a) A repetition of more than 16 grid instances is reported by its extreme and first-step instances, without expansion; offenders are counted per representative instance.
  - (b) Expand every instance.
- Recommendation: (a). The bbox and grid checks stay exact, and memory stays independent of the shape count (Q-TAPEOUT-58).
- Resolution: approved 2026-12-02 with (a). Requirement "Zero-area and off-grid geometry"; test "a large OASIS shape grid is reported by its extreme and first-step instances".

### Q-TAPEOUT-89: Undefined references and reference cycles
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (STRUCT).
- Question: how does item 1 treat a reference to an undefined structure, or a reference cycle?
- Options:
  - (a) Notes on item 1 (TAPEOUT-SIGNOFF-107, -106) that do not change its result; the cycle is left out of the closure box.
  - (b) Fail item 1.
- Recommendation: (a). Neither changes which structure is the top; the DRC and LVS items report their consequences.
- Resolution: approved 2026-12-02 with (a). Requirement "Top-cell rules"; tests "a single top cell passes item 1 and notes undefined references" and "a reference cycle is recorded and left out of the closure".

### Q-TAPEOUT-90: Where fill and seal ring cells are recognised
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (STRUCT).
- Question: the record-based fallbacks look for fill and seal ring cells by name. Anywhere in the hierarchy, or only under the top?
- Options:
  - (a) Cells by name only as direct children of the top cell; a seal ring marker layer (gf180mcu 167/5 or the profile's) across the whole top hierarchy.
  - (b) Cells by name anywhere.
- Recommendation: (a). The recipes place fill and the ring in the top cell; a marker layer is found wherever the ring's shapes are.
- Resolution: approved 2026-12-02 with (a). Spec scenario "Seal ring cell below the top"; test of the same name.

### Q-TAPEOUT-91: Nesting depth of profile and results JSON
- Kind: input-limit
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; new crafted-input resource limits are pre-approved with the recommended value). Raised by `m13-tapeout-signoff` round 1 (CORE).
- Question: Q-TAPEOUT-63 caps file sizes but not JSON nesting, which can exhaust the parser's stack.
- Options:
  - (a) Depth 64, checked before parsing: TAPEOUT-SIGNOFF-003 for a profile, TAPEOUT-SIGNOFF-553 for `results.json`.
  - (b) No depth cap.
- Recommendation: (a), the same depth as the `.lyrdb` cap.
- Resolution: approved 2026-12-02 with (a). Spec scenario "Deeply nested profile"; test of the same name.

### Q-TAPEOUT-92: LVS item when no reference netlist is set
- Kind: ambiguity (spec inconsistency)
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (GOLDEN).
- Question: Requirement "Checklist profiles" makes the LVS item `not-applicable` without a reference netlist on a generic profile; Requirement "Results from other capabilities" makes it `not-run` naming the setting.
- Options:
  - (a) `not-applicable` when the profile marks LVS optional (generic profiles); `not-run`, naming the setting, when the profile marks it required.
  - (b) Always `not-run`.
- Recommendation: (a).
- Resolution: approved 2026-12-02 with (a). Spec scenario "No reference netlist on a generic profile". Implemented with the LVS provider in R2 (PROVIDERS, tasks.md 10.3); TAPEOUT-SIGNOFF-22's oracle gets the LVS result then.

### Q-TAPEOUT-93: KLayout version of the golden capture image
- Kind: tooling
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (GOLDEN).
- Question: the pinned gf180mcu.drc (open_pdks 5740c4a8) does not finish in KLayout 0.30.0 (deep mode: "Heap lost: the DeepShapeStore container no longer exists"; flat: "No netlist extractor available"), and tt-support-tools requires klayout >= 0.30.8. TAPEOUT-SIGNOFF-10's deck reference cannot be captured.
- Options:
  - (a) Raise the capture image's `tools.klayout` pin to >= 0.30.8, re-capture the golden cases that use it, then capture TAPEOUT-SIGNOFF-10 three times.
  - (b) Keep 0.30.0 and keep -10's deck verdict as a hand oracle.
- Recommendation: (a).
- Resolution: approved 2026-12-02 with (a). The pin is shared with the OASIS golden cases, so the change is made by the owner of the image pins (`tools/golden/pins.toml`, `tools.klayout`), not by this change. Until then -10's deck verdict stays a hand oracle.

### Q-TAPEOUT-94: Check ids Hefesto has no evaluator for
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (fix pass, review finding 15).
- Question: a profile check whose id is neither a default item nor `klayout:<name>` (a typo such as `top_cell`) became a blocking `package` item with no evaluator: `not-run` for ever, so the run was never ready, while the real `top-cell` was quietly inserted back (Q-TAPEOUT-82).
- Options:
  - (a) Refuse the profile with TAPEOUT-SIGNOFF-007 naming `checks[i].id`, unless the check sets `external` or `program_name` (a program's own check, reported by the program).
  - (b) Accept it with severity `warning`, so it never blocks.
  - (c) Accept it as today.
- Recommendation: (a): a typo is caught when the profile is loaded; program-specific checks stay possible.
- Resolution: approved 2026-12-02 with (a). Spec scenario "Unknown check id" (Requirement "Checklist profiles"); test of the same name.

### Q-TAPEOUT-95: Structural pass limits on references, list repetitions and item messages
- Kind: input-limit
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; new crafted-input resource limits are pre-approved with the recommended value). Raised by `m13-tapeout-signoff` round 1 (fix pass, review findings 1-3).
- Question: Q-TAPEOUT-63's caps did not bound three paths: names only references introduce (10M SREFs to undefined names made 10M table entries), OASIS list repetitions (each element using the modal repetition gets the whole list again from the decoder, up to 2^24 offsets, so N one-byte elements made N x 2^24 sink calls and, for placements, as many references), and item messages other than offenders (undefined structures, cycles, cell-name errors and warnings), which could make a results.json its own reader refuses.
- Options:
  - (a) Count every interned name against the 1 000 000 structure cap (TAPEOUT-SIGNOFF-101); report a list repetition of more than 16 instances by its first instance and the instances at its extreme x and y offsets (exact bounding box; the grid check sees those instances only, as Q-TAPEOUT-88 does for grids), a list placement as one reference per reported instance; charge every decoded list instance, modal reuse included, against 1 000 000 000 per pass (TAPEOUT-SIGNOFF-105); list at most 100 000 messages per item and count the rest in one TAPEOUT-SIGNOFF-103 note.
  - (b) As (a) but expand list repetitions of shapes in full (exact grid check) within the instance budget.
- Recommendation: (a): every path is bounded and the work per element is constant past 16 instances.
- Resolution: approved 2026-12-02 with (a). Spec scenario "Modal list repetition reused by many elements" (Requirement "Sign-off input safety and limits"); regression tests for each path.

### Q-TAPEOUT-96: A run whose final reports cannot be written
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 1 (fix pass, review finding 6).
- Question: when the final `results.*` or `latest.json` cannot be written (a full disk, a read-only `signoff/`), the run returned `complete`, so `--signoff` could exit 0 or 1 with no report on disk.
- Options:
  - (a) Mark the run `incomplete` with reason `write-failed`, try the reports once more with that state, never write `latest.json` for it; `--signoff` then exits 3 (Q-TAPEOUT-67).
  - (b) Fail `run_signoff` with TAPEOUT-SIGNOFF-550 and no run result.
- Recommendation: (a): the items' results stay visible in the panel and the exit code says the run is not usable.
- Resolution: approved 2026-12-02 with (a). Spec scenario "Final reports cannot be written" (Requirement "Run folders and report details"); test of the same name.
### Q-TAPEOUT-70: Abstract views of sky130B seal rings name `sky130A`
- Kind: divergence
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-sealring` round 1 (PR #165).
- Question: the reference generator writes `tech sky130A` into the abstract views for every variant. Should Hefesto copy that?
- Options: (a) magic-compat ON writes `tech sky130A` as the reference does; OFF writes the project's variant | (b) always the project's variant | (c) always `sky130A`
- Recommendation: (a), as implemented in PR #165, with one test per mode.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-71: Warning for 5 nm quadrant misalignment on the default path
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-sealring` round 1 (PR #165).
- Question: without `-exact`, a size on the grid such as 1000.005 µm gives a ring whose quadrants are 5 nm off, with no warning. Should the default path warn?
- Options: (a) issue the TAPEOUT-SEALRING-004 warning on the default path too, in both modes; the geometry stays the reference's | (b) no warning | (c) refuse such sizes
- Recommendation: (a).
- Resolution: approved 2026-12-02 with (a); implementation in round 2.
- Implemented 2026-12-06 (round 2): `request_warnings` gives `TAPEOUT-SEALRING-004` with and without `-exact` (text `size <w> x <h> µm: ...` on the default path), the same in both modes; tests "an on-grid size whose quadrants misalign warns too" and "an on-grid misaligned size warns without -exact (both modes)".

### Q-TAPEOUT-72: `sealring generate` writes files only
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-sealring` round 1 (PR #165).
- Question: the spec said `sealring generate` also loads the ring cell. Loading inside `generate` prints the read lines and rescales the session before the user's own `getcell`, which breaks console parity with Magic in TAPEOUT-SEAL-13.
- Options: (a) amend the spec: `generate` only writes the files and `wrap` loads them | (b) load the cell in `generate` and accept the deviation
- Recommendation: (a).
- Resolution: approved 2026-12-02 with (a); the spec text follows in round 2.
- Implemented 2026-12-06 (round 2): "Seal ring command" now says `generate` writes the files and `wrap` reads the ring cell into the session.

### Q-TAPEOUT-73: Default `-dir` of `sealring generate`
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-sealring` round 1 (PR #165).
- Question: the spec says the default folder is "the project's layout folder". What is that folder for a session?
- Options: (a) the project folder, which is the session's working folder, as R7-SIMCORE-4 defines it | (b) a separate `layout/` subfolder
- Recommendation: (a); the spec wording already says this.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-74: "Wrap chip after generating" in the Seal Ring dialog
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-sealring` round 1 (PR #165).
- Question: what does the dialog's "Wrap chip after generating" option run?
- Options: (a) one `sealring wrap <recipe>` after a successful generate | (b) a separate wrap step the user starts
- Recommendation: (a), as drawn on the board. The board's design sign-off stays with the user.
- Resolution: approved 2026-12-02 with (a).

### Q-TAPEOUT-75: True-window value of a fractional last tile
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-fill` round 1 (COVERAGE).
- Question: Q-TAPEOUT-5 reports a true-window value next to the reference value, with "the 70 µm tile box as denominator". For the fractional last row or column the tile box extends past the layout extent. Which area is the denominator?
- Options:
  - (a) The full 70 µm tile boxes, even past the extent.
  - (b) The window clipped to the extent: covered area over the window area inside the layout.
- Recommendation: (b). It matches the reference's `xfrac`/`yfrac` weighting and equals the true density of a layout made of whole tiles.
- Implemented: (b) (`src/core/src/tapeout/fill/density/stepped_run.cpp`): both the covered area and the window area are taken inside the extent, so paint past `FIXED_BBOX` raises the reference value only.
- Resolution: approved 2026-12-02 with (b): the true-window covered area and window area are both taken inside the extent (`density/stepped_run.cpp`); spec scenario "True-window value of a fractional column" (sky130 stepped density check); tests in `tests/unit/tapeout/fill/density/stepped_test.cpp`.

### Q-TAPEOUT-76: The sky130 KLayout precheck measures merged area
- Kind: magic-difference
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-fill` round 1 (GOLDEN); amends the premise of Q-TAPEOUT-10.
- Question: "Global density" says the sky130 KLayout precheck sums unmerged polygon areas. TAPEOUT-FILL-DEN-06 (mpw_precheck 0941bdc1 `met_min_ca_density.lydrc`, KLayout 0.30.0) measured the merged met2 ∪ met2fill area: 0.55, not the unmerged 0.65.
- Options:
  - (a) The spec sentence becomes "the precheck measures merged area"; the unmerged sum stays an informational value, and `TAPEOUT-DENSITY-006` can no longer change a verdict against the deck.
  - (b) Keep the spec text and the unmerged verdict check as written.
- Recommendation: (a). The captured deck output is the evidence.
- Implemented: nothing yet; the global rules land in RULES (6.3, round 2). The spec sentence was amended when the row was approved.
- Resolution: approved 2026-12-02 with (a): the "Density rule sets" text now says the precheck measures merged area, with spec scenario "Unmerged sum informational"; the unmerged value and `TAPEOUT-DENSITY-006` land with RULES (task 6.3, round 2).

### Q-TAPEOUT-77: gf180mcu density deck has global rules only
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-fill` round 1 (GOLDEN); follows Q-TAPEOUT-7.
- Question: Q-TAPEOUT-7 and task 4.5 expect window rules from the gf180mcu PDK density deck. TAPEOUT-FILL-DEN-10 (gf180mcu_fd_pv 6290c634, the deck open_pdks 5740c4a8 installs) has none: DCF.1b COMP ≥ 25 %, DCF.1d ≤ 70 %, PL.8 Poly2 ≥ 14 %, M1.4..M5.4 and MT.3 ≥ 30 %, plus the region rule DCF.1a.
- Options:
  - (a) The built-in gf180mcu rule set takes these global rules with traces; `gf180mcu-native` fills to at least the global minimums (30 % metal, 25 % COMP, 14 % Poly2) inside its window loop and keeps the per-window target as a recipe value. Task 4.5 folds global rules, not window rules.
  - (b) Keep looking for window rules in another deck; leave gf180mcu-native provisional.
- Recommendation: (a).
- Implemented: nothing yet (task 4.5, round 2).
- Resolution: approved 2026-12-02 with (a): the spec's recipe table and "Density rule sets" text name the deck's global rules; task 4.5 (round 2) folds the global rules into `assets/tapeout/fill/gf180mcu.json` with traces, and NATIVE (task 8.2, round 3) fills to them.

### Q-TAPEOUT-78: What the TAPEOUT-FILL golden cases compare
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-fill` round 1 (GOLDEN).
- Question: (1) "Report files" asks for a byte-equal `<top>.check_density.log`, but `check_density.py` interleaves Magic's stdout and stderr in timing order and prints Magic's banner, build date, host `rlim_cur` and the PDK rc's start-up messages. (2) Design D16 lists `stream_hierarchy` plus `stream_geometry` for TAPEOUT-FILL-01/-02.
- Options:
  - (a) (1) Equality is defined by the `density-text` comparator: time stamps, build date and `rlim_cur` masked, the run's message lines compared as a multiset, data lines and the report part in order; Hefesto writes the data lines and report part exactly and the Magic-console lines it can reproduce. (2) Commit `stream_hierarchy` only, which already compares each tile's geometry per layer, halving the committed size.
  - (b) (1) Byte equality of the whole log. (2) Commit both outputs as D16 says.
- Recommendation: (a). Byte equality of a timing-ordered log is not reproducible even between two Magic runs.
- Implemented: (a) (`tools/golden/compare/density_text.py`, `tests/golden/TAPEOUT/TAPEOUT-FILL-01`, `-02`).
- Resolution: approved 2026-12-02 with (a): "Density report" defines equality of `<top>.check_density.log` by the `density-text` comparator rules; `tools/golden/compare/density_text.py`; TAPEOUT-FILL-01/-02 commit `stream_hierarchy` only.

### Q-TAPEOUT-79: Choosing sky130 fill GDS layers from the panel and scripts
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-fill` round 1 (DESIGN); follows Q-TAPEOUT-9.
- Question: Q-TAPEOUT-9 adds the `gds_layers="x28"` remap set by shuttle profiles, but "Fill and density commands" gives `fillgen run` only `-recipe`, `-keep` and `-o`, so the panel's x/99 / x/28 choice has no console line.
- Options:
  - (a) Add `fillgen run -gds_layers x99|x28` and the matching hefesto-cli flag; the default comes from the recipe or shuttle profile.
  - (b) x/28 only through a project recipe file or a shuttle profile; the panel segment is read-only.
- Recommendation: (a).
- Implemented: the board's x/99 / x/28 segment issues `fillgen run -gds_layers x99|x28` (`docs/design/mockups/FillDensity.dc.html`); the command and the CLI flag land with COMMANDS (task 9.1, round 3).
- Resolution: approved 2026-12-02 with (a): `fillgen run -gds_layers x99|x28` and the matching `hefesto-cli --fill` flag are in "Fill and density commands" (spec scenario "x/28 from the command line"); implemented by COMMANDS (task 9.1, round 3).

### Q-TAPEOUT-100: Tiny Tapeout tile table of the built-in profiles
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 1 (GOLDEN, reading the pinned program tools for TAPEOUT-SHUTTLE-02..05).
- Finding: the proposal's "Sources" table and Q-TAPEOUT-21 list the tiles `1x1, 1x2, 2x2, 3x2, 4x2, 6x2, 8x2`, which is the comment of the ttsky-verilog-template `info.yaml` @ `a42e6662`. The program's own data at the pin is wider: tt-support-tools @ `9d13ff3e` `tech/sky130A/tile_sizes.yaml` has twelve entries (also `3x4`, `4x4`, `5x4`, `6x4`, `8x4`), and its project loader (`project.py` → `project_info.py`) validates `tiles` against that file, not the comment. Analog tiles have their own die area: `tech/sky130A/def/analog/tt_analog_1x2_3v3.def` has `DIEAREA ( 0 0 ) ( 145360 225760 )` while `tile_sizes.yaml` gives `1x2` as 161.00 × 225.76 µm.
- Options: (a) each Tiny Tapeout profile's tile table is the PDK's `tile_sizes.yaml` at the pinned commit; the die area of a digital tile is its `tt_block_*` DEF's DIEAREA and that of an analog tile the DIEAREA of the analog template the selection rule picks; the drift job (Q-TAPEOUT-21) watches `tile_sizes.yaml` | (b) only the seven sizes of the template comment | (c) the `tile_sizes.yaml` sizes for every tile, analog included
- Recommendation: (a). It is what the program's loader and precheck accept, and the analog die area is the one the precheck's boundary check compares against.
- Resolution: approved 2026-12-02 as recommended: (a). PROFILE takes the tile names from `tile_sizes.yaml` and every die area from the template DEF (task 3.5); TAPEOUT-SHUTTLE-02 captures the sky130A table and the 1x1 and 2x2 DIEAREAs.

### Q-TAPEOUT-101: Python of the program prechecks in the capture image
- Kind: platform
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 1 (GOLDEN, task 5.1).
- Finding: the capture image runs Debian trixie's CPython 3.13. tt-support-tools @ `9d13ff3e` pins its precheck to `numpy==1.26.4`, `gdstk==0.9.52` and `pyyaml==6.0.1` (`precheck/requirements.txt`), none of which has a CPython 3.13 wheel on PyPI (checked 2026-12-02), and `klayout>=0.30.8,<0.31.0`; cf-precheck @ `fd84d3a6` pins the `klayout` module to `0.29.12` (`pyproject.toml`), while the image's KLayout is 0.30.0. Round 1 needs neither (its captures use the standard library and PyYAML); the R2 precheck runs (TAPEOUT-SHUTTLE-06..12, task 8.6) need both.
- Options: (a) a pinned CPython 3.12 (a python-build-standalone release, URL and SHA-256 in `pins.toml`) in the program-tool stage, with one virtual environment per program holding exactly that program's pinned requirements (tt-support-tools `precheck/requirements.txt` with `klayout==0.30.8`, the lowest it allows; cf-precheck's dependencies with `klayout==0.29.12`); the Debian KLayout 0.30.0 stays for the other cases | (b) install the newest versions that have CPython 3.13 wheels, outside the programs' pins | (c) build numpy, gdstk and PyYAML from source on 3.13
- Recommendation: (a). The prechecks then run with the versions their programs pin, which is what a submitter's CI runs, and the image stays reproducible.
- Resolution: approved 2026-12-02 as recommended: (a). Implemented with the R2 precheck runs (task 8.6), in the program-tool stage of `tools/golden/container/Containerfile`.

### Q-TAPEOUT-102: Package path placeholders beyond `{top}`, `{pdk}` and `{slot}`
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 1 (PROFILE, task 3.5).
- Finding: the IHP Open-Silicon-MPW package (`IHP-GmbH/Open-Silicon-MPW` @ `18b9e30f`, `gen_structure.py`) needs the release version (`release/<version>/...`), the TRL document kind (`doc/TRL-<kind>.md`) and the netlist extension (`<top>.<ext>`). The requirement "Package layout templates" names only `{top}`, `{pdk}` and `{slot}`.
- Options: (a) allow the profile-defined placeholders `{version}`, `{trl_kind}` and `{netlist_ext}`, whose values come from the metadata (`doc/info.json` `release.version`, `design_type` mapped through the profile's `trl_templates`) and from the user's netlist file; amend the spec's placeholder list | (b) generate the IHP tree in code, outside the package templates
- Recommendation: (a). It keeps every program's layout as profile data, which is what the built-in `ihp-openmpw` profile already uses.
- Resolution: approved 2026-12-02 as recommended: (a). The built-in `ihp-openmpw` profile uses the three placeholders (round 1); R2 PACKAGE's `expand_paths` (task 6.1) accepts them and the spec's "Package layout templates" list gains them in the same round.

### Q-TAPEOUT-103: Behaviours of the `info.yaml` reader and Tiny Tapeout validation that tt-support-tools leaves open
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 1 (META, tasks 4.1-4.3). Same behaviour in both `magic-compat` modes (Magic has no such reader).
- Finding: six behaviours of the native YAML subset reader (Q-TAPEOUT-23) and of `tt::validate` have no program counterpart or differ from PyYAML / tt-support-tools @ `9d13ff3e`:
  - (a) a key repeated in one mapping: PyYAML keeps the last value;
  - (b) the six `ua[0..5]` pinout keys when `analog_pins > 0`: tt-support-tools treats `ua` keys as optional;
  - (c) a GDS stem that differs from `top_module`: `precheck.py` only asserts, with no message;
  - (d) the quoting of a new string key written by an edit;
  - (e) floats and YAML 1.1 sexagesimal values (`yaml_version: 6.0` is equal to 6 in Python);
  - (f) control characters other than tab, a UTF-8 byte-order mark, invalid UTF-8.
- Options: (1) as implemented: (a) refused with TAPEOUT-SHUTTLE-212, since a round-trip edit cannot tell which copy to change; (b) required, per the spec's "plus analog pin keys", and optional when `analog_pins = 0` as in tt-support-tools; (c) Hefesto's own message "The GDS file stem '<stem>' must equal top_module '<top>'" (TAPEOUT-SHUTTLE-235); (d) a new string key is written double-quoted, the template's style, and an edited value keeps its original style; (e) floats and sexagesimal values are not resolved, so `yaml_version: 6.0` is reported unsupported; (f) control characters other than tab refused, a byte-order mark accepted only at offset 0, invalid UTF-8 passed through | (2) copy PyYAML for (a), (e) and (f)
- Recommendation: (1). The profile files never use floats, and refusing duplicates keeps every edit unambiguous.
- Resolution: approved 2026-12-02 as recommended: (1), both modes, as landed in round 1 (`meta/yaml/scanner.cpp`, `meta/tinytapeout/info_yaml.cpp`; tests in `tests/unit/tapeout/shuttle/meta/`).

### Q-TAPEOUT-104: ChipFoundry check names, order and external items from the cf-precheck code
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-shuttle` round-1 review fix. Same in both `magic-compat` modes (profile data). Corrects the check list of Q-TAPEOUT-19's finding, which was read from cf-precheck's README.
- Finding: cf-precheck @ `fd84d3a6` names its checks by each class's `__ref__` in `src/cf_precheck/check_manager.py:47-65` (`ALL_CHECKS`), and its results use those names: `topcell_check`, `gpio_defines`, `pdnmulti`, `metalcheck`, `xor`, `magic_drc`, `klayout_feol`, `klayout_beol`, `klayout_offgrid`, `klayout_met_min_ca_density`, `klayout_pin_label_purposes_overlapping_drawing`, `klayout_zeroarea`, `spike_check`, `illegal_cellname_check`, `openram_sram_check`, `lvs`, `oeb`. Five differ from the README (`pdn`, `metal_check`, `klayout_metal_minimum_clear_area_density`, `klayout_zero_area`, and `oeb` before `lvs`). `build_sequence` skips a check by PDK and project type: `pdnmulti` runs on gf180mcuC/D digital projects only (never on sky130A), `metalcheck` on `mini` projects only, and `magic_drc` is `__optional__`. `oeb` runs `be_checks/run_oeb_check` (an extraction-based check); Q-TAPEOUT-19 named only `gpio_defines`, `pdn` and `openram_sram_check` as external, while the spec's repository-policy list also has OEB.
- Options: (a) the 17 `ALL_CHECKS` names in that order; `pdnmulti` kept with `pdk_variants` gf180mcuC/D so it never applies to the sky130A profile; `metalcheck` kept and noted as mini-only (the profile model has no project type yet); `gpio_defines`, `pdnmulti`, `openram_sram_check` and `oeb` `external`; the spec's ChipFoundry list and repository-policy list amended to these names | (b) keep the README names and map them to the code names when comparing | (c) drop the checks that never run on a sky130A user_project_wrapper (`pdnmulti`, `metalcheck`)
- Recommendation: (a). The names then equal the keys of cf-precheck's own results, which TAPEOUT-SHUTTLE-09 and -10 compare in round 2, and the list stays the program's whole sequence.
- Resolution: approved 2026-12-02 as recommended: (a). `assets/tapeout/shuttle/profiles/chipfoundry-caravel.json`; spec "Reproduced program prechecks" (list, repository-policy list, cf ref, scenario "ChipFoundry names from the program code"); test `tests/unit/tapeout/shuttle/profile/builtin_test.cpp`. A per-item project type (digital, analog, mini, openframe) is left to round 2 if the checklist needs it.

### Q-TAPEOUT-105: Tiny Tapeout tile with no template DEF
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-shuttle` round-1 review fix. Same in both `magic-compat` modes.
- Finding: tt-support-tools @ `9d13ff3e` `tech/ihp-sg13g2/tile_sizes.yaml` and `tech/ihp-sg13cmos5l/tile_sizes.yaml` list 17 tiles; `2x1`, `3x1`, `4x1`, `6x1` and `8x1` have no `tt_block_<tiles>_pgvdd.def` under `tech/<pdk>/def/` at that commit. The program's loader accepts those `tiles` values (it validates against `tile_sizes.yaml`); its precheck would then fail to open the template DEF. Q-TAPEOUT-100 (a) takes die areas from the template DEFs, which these tiles lack.
- Options: (a) list all 17 tiles in the IHP profiles, the five without a DEF with their `tile_sizes.yaml` size and no `template_def`; `info.yaml` validation accepts them; the pin-template selection reports TAPEOUT-SHUTTLE-115 naming the missing file, so export stops before writing; the weekly drift job (Q-TAPEOUT-21) reports when the DEFs appear | (b) leave the five tiles out (the profile then refuses a value the program accepts) | (c) derive a template for them
- Recommendation: (a). Validation matches the program, and no package is produced for a tile the program itself cannot harden.
- Resolution: approved 2026-12-02 as recommended: (a). `assets/tapeout/shuttle/profiles/tinytapeout-ihp-*.json`; spec scenarios "IHP Tiny Tapeout tile table" and "Tile with no template DEF"; tests in `builtin_test.cpp` (tile tables of all four PDKs against `tile_sizes.yaml`) and `tt_template_test.cpp`.

### Q-TAPEOUT-106: Two profiles with the same id in one source
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-shuttle` round-1 review fix. Same in both `magic-compat` modes.
- Finding: Q-TAPEOUT-22 and design D4 say the highest version of an id wins between sources; round 1 refused the second file of one project folder as a duplicate, so `a.json` at version 1 hid `b.json` at version 2.
- Options: (a) inside one source too, the higher version is used and the other file is ignored with a TAPEOUT-SHUTTLE-117 warning naming both files; on equal versions the file first in file-name order is kept | (b) refuse both files | (c) keep the first file (round 1)
- Recommendation: (a). It is the Q-TAPEOUT-22 rule applied without exception, and the warning tells the user which file is dead.
- Resolution: approved 2026-12-02 as recommended: (a). `profile/sources/source.cpp`; code TAPEOUT-SHUTTLE-117; spec scenario "Two project profiles with the same id"; test `sources_test.cpp`.

### Q-TAPEOUT-107: wafer.space default top and alternative layout formats
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-shuttle` round-1 review fix. Same in both `magic-compat` modes.
- Finding: the spec gives wafer.space's top as "`chip_top` by default, equal to the file stem unless overridden" and its layout file as `<top>.gds`, `.gds.gz` or `.oas` (Tiny Tapeout also allows `.oas`); the profile format had no default for a pattern rule and no way to list alternative layout formats.
- Options: (a) add an optional `default` member to `top` (the wafer.space profile sets `chip_top`; a literal rule's default must be one of its names) now; leave the layout-format choice to round 2 PACKAGE, where the export's format option picks one of `gds`, `gds.gz` or `oas` for the profile's layout entry | (b) a literal `chip_top` rule (forbids the override the spec allows) | (c) list three optional layout entries now (then none is required)
- Recommendation: (a). The default is data the wizard and CLI need; the format choice belongs to the export options and needs no profile change if the layout entry's generator is chosen at export time.
- Resolution: approved 2026-12-02 as recommended: (a). `TopRule::default_name` (additive model field), reader and validator; `assets/tapeout/shuttle/profiles/waferspace-gf180mcu.json`; spec "Program profile format" and scenario "wafer.space default top"; tests in `reader_test.cpp`, `validate_test.cpp`, `builtin_test.cpp`. Layout formats: R2 PACKAGE (task 6.1).

### Q-TAPEOUT-108: Reader and writer edge cases found by the round-1 review
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the `m13-tapeout-shuttle` round-1 review fix. Same in both `magic-compat` modes (Magic has no such reader); crafted-input limits under the standing rule for resource limits.
- Finding: six cases no row covered:
  - (a) a double-quoted `info.yaml` escape (`\0`, `\x01`, `\n`, `\e`, ...) decoded a control character that Q-TAPEOUT-103 (f) refuses raw, so `top_module: "tt_um_a\0b"` parsed;
  - (b) a key added to a CRLF `info.yaml` was preceded by a bare LF, leaving mixed line ends;
  - (c) the JSON profile reader kept the last of two equal keys (`{"version": 1, "version": 9}` loaded as 9), unlike the `info.yaml` reader;
  - (d) for a Wokwi project with a `top_module` key, the GDS stem was compared with `tt_um_wokwi_<id>`, while `precheck.py:450-452` uses `top_module` when present;
  - (e) `Document::set` could write a value with a control character that the reader then refuses;
  - (f) the project profile folder listing collected every `*.json` entry before applying the 64-file limit.
- Options: (1) (a) refused with TAPEOUT-SHUTTLE-210 like a raw control character (tab still allowed); (b) the added line takes the line end of the line it follows (at the end of an unterminated file, the file's first line end); (c) refused with TAPEOUT-SHUTTLE-110 naming the key; (d) the stem is compared with `top_module` when the key is present, else `tt_um_wokwi_<wokwi_id>`; (e) refused with TAPEOUT-SHUTTLE-220; (f) the listing stops after 4096 `*.json` entries, reported as "more than 4096 files" | (2) copy PyYAML / nlohmann for (a) and (c) (accept the escape; keep the last key)
- Recommendation: (1). A control character never reaches a file name or Verilog, a CRLF file stays CRLF, both readers refuse ambiguous duplicates, and the GDS check matches the program.
- Resolution: approved 2026-12-02 as recommended: (1). `meta/yaml/scanner.cpp`, `meta/yaml/document.cpp`, `profile/limit_parser.cpp`, `meta/tinytapeout/info_yaml.cpp`, `profile/sources/project.cpp`; spec scenarios "Escaped control character", "Key added to a CRLF file", "Wokwi project with a top_module key", "Repeated key in a profile"; one regression test each in `tests/unit/tapeout/shuttle/`.

### Q-TAPEOUT-120: Nesting depth of fill recipe and rule-set files
- Kind: hardening
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: new crafted-input resource limits in both modes are approved with the recommended value). Raised by `m13-tapeout-fill` round 1 (RECIPE). Numbered Q-TAPEOUT-70 on the branch until seal ring's rows 70..74 reached main first.
- Question: Q-TAPEOUT-46 caps a recipe or rule-set file at 1 MiB, but a 1 MiB file of nested brackets is a deep tree that the JSON parser and its destructor walk; no cap bounds the depth.
- Options:
  - (a) Reject a file nested deeper than 64 levels before parsing, with `TAPEOUT-FILLGEN-003` naming the limit and the depth, in both magic-compat modes (the schema needs 5 levels).
  - (b) No depth cap.
- Recommendation: (a).
- Resolution: approved 2026-12-02 with (a): `Limits::max_json_depth = 64`, checked on the raw text (strings skipped) before parsing; tests in `tests/unit/tapeout/fill/recipe_parse_test.cpp`.

### Q-TAPEOUT-121: Count limits inside a data file: stop or reject
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-fill` round 1 (RECIPE). Numbered Q-TAPEOUT-71 on the branch until seal ring's rows 70..74 reached main first.
- Question: "Fill and density input limits" lists the file size and the recipe, rule and layer counts per file among the limits at which the operation stops with `TAPEOUT-FILLGEN-003`/`TAPEOUT-DENSITY-007`, but also says a value out of range inside a file rejects that file (`-002`) and lookup goes on. Which applies to a project file over 1 MiB or with 300 recipes?
- Options:
  - (a) Size, depth and count limits stop the lookup with `-003` (recipes, layers, size, depth) or `-007` (rules); values out of range (sizes, halo, densities, GDS numbers) reject the file with `-002` and lookup goes on with the next file.
  - (b) Every problem in a file, limits included, rejects that file with `-002` and lookup goes on.
- Recommendation: (a). It follows the limits table literally and a file that large is almost certainly not a recipe file; (b) would silently fall back to the bundled data.
- Implemented: (a) (`src/core/src/tapeout/fill/recipe/parse.cpp`, `catalog.cpp`).
- Resolution: approved 2026-12-02 with (a): "Fill and density input limits" states that size, depth and count limits stop the lookup and out-of-range values reject the file (`recipe/parse.cpp`, `recipe/catalog.cpp`; tests in `recipe_lookup_test.cpp` and `recipe_parse_test.cpp`).

### Q-TAPEOUT-122: gf180mcu density boundary layer
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-fill` round 1 (RECIPE). Numbered Q-TAPEOUT-72 on the branch until seal ring's rows 70..74 reached main first.
- Question: "Density boundary selection" names gf180mcu `PR_bndry` (0/0 in `gf180mcu-cifout.tech` style gdsii), but the Caravel precheck `comp.density` rule (mpw_precheck 0941bdc1 `gf180mcu_density.lydrc:31`) measures over 235/4.
- Options:
  - (a) Boundary list `PR_bndry` 0/0, then 235/4; the report states which was used.
  - (b) 235/4 only (precheck).
  - (c) `PR_bndry` only (spec).
- Recommendation: (a). It keeps the spec's order and still finds the boundary Caravel layouts carry.
- Implemented: (a) (`assets/tapeout/fill/gf180mcu.json`, rule set `gf180mcu-precheck`).
- Resolution: approved 2026-12-02 with (a): "Density boundary selection" lists gf180mcu `PR_bndry` 0/0, then 235/4 (spec scenario "gf180mcu Caravel boundary"); the boundary list is in `assets/tapeout/fill/gf180mcu.json`; the selection code lands with RULES (task 6.5, round 2).

### Q-TAPEOUT-123: Provisional window of gf180mcu-native fill
- Kind: ambiguity
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-fill` round 1 (RECIPE). Numbered Q-TAPEOUT-73 on the branch until seal ring's rows 70..74 reached main first.
- Question: Q-TAPEOUT-7 makes `gf180mcu-native` the default with a provisional target of 0.50 until TAPEOUT-FILL-DEN-10 captures the gf180mcu density deck, but gives no window size for the native fill before then.
- Options:
  - (a) A 100 µm window with a 100 µm step, flagged provisional with the target, replaced by the deck's windows in tasks.md 4.5.
  - (b) One window over the whole chip (global target only).
- Recommendation: (a). Local uniformity is what fill is for; 100 µm keeps window counts small on any gf180mcu die.
- Implemented: (a) (`assets/tapeout/fill/gf180mcu.json`).
- Resolution: approved 2026-12-02 with (a): the spec's recipe table gives the provisional 0.50 target over 100 µm windows with a 100 µm step (`assets/tapeout/fill/gf180mcu.json`), replaced by the deck's global rules in task 4.5 (Q-TAPEOUT-77).

### Q-TAPEOUT-124: Zero-tile extent in the sky130 stepped check
- Kind: magic-difference
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-fill` round 1 (COVERAGE). Numbered Q-TAPEOUT-74 on the branch until seal ring's rows 70..74 reached main first.
- Question: With a zero-width or zero-height `FIXED_BBOX`, `xtiles` or `ytiles` is 0 and `check_density.py` (open_pdks c6df28c1) prints `Failed to read XTILES or YTILES from output.` and exits 1. What does Hefesto report?
- Options:
  - (a) Replicate that text when magic-compat is ON; too-small failure when OFF.
  - (b) Report the too-small failure `TAPEOUT-DENSITY-001` in both modes.
- Recommendation: (b). The message is an artifact of the script parsing Magic's console output, not density behaviour, and a bounding box can never be 0 × 0.
- Implemented: (b) (`src/core/src/tapeout/fill/density/stepped.cpp`).
- Resolution: approved 2026-12-02 with (b): `TAPEOUT-DENSITY-001` in both modes (`density/stepped.cpp`); spec scenario "Zero-height extent"; the regression test "Zero-height extent" in `tests/unit/tapeout/fill/density/stepped_test.cpp` covers both modes.

## Operations, onboarding and packaging (change `m13-operations`)

Rows Q-TAPEOUT-125 to -155 were raised on 2026-12-06 by the plan `openspec/changes/m13-operations` for capabilities `hefesto-product-operations`, `hefesto-onboarding-and-help` and the M13 packaging deliverable (`hefesto-build-and-distribution`, "Packaging per platform"). Neither spec cited an open question before the plan; these rows record every behaviour the specs left undecided. Decision table: `docs/decisions/m13-operations-decision-table.md`.

### Q-TAPEOUT-125: Code area and ownership of operations and onboarding
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Where do crash reporting, telemetry, updates, system checks, the new-project wizard, templates, tutorials and structured command help live, given that tapeout, plugins, MCP, digital flow and M9 run in parallel?
- Options:
  - (a) One new core area `ops` (`src/core/{include/hefesto,src}/ops/`) with subdirectories `consent`, `crash`, `telemetry`, `update`, `sysreq`, `net`, `project`, `templates`, `tutorial`, `help`; codes `OPS-<SUB>-NNN` in `docs/diagnostics/codes/ops.md`; platform code (signal handler, system probes) in a new `src/platform_ops/`; desktop screens in `src/shell/desktop/src/ops_*.cpp` and `onboarding_*.cpp`; packaging in `packaging/` and `.github/workflows/package.yml`; tests in `tests/unit/ops/`.
  - (b) Spread the code over `app/`, `pdk/`, `ui/` and `cmd/`.
- Recommendation: (a). It gives the change one area no parallel effort touches; shared files get append-only edits.
- Resolution: approved 2026-12-06 with (a): area `ops`, codes `OPS-<SUB>-NNN`, `src/platform_ops/`, the `ops_*`/`onboarding_*` desktop files, `packaging/`, `package.yml`, `tests/unit/ops/` (design D3 of `m13-operations`).

### Q-TAPEOUT-126: Consent and update settings
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: The specs require opt-in reporting and disableable update checks but name no setting, default, layer or sync rule.
- Options:
  - (a) Keys `privacy.crash-reports` = `ask` (default) | `always` | `never`; `privacy.telemetry` = `off` (default) | `on`; `updates.check` = `on` (default) | `off`; `updates.channel` = `stable` (default) | `beta`. They are read from the user layer only; the site (administrator) layer may force `never`/`off` but can never turn sending on; a project file never sets them; preference sync never carries them.
  - (b) Project settings.
  - (c) One switch for everything.
- Recommendation: (a). Consent is personal and per machine; an administrator may restrict but not enable.
- Resolution: approved 2026-12-06 with (a): spec `hefesto-product-operations`, requirement "Operations settings and consent".

### Q-TAPEOUT-127: First-launch privacy and updates sheet
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: When does the user first see the data categories and choices?
- Options:
  - (a) At the first desktop launch, a non-blocking "Privacy and updates" sheet shows the three choices with their defaults (crash reports: ask; telemetry: off; update checks: on) and the data categories of each; closing it keeps the defaults. No network request of any kind is made before the sheet is answered or closed. The CLI never shows it and never sends anything unless the settings say so.
  - (b) No sheet; Settings only.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Operations settings and consent", scenario "No request before the first-launch sheet".

### Q-TAPEOUT-128: Crash report content and format
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: The spec lists what a report contains and must not contain, but not its format or how stack frames are named.
- Options:
  - (a) A JSON document `hefesto-crash/1`: random report id (UUID v4), UTC time, app version, commit, build type, OS name and version, CPU architecture, GPU device and driver version, process (`hefesto`, `hefesto-cli`, `hefesto-simd`), signal or exception kind, uptime, peak memory, the faulting thread's frames as `{module basename, offset, symbol}` where the symbol is filled only for Hefesto's own binaries, and the last 32 diagnostic codes as `{code, severity}` only, never their messages or arguments. No paths (module basenames only), environment, arguments, command lines, file or cell names.
  - (b) Platform minidumps (for example Crashpad). They carry memory regions, which can hold layout data.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Crash report storage and preview"; the field list is the schema `assets/ops/schemas/crash-report-1.json`.

### Q-TAPEOUT-129: Crash capture mechanism and covered processes
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: How are crashes caught on Linux and macOS without a new heavy dependency, and in which processes?
- Options:
  - (a) An in-process, async-signal-safe handler in `src/platform_ops/`: `sigaction` for SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT and SIGTRAP on an alternate signal stack, plus a `std::terminate` hook; it writes a fixed-size raw record (signal, `backtrace()` addresses, module load addresses, the diagnostic-code ring buffer) to a file opened at startup, then restores the previous handler and re-raises, so the OS crash reporter and the cell crash backup still run. The JSON report is built from the raw record at the next launch (symbols through `dladdr`). Installed in `hefesto`, `hefesto-cli` and `hefesto-simd`; a worker crash that the desktop already contains is reported as a `hefesto-simd` report.
  - (b) Crashpad as an out-of-process handler (new dependency, minidumps).
  - (c) Only the operating system's crash reporter.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a) (design D6 of `m13-operations`).

### Q-TAPEOUT-130: Crash report storage and retention
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Where are reports kept and for how long?
- Options:
  - (a) In the app state folder of decision D-8 (`~/Library/Application Support/Hefesto/CrashReports/` on macOS, `$XDG_STATE_HOME/hefesto/CrashReports/` on Linux): `pending/<id>.raw` and `pending/<id>.json`; at most 20 pending reports (the oldest are deleted first), each at most 256 KiB; a sent report is deleted and only its id is kept in `sent.log` for 90 days; Settings > Privacy has "Delete all crash reports".
  - (b) Keep every report until the user deletes it.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Crash report storage and preview".

### Q-TAPEOUT-131: Next-launch prompt and the CLI
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: What does "offer to show the pending report and to send it once" look like, and what does the headless CLI do?
- Options:
  - (a) With `privacy.crash-reports = ask`, the next desktop launch shows "Hefesto quit unexpectedly" with Show Report (the exact bytes that would be sent), Send Once, Always Send and Don't Send. With `always` it sends in the background and lists the report in Settings; with `never` it keeps the report locally only. The CLI never prompts; it offers `hefesto-cli --crash-reports list|show <id>|send <id>|delete <id|all>` and the `crashreport` command with the same subcommands.
  - (b) Prompt in the CLI too.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Crash report storage and preview".

### Q-TAPEOUT-132: Enforcing "no design data"
- Kind: hardening
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: How is the exclusion of design data guaranteed rather than hoped for?
- Options:
  - (a) Allow-list by construction: report and telemetry builders take only typed fields; the only free strings are OS and GPU strings, Hefesto's own symbol names and module basenames, and registered command and dialog ids. A test opens a design with cell `secret_adc`, net `secret_net` and a project path containing `secret_dir`, crashes a child process on purpose, and asserts that neither the raw record, nor the JSON, nor the telemetry queue contains any of those strings or the user name.
  - (b) Scrub free text with patterns.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): the scenario "No design data in crash reports" is the test `tests/unit/ops/crash/no_design_data_test.cpp`.

### Q-TAPEOUT-133: Telemetry records and queue
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: What is a telemetry record, how are commands named, and is there an identifier?
- Options:
  - (a) One aggregate record per UTC day: random record id (for de-duplication only), day, app version, OS family, counts per registered built-in command name (user procedures, macros and aliases are counted as `user-defined`), counts per dialog id, and bucketed histograms of the `hefesto-performance` metric ids. No install id, no per-event timestamps. The queue keeps at most 64 records and 1 MiB; it is sent at most once a day when telemetry is on.
  - (b) A per-event stream with an install id.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Telemetry record format and queue".

### Q-TAPEOUT-134: Viewing, disabling and deleting telemetry
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: What does "View pending data" show, and what happens to the queue on disable?
- Options:
  - (a) "Telemetry → View pending data" shows the queued records as indented JSON, byte for byte what would be sent (also `hefesto-cli --telemetry show`). Disabling stops collection at once and asks "Delete queued data?" with Delete selected; "Delete queued data" is also a separate button.
  - (b) Disable keeps the queue silently.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Telemetry record format and queue".

### Q-TAPEOUT-135: Endpoints, upload transport and no data leaving tests or CI
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Which servers receive reports, telemetry and update checks, and how is it guaranteed that tests and CI send nothing?
- Options:
  - (a) Endpoints are settings (`ops.crash-endpoint`, `ops.telemetry-endpoint`, `updates.feed-url`; https only) whose compiled defaults come from CMake cache variables `HEFESTO_OPS_CRASH_URL`, `HEFESTO_OPS_TELEMETRY_URL` and `HEFESTO_UPDATE_FEED_URL`. They are empty in source builds and in every CI build; only the release job sets them, from repository variables the user provides. An empty endpoint means nothing is sent even with consent. Uploads use the platform HTTPS client (`src/platform_net`, an append-only POST addition: URLSession on macOS, libcurl on Linux). Tests use a local fake server (`tools/ops/fake_ops_server.py` on 127.0.0.1) and an ops transport that refuses any non-loopback host when built with `HEFESTO_OPS_TEST=ON`; a test proves that a non-loopback URL is refused.
  - (b) Endpoints hard-coded in the source.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Operations endpoints and offline operation".

### Q-TAPEOUT-136: Update manifest and signature format
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: What does the app download to learn about an update, and what exactly is signed?
- Options:
  - (a) One JSON manifest per channel, `<feed>/channels/<stable|beta>.json` (format `hefesto-update/1`: `channel`, `version` (SemVer 2.0; beta builds `-beta.N`), `published` (UTC, RFC 3339), `minimum_os` per platform, `artifacts[]` of `{platform, arch, kind (macos-zip | appimage | deb), url (https), size, sha256}`, `notes_url`, `key_id`), and a detached `<channel>.json.sig`: one line holding the `key_id`, a space and the base64 Ed25519 signature of the exact manifest bytes. The signature is checked before the manifest is parsed; an artifact is accepted only if its size and SHA-256 equal the signed values.
  - (b) minisign files.
  - (c) The Update Framework (TUF).
- Recommendation: (a). It reuses the Ed25519 and SHA-256 services of D-13; TUF is more than 1.0 needs.
- Resolution: approved 2026-12-06 with (a): spec requirement "Update manifest and verification".

### Q-TAPEOUT-137: Release keys, the test key and rotation
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Where do the public keys come from, how do tests sign, and how is a key replaced?
- Options:
  - (a) Up to four public release keys with ids are embedded at configure time from `assets/ops/release-keys.json`; the private release key is never in the repository (the user holds it as a release secret). A test key pair in `tests/data/ops/keys/` (marked TEST ONLY) is accepted only by builds configured with `HEFESTO_OPS_TEST_KEYS=ON`, which the packaging jobs never set. A new key ships inside an app update signed with the current key before any manifest uses it.
  - (b) Keys fetched online.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Update manifest and verification".

### Q-TAPEOUT-138: Update policy: downgrade, freshness and downloads
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Which manifests are accepted, how often is the feed checked, and may the app download before the user confirms?
- Options:
  - (a) Check at most once per 24 hours and on demand (Help > Check for Updates…). Refuse a manifest whose `version` is not newer than the installed one, or whose `published` is older than the last accepted manifest of that channel (rollback and freeze protection). Nothing is downloaded until the user chooses "Download and Install"; installation then asks once more ("Restart to Install"). Switching from beta to stable offers the newest stable build only when it is newer than the installed beta.
  - (b) Download in the background, install on confirmation.
- Recommendation: (a). No silent download or install.
- Resolution: approved 2026-12-06 with (a): spec requirement "Update manifest and verification".

### Q-TAPEOUT-139: Install mechanism per package
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: How does each package apply an update?
- Options:
  - (a) macOS: download the notarized `.zip`, verify Ed25519 and SHA-256, unpack into a staging folder on the same volume, check the code signature against Hefesto's Developer ID team (`SecStaticCodeCheckValidity` with a designated requirement), and swap the bundle at quit through the helper `Contents/Helpers/hefesto-updater`, then relaunch. AppImage: the AppImage carries zsync update information for external AppImage updaters; the app itself downloads the full new AppImage next to the running one, verifies it, and renames it over the old one on confirmation. `.deb`: the app only notifies and names the package manager.
  - (b) Notify only, on every platform.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a) (design D9 of `m13-operations`).

### Q-TAPEOUT-140: Linux build environment and AppImage
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: The Linux packages must run on glibc 2.31; the CI runners have glibc 2.35 and newer.
- Options:
  - (a) Build the packages in an AlmaLinux 8 container pinned by digest (glibc 2.28) with `gcc-toolset-13`, on `ubuntu-24.04` (x86_64) and `ubuntu-24.04-arm` (aarch64), as Magic's own EL8 AppImage recipe does. The AppImage is made with linuxdeploy and appimagetool at pinned releases; the Vulkan loader, the GPU drivers, X11, Wayland and glibc come from the host and are not bundled. A smoke test runs `hefesto-cli --version` and a headless DRC from the AppImage in `debian:11`, `ubuntu:20.04`, `ubuntu:22.04`, `ubuntu:24.04` and `fedora:40` containers.
  - (b) Build on the runners' Ubuntu 22.04 (glibc 2.35), which misses the requirement.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec `hefesto-build-and-distribution`, requirement "Release packaging pipeline".

### Q-TAPEOUT-141: Native Linux package format
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Which native package satisfies "at least one native package format"?
- Options:
  - (a) A `.deb` made from the same EL8 build tree: files under `/usr/lib/hefesto/`, `hefesto` and `hefesto-cli` links in `/usr/bin`, a `.desktop` file and icons; `Depends` lists only libraries the host must provide (Vulkan loader, X11, xkbcommon, Wayland client), checked by installing it with `apt-get install ./…deb` in `debian:11`, `ubuntu:20.04`, `ubuntu:22.04` and `ubuntu:24.04` and running the smoke test; lintian runs and is informative.
  - (b) `.deb` and `.rpm`.
- Recommendation: (a) for Desktop 1.0; an `.rpm` can follow from the same tree.
- Resolution: approved 2026-12-06 with (a): requirement "Release packaging pipeline".

### Q-TAPEOUT-142: TLS library in the Linux packages
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: The pinned libcurl links OpenSSL 3, but Debian 11 and Ubuntu 20.04 (glibc 2.31) ship OpenSSL 1.1.
- Options:
  - (a) Link OpenSSL 3.0 LTS statically, pinned, in the packaging build only (Apache-2.0; listed in `THIRD_PARTY_NOTICES.md`); certificates come from the host trust store, found by probing the distribution CA paths at run time; no CA bundle is shipped.
  - (b) Depend on the host's `libssl3`, which excludes the glibc 2.31 distributions.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): requirement "Release packaging pipeline".

### Q-TAPEOUT-143: macOS bundle layout and MoltenVK
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: How are MoltenVK and the Vulkan loader bundled, and where do the helper executables go?
- Options:
  - (a) `Hefesto.app/Contents/MacOS/{hefesto,hefesto-cli,hefesto-simd}`; `Contents/Frameworks/` holds `libMoltenVK.dylib` from the pinned KhronosGroup MoltenVK release (Apache-2.0, SHA-256 pinned), `libvulkan.1.dylib` built from pinned Vulkan-Loader sources (Apache-2.0), and the ngspice library and adapter of Q-SIM-20; `Contents/Resources/vulkan/icd.d/MoltenVK_icd.json` with a relative `library_path`; the bundled technologies, display styles and fonts in `Contents/Resources/`. `LSMinimumSystemVersion` 14.0, arm64 only. "Install Command-Line Tool…" links `hefesto-cli` into `/usr/local/bin` on request.
  - (b) Copy Homebrew's dylibs (unpinned, absolute install names).
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): requirement "Release packaging pipeline".

### Q-TAPEOUT-144: Code signing and notarization without the user's secrets
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: The Apple Developer account belongs to the user. What do the packaging jobs do with and without it?
- Options:
  - (a) Signing steps run only when every secret exists (`MACOS_CERT_P12`, `MACOS_CERT_PASSWORD`, `NOTARY_KEY_ID`, `NOTARY_ISSUER_ID`, `NOTARY_KEY_P8`): Developer ID Application, hardened runtime, secure timestamp, per-executable entitlements (`hefesto-simd` keeps its existing `src/simd/hefesto-simd.entitlements` of Q-SIM-20; `hefesto` and `hefesto-cli` take `packaging/macos/entitlements/*.plist`, with nothing beyond the hardened runtime until Q-PLUGIN-3 is resolved), `xcrun notarytool submit --wait`, `xcrun stapler staple`, then `spctl -a -vv` and `stapler validate`. Without the secrets the job produces an artifact named `…-unsigned` (only the linker's ad-hoc signature, never presented as signed), writes a notice, and passes. The same rule applies to the update-manifest signing key (`HEFESTO_UPDATE_SIGNING_KEY`).
  - (b) Fail the job without the secrets.
- Recommendation: (a). Nothing is ever faked.
- Resolution: approved 2026-12-06 with (a): requirement "Release packaging pipeline".

### Q-TAPEOUT-145: When packages are built and published
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: When does `package.yml` run, and who publishes a release?
- Options:
  - (a) It runs on pull requests that touch `packaging/` or `package.yml` (unsigned artifacts, kept 7 days), on manual dispatch and on `v*` tags. Publishing a GitHub Release and the channel manifests is a separate manual `publish` job behind a GitHub environment `release` whose required reviewer is the user; nothing is published automatically.
  - (b) Publish on every tag.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): requirement "Release packaging pipeline".

### Q-TAPEOUT-146: System requirement checks
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: How are the published requirements checked, and how is the published table kept equal to what the app checks?
- Options:
  - (a) One data table, `assets/ops/system-requirements.json`, read by the core check `ops::check_system(const SystemProbe&)` and rendered into `docs/user/system-requirements.md` by a script whose `--check` mode runs in CI. Probes: OS version, architecture, glibc version, physical memory, a Vulkan 1.2 device (checked by the desktop before the main window is created). Below a minimum: the desktop shows one message naming each missing item, with Quit and Open Documentation, and does not crash; the CLI prints a warning and keeps working (`hefesto-cli --check-system` prints the full report). Below a recommendation: one dismissible notice. The installers use their native checks (`LSMinimumSystemVersion`, arm64-only binaries, `.deb` dependencies, an AppImage `AppRun` glibc check).
  - (b) Separate checks in each front end.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Minimum system requirements" (unchanged) and design D10 of `m13-operations`.

### Q-TAPEOUT-147: New-project wizard flow and command
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: The spec lists what the wizard sets but not its steps, name rules, atomicity, or a scriptable equivalent.
- Options:
  - (a) Steps Template, PDK (installed versions from the PDK manager, with Install for a missing one), Location (name `[A-Za-z][A-Za-z0-9_]{0,63}`, also the top cell name; the folder must be absent or empty), Settings (units, `magic-compat` ON by default, agent provider `none` by default), Review (the files to be written and the equivalent command). The project is written into a temporary sibling folder and renamed into place. The same is available as `project new -template <id> -pdk <name>[@<version>] [-units <u>] [-magic-compat on|off] <folder>` and `hefesto-cli --new-project <folder> --template <id> --pdk <name>[@<version>]`.
  - (b) Desktop only.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec `hefesto-onboarding-and-help`, requirement "New-project command and atomic creation".

### Q-TAPEOUT-148: Template format and input limits
- Kind: hardening
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02 for crafted-input resource limits in both modes: approved with the recommended values)
- Question: What is a template on disk, and what limits apply to user templates?
- Options:
  - (a) A folder with `template.json` (format `hefesto-template/1`: `id`, `title`, `description`, `kind` (`empty-layout` | `analog-block` | `std-cell` | `shuttle`), `pdk` family and variants, `files[]` of `{source, dest, substitute}`, `top_cell`, settings defaults, `shuttle_program` for shuttle templates). Built-in templates in `assets/templates/<pdk>/<id>/`, user templates in `<user config>/templates/<id>/`. Placeholders `{name}`, `{pdk}` and `{pdk_version}` only, in destination names and in files marked `substitute`. Templates are data: nothing in them runs. Limits, both modes: `template.json` 64 KiB and depth 16, 256 files, 16 MiB in total, 255-byte path segments, 1 024-byte paths, no absolute path, `..`, empty segment or symbolic link; a template over a limit is refused with an `OPS-TEMPLATE` code naming it.
  - (b) Templates as Tcl scripts.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): requirement "Template format and limits".

### Q-TAPEOUT-149: Built-in template set
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Which PDK variants and programs do the four template kinds cover, and what is in each?
- Options:
  - (a) sky130A, gf180mcuD and ihp-sg13g2. Empty layout: an empty top cell. Analog block: a top schematic and symbol using the PDK's xschem symbols, an empty top layout cell with the matching ports, and a testbench schematic with the PDK's corner model include and an `.op`/`.tran` control block. Standard-cell style cell: a cell with the row height, power rails, well and tap layout of the PDK's own standard-cell library (`sky130_fd_sc_hd`, `gf180mcu_fd_sc_mcu7t5v0`, `sg13g2_stdcell`). Shuttle submission: one template per built-in shuttle profile of that PDK (the Tiny Tapeout profiles for all three; ChipFoundry Caravel for sky130A; wafer.space for gf180mcuD; Open-Silicon-MPW for ihp-sg13g2), with the files the profile's package list requires, read from `tapeout/shuttle/profile` without changing it.
  - (b) sky130A only for 1.0.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): requirement "Templates and example designs" (unchanged) and design D12 of `m13-operations`.

### Q-TAPEOUT-150: Example designs and the oracle that keeps them clean
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Which examples ship, and which DRC and LVS decide that they are "clean"?
- Options:
  - (a) An inverter, a current mirror and a five-transistor OTA for each of the three PDKs (nine designs, each with schematic, layout and testbench) in `assets/examples/<pdk>/<design>/`. Gating oracles, captured only in CI by `golden-capture.yml`: Magic 8.3.694 DRC with the PDK's full style reports 0 errors and netgen with the PDK's setup file reports a unique match; for gf180mcuD and ihp-sg13g2 the PDK's KLayout DRC deck also reports 0 (P-18). Hefesto's own DRC and LVS must agree in `ci.yml`. They are re-run whenever a PDK pin changes.
  - (b) Hefesto's own DRC and LVS only.
- Recommendation: (a). The examples are checked by the tools the fabs use, not only by Hefesto.
- Resolution: approved 2026-12-06 with (a): design D13 of `m13-operations` (golden cases OPS-EX-*).

### Q-TAPEOUT-151: Tutorial format, checking and technology
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: How are tutorials written and checked, and which technology do they use?
- Options:
  - (a) Data files `assets/tutorials/<id>/tutorial.json` (format `hefesto-tutorial/1`): each step has text, an optional command hint and one check from a fixed set (`paint_rect` with layer, size and tolerance, `cell_exists`, `selection_count`, `box_equals`, `drc_count`, `lvs_result`, `command_ran`, `file_exists`). Checks run on the editor state after each command, so mouse, keyboard, touch and typed commands are treated alike; a failed check gives a generated explanation ("Your rectangle is 2 × 3 µm; this step asks for 2 × 2 µm") and the step does not advance. The Magic-derived series (basics, selection and cells, hierarchy, DRC, extraction, routing) runs on the bundled `scmos` technology with cells adapted from Magic's `doc/tutcells` (Magic's licence permits it; notice in `THIRD_PARTY_NOTICES.md`); the new subjects (schematics and simulation, LVS, 3D, tapeout, AI agent) run on sky130A. Text is kept by string id for localisation. Limits, both modes: 256 KiB per file, depth 16, 200 steps.
  - (b) Tutorials as Tcl scripts.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): requirement "Tutorial format".

### Q-TAPEOUT-152: Structured command help and `help` in both modes
- Kind: magic-difference
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Magic's `help [pattern]` prints synopsis lines and is covered by golden cases; the spec asks `help <command>` for structured help generated from the dispatcher's metadata.
- Options:
  - (a) `cmd::CommandSpec` gains an optional `CommandHelp` (synopsis forms, options with values and defaults, examples, related commands), filled from tables in `ops/help/` keyed by command name and attached when a command is registered; the dispatcher's usage errors and the command bar's completion hints read it. With `magic-compat` ON, `help [pattern]` prints Magic's output unchanged; `help -full <command>` prints the structured help in both modes; with `magic-compat` OFF, `help <exact command name>` prints the structured help. `hefesto-cli --help <command>` and the Help browser print the same text. A coverage test fails when a registered command has no entry, an entry names no registered command, or an example fails to run in a scratch session.
  - (b) A separate documentation set.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): requirement "Command help in magic-compat mode".

### Q-TAPEOUT-153: Operations input limits
- Kind: hardening
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02 for crafted-input resource limits in both modes: approved with the recommended values)
- Question: Which limits apply to every file and network response the operations code reads?
- Options:
  - (a) Both modes: crash raw record exactly its fixed size (other sizes discarded); crash JSON 256 KiB; telemetry queue 1 MiB and 64 records; update manifest 64 KiB, JSON depth 8, 32 artifacts; signature file 512 bytes; artifact downloads at most the signed `size` (a longer body is aborted); system-requirements table 64 KiB; endpoint URLs 2 048 bytes, https (loopback http only in test builds); `sent.log` 1 MiB. Templates and tutorials as in Q-TAPEOUT-148 and -151. Each limit has a unit test and a diagnostic naming it.
  - (b) No limits.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a): spec requirement "Operations input limits".

### Q-TAPEOUT-154: Ed25519 and SHA-256 service shared with plugins
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Update verification needs Ed25519 (CryptoKit on macOS, libsodium on Linux; D-13), and the plugin change needs the same service. No implementation exists yet.
- Options:
  - (a) A new platform module `src/platform_crypto/` behind the core header `hefesto/platform/signature.hpp` (`verify_ed25519(public_key, message, signature) -> bool`, one-shot and streaming SHA-256): a small Swift file with `@_cdecl` exports for CryptoKit on macOS, pinned libsodium (ISC) on Linux. Whichever of `m13-operations` and the plugin change lands first creates it; the other reuses it unchanged. Tests run the RFC 8032 Ed25519 vectors on every platform.
  - (b) Each change has its own verifier.
- Recommendation: (a).
- Resolution: approved 2026-12-06 with (a) (design D7 of `m13-operations`).

### Q-TAPEOUT-155: iPadOS parts of both capabilities
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation)
- Question: Both specs have iPadOS requirements (App Store updates, system crash reporting, privacy disclosure, the iPad wizard scenario, template downloads). Are they in this change?
- Options:
  - (a) Deferred to M14 (`hefesto-ipad-feature-scope`): this change builds the core models and view models with no desktop-only types, so the iPad screens reuse them; the iPad requirements stay M14's in the coverage report.
  - (b) Build them now.
- Recommendation: (a). There is no iPad shell before M14.
- Resolution: approved 2026-12-06 with (a): the coverage report lists the iPadOS requirements as M14.

### Q-TAPEOUT-156: The earlier MANIFEST.sha256 during a re-export
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 2 (PACKAGE, task 6.2). Same in both `magic-compat` modes (Magic has no shuttle export).
- Finding: Q-TAPEOUT-30 writes `MANIFEST.sha256` last so that an interrupted export never leaves a manifest matching partial content, but a re-export into a previous export folder starts with the earlier manifest in place: an export interrupted after its first file would leave the old manifest naming the old bytes of a file already replaced. The same holds for `shuttle metadata ... set`, which rewrites one file of a package.
- Options: (a) the writer removes the earlier `MANIFEST.sha256` (Hefesto's own file) before it writes the first package file, and writes the new one last; an interrupted re-export or a metadata edit leaves no manifest | (b) keep the earlier manifest until the new one replaces it | (c) rename it to `MANIFEST.sha256.old`
- Recommendation: (a). A folder then holds a manifest only when that manifest matches every file it names, and nothing the user wrote is deleted.
- Resolution: approved 2026-12-06 as recommended: (a). `package/fs/atomic_writer.cpp` (`remove_earlier_manifest`); spec scenario "Interrupted re-export"; tests `writing_test.cpp` "an interrupted write leaves no manifest and no temporary file" and `shuttle_command_test.cpp` (metadata edit).

### Q-TAPEOUT-157: Name of the assembled top when a port adds geometry
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 2 (PACKAGE, task 7.1). Same in both modes.
- Finding: design D7 assembles the final top "as a new cell in a scratch copy of the hierarchy", but the package top must carry the program's top name (`chip_top` for wafer.space), which the user's own top cell usually already has. No row says which cell takes the name when a seal-ring or fill port is available and adds geometry.
- Options: (a) the scratch cell takes the package top name and holds one instance of the user's design cell (`-cell <design>`); when the design cell already has that name, the export stops with TAPEOUT-SHUTTLE-328 asking for another name; the scratch cell is removed after the views are written, with undo recording suspended | (b) rename the user's cell to `<top>_core` for the length of the export | (c) flatten the user's top into the scratch cell
- Recommendation: (a). The user's cells and names are never changed, and the written hierarchy is the user's design under the program's top. Revisit when the adapters land (task 11.1); with the stub ports no geometry is added and the design cell is written directly.
- Resolution: approved 2026-12-06 as recommended: (a). `package/views/assemble.cpp` (`make_scratch`, `discard_assembly`); code TAPEOUT-SHUTTLE-328; spec scenario "Seal ring placed by an available port"; test `export_test.cpp` "an available port places into a scratch cell, never the user's".

### Q-TAPEOUT-158: Width of a bus in the black-box Verilog
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 2 (PACKAGE, task 7.4; the R1 GOLDEN note on the Tiny Tapeout analog `ua` bus). Same in both modes.
- Finding: Q-TAPEOUT-29 collapses `name[i]` bits to `name[msb:lsb]` and stops on missing bits, but does not say where a bus starts nor how wide a lone analog pin is: the Tiny Tapeout analog template declares `inout wire [7:0] ua`, while a tile with one analog pin has only `ua[0]`.
- Options: (a) exactly the layout's bits: a bus is declared `[max:0]`, every bit from 0 to the highest present must exist (else TAPEOUT-SHUTTLE-317 naming the missing bits), so a lone `ua[0]` is `[0:0]`; power pins without a class are `inout` | (b) widen `ua` to the template's eight bits | (c) declare `[max:min]` with any first bit
- Recommendation: (a). The spec requires "exactly those ports"; the R1 hand oracle of TAPEOUT-SHUTTLE-07 lists `ua[0:0]`.
- Resolution: approved 2026-12-06 as recommended: (a). `package/views/verilog.cpp`; spec scenario "Lone analog pin"; tests `views_meta_test.cpp` "Black-box Verilog" and "a bus with a missing bit stops the black box".

### Q-TAPEOUT-159: A placeholder value that holds `/`
- Kind: ambiguity
- Status: approved 2026-12-06 (crafted-input rule of the standing rule of 2026-12-02, both modes). Raised by `m13-tapeout-shuttle` round 2 (PACKAGE, task 6.1).
- Finding: the path rules of Q-TAPEOUT-24 apply to the expanded path, so a top name `a/b` would add a folder level that the profile never listed, and a value `..` would be refused only through the expanded segment.
- Options: (a) a placeholder value fills part of one segment: a value holding `/` is refused with TAPEOUT-SHUTTLE-300 naming the placeholder; the expanded path is checked against every rule as well | (b) only check the expanded path
- Recommendation: (a). The profile alone decides the folder layout.
- Resolution: approved 2026-12-06 as recommended: (a). `package/fs/paths.cpp`; spec scenario "Placeholder value with a slash"; test `writing_test.cpp` "expand_paths refuses every rejected form"; fuzz target `fuzz_shuttle_paths`.

### Q-TAPEOUT-160: Power pins the ChipFoundry gate-level check requires
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 2 (PACKAGE, task 7.4). Same in both modes (profile data).
- Finding: the `chipfoundry-caravel` profile lists the eight Caravel supplies (`vdda1`, `vdda2`, `vssa1`, `vssa2`, `vccd1`, `vccd2`, `vssd1`, `vssd2`), all required; the R1 cases TAPEOUT-SHUTTLE-09 (passes with `vccd1`/`vssd1` only) and -10 (expects exactly `vccd1`, `vssd1` missing) assume the digital pair. The program's precheck has no gate-level power-pin check of its own.
- Options: (a) `vccd1` and `vssd1` required; the other six marked `optional` in the profile (analog and second-domain supplies a digital wrapper may leave out); the check reads the netlist with `USE_POWER_PINS` defined, as the program's flow does | (b) all eight required (cases 09 and 10 re-authored)
- Recommendation: (a). It matches the authored oracles and the one supply domain every user project wrapper has.
- Resolution: approved 2026-12-06 as recommended: (a). `assets/tapeout/shuttle/profiles/chipfoundry-caravel.json` (and its fuzz seed copy; profile version unchanged: the program facts did not change); `package/views/verilog.cpp`; spec scenario "Gate-level netlist without vccd1"; test `views_meta_test.cpp` "the gate-level netlist must carry the power pins".

### Q-TAPEOUT-161: Which path components the symbolic-link rule checks
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 2 (PACKAGE, task 6.2). Same in both modes.
- Finding: Q-TAPEOUT-30 and "Package input limits" refuse a write through a symbolic link, "`lstat` on each component". The ancestors of a target folder are often links that the user did not make (`/tmp` and `/var` on macOS), so checking them would refuse ordinary folders.
- Options: (a) `lstat` the target folder itself and every component of each package path below it, including the final file and the writer's temporary file; the target's ancestors are not checked | (b) every component from the file-system root
- Recommendation: (a). It covers every name the export creates or replaces, which is what a link planted in a template clone could redirect.
- Resolution: approved 2026-12-06 as recommended: (a). `package/fs/atomic_writer.cpp`, `package/fs/target.cpp`; spec scenario "Symbolic link on the package path"; tests `writing_test.cpp` "the atomic writer never writes through a symbolic link" and "inspect_target refuses a symbolic-link target".

### Q-TAPEOUT-162: Dates in the package GDS
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 2 (PACKAGE, task 7.2). Same in both modes: the shuttle export has no `magic-compat` branch.
- Finding: design D14 asks for "no wall clock in any package file"; `gds write` takes the creation date from the cell timestamp and, with `magic-compat` ON, the modification date from the clock (Q-MASK-202), so two exports of one layout differed.
- Options: (a) the export writes the GDS (and OASIS) with `datestamp 0`, the clock fixed at 0 and the zone `UTC0`, in both modes: every date is 1970-01-01 00:00:00 | (b) the cell's timestamp for both dates | (c) the project's own date setting
- Recommendation: (a). Packages are byte-identical across runs and platforms, which the `.zip` and the golden replays rely on; the programs ignore GDS dates.
- Resolution: approved 2026-12-06 as recommended: (a). `package/views/layout.cpp`; spec scenario "Repeated export"; test `export_test.cpp` "the package GDS is read back with the top, 1 nm units and no wall clock".

### Q-TAPEOUT-163: Where a copied package file comes from
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 2 (PACKAGE, task 8.5). Same in both modes.
- Finding: profiles name `copy` entries with a `source` (`docs/info.md`, `verilog/rtl/user_defines.v`, `TRL-templates/TRL-<kind>.md`, `netlist`) but no row says where the source is looked up, nor what a missing source does.
- Options: (a) the source `netlist` is the export's netlist file (`-netlist`); a source bundled with Hefesto (the IHP TRL templates) comes from the bundle; otherwise the project folder, then the target folder, where a template clone's own file at the same path is kept and listed in the manifest without being rewritten; a missing required source stops the export before any file is written (TAPEOUT-SHUTTLE-325), a missing optional one is skipped with TAPEOUT-SHUTTLE-326 | (b) the target folder only | (c) a missing source writes an empty file
- Recommendation: (a). A template clone keeps the user's own documentation, a project can carry the files, and nothing incomplete is written.
- Resolution: approved 2026-12-06 as recommended: (a). `package/export_files.cpp` (`copy_file`), `package/templates.hpp` (bundled TRL templates); spec scenario "Missing required source"; tests `validate_test.cpp` "a required copy source that is missing stops the export" and "an IHP export writes the IP repository tree".

### Q-TAPEOUT-164: Which info.yaml a Tiny Tapeout export edits
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-shuttle` round 2 (PACKAGE, task 8.5). Same in both modes.
- Finding: the spec says Hefesto creates and edits `info.yaml`, but not which file an export starts from when the target is a template clone, a previous export, or empty, nor which top a Tiny Tapeout export takes when `-top` is not given (the profile's top rule is a pattern with no default).
- Options: (a) the target's `info.yaml`, else the project's, else a generated yaml_version 6 file with every pinout key; the export's metadata settings, `project.top_module` (the package top) and `project.tiles` (the slot) are set only where they differ, so an unchanged file is written back byte-identical; without `-top`, the top is that file's `top_module` | (b) always generate a new file | (c) require `-top`
- Recommendation: (a). The user's comments and fields survive (Q-TAPEOUT-23), and `hefesto-cli --shuttle <profile> -o <folder>` works in a project as the scenario "Headless export in CI" runs it.
- Resolution: approved 2026-12-06 as recommended: (a). `package/export_files.cpp` (`tt_document`, `proposed_top`); spec scenario "Export from a project without a template clone"; tests `export_test.cpp` "Export into template clone" and `shuttle_command_test.cpp` "Headless export in CI".

<!-- Q-TAPEOUT-190..197: raised by m13-tapeout-signoff round 2 (2026-12-06). The range 145..154 the round plan assigned was taken on origin/main by m13-operations (Q-TAPEOUT-130..155), so the rows start at 190 to stay clear of the other tapeout round-2 workstreams; integration kept these numbers and moved the seal ring row to Q-TAPEOUT-198. -->

### Q-TAPEOUT-190: How the export-dependent findings appear in a run
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 2 (LAYERS).
- Question: Q-TAPEOUT-59 defines the three findings (types dropped on export, cells renamed on export, input layers not read) but not where they appear in the 17-item checklist, how a finding changes its item's result, or which reason the dropped-type finding gives for a file this session did not export.
- Options:
  - (a) Each finding is reported as messages of the item it belongs to: dropped types on `layers`, renamed cells on `cell-names`, unread input layers on `magic-drc` (whose read-back finds them). A finding that lists something is a `warning`: it turns a passing item into `warning` and leaves a failing one as it is. A finding without its source adds a `not-applicable (<reason>)` message (TAPEOUT-SIGNOFF-225) and changes nothing. The dropped-type finding needs the same-session export first ("file not exported in this session"), then the loaded top cell ("no layout loaded").
  - (b) Three extra checklist items (`layers:dropped-types`, ...), each with its own result.
- Recommendation: (a). The profile's item list and the program check names stay as the spec lists them, and a finding can never turn an item into a pass.
- Resolution: approved 2026-12-06 with (a). `layers/evaluator.cpp` (`append_finding`, `add_export_findings`) and `session/evaluators.cpp`; spec scenario "A renamed cell turns a passing item into a warning" (Requirement "Export-dependent findings"); tests "a warning finding turns a passing item into a warning (Q-TAPEOUT-190)" and "Headless run of a foreign file" in `tests/unit/tapeout/signoff/layers/layers_test.cpp`. Native: one behaviour in both modes.

### Q-TAPEOUT-191: The `signoff` command's PDK, run selection and stored profile
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 2 (CMD).
- Question: Q-TAPEOUT-67 lists the subcommands but not how `signoff run` finds the pinned PDK, how a variant is chosen when a profile allows several, which run `waive` and `attach` act on, or how a later `status` knows the profile a run used.
- Options:
  - (a) `signoff run` takes the extra options `-pdk <variant>` (default: the profile's first variant) and `-slot <name>` (the profile slot); the PDK comes from the session's PDK store (`find_technology(<variant>)`, i.e. `<root>/<variant>/libs.tech/magic/<variant>.tech`), the version hash from a `versions/<hash>/` part of that path. `waive`, `unwaive`, `attach` and `status` act on the run `latest.json` names unless `-run <id>` (or, for `status`, the run id) is given; `-out` (default `signoff`) is accepted by every subcommand. Each run folder keeps the profile text it ran with as `profile.json`. Results: `run` gives `{<run-id> ready|not-ready|incomplete {<blocking>}}`.
  - (b) Only the spec's options; the PDK from a project setting.
- Recommendation: (a). It works headless without a project and keeps a run self-describing for later `status`, `waive` and `attach` calls.
- Resolution: approved 2026-12-06 with (a). `cmd/` (`run_command.cpp`, `support.cpp`, `command.cpp`); spec scenario "Status of a run uses the profile it ran with" (Requirement "Sign-off command and headless mode"); tests in `tests/unit/tapeout/signoff/cmd/command_test.cpp`. Native. Amended 2026-12-31 by Q-TAPEOUT-345: the default is the profile's first installed variant, else its first one. With every gf180mcu variant installed that is still `gf180mcuA`, so a gf180mcuD design then names `-pdk gf180mcuD`.

### Q-TAPEOUT-192: A technology without the DRC style `drc(full)`
- Kind: magic-difference
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; magic-compat ON copies the reference). Raised by `m13-tapeout-signoff` round 2 (ENGINE).
- Question: tt's `magic_drc.tcl` runs `drc style drc(full)`. In a technology without that style Magic prints an error and keeps its current style. What does the Magic DRC item do?
- Options:
  - (a) Keep the current style, as Magic does, and add the note TAPEOUT-SIGNOFF-256 to the item; the item's result comes from the check as usual. The same in both modes (the note is Hefesto's addition).
  - (b) Fail the item.
- Recommendation: (a). It copies the reference run, and the note keeps the substitution visible.
- Resolution: approved 2026-12-06 with (a). `drc/magic_drc.cpp` checks the style list for `drc(full)` before selecting it (`drc style` copies Magic and succeeds on an unknown style, so its result cannot tell); spec scenario "Technology without drc(full)" (Requirement "Magic DRC sign-off run"); test `tests/unit/tapeout/signoff/session/engine_test.cpp` "Technology without drc(full)" (both modes).

### Q-TAPEOUT-193: How the LVS item reads a unique match from the JSON file
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 2 (PROVIDERS).
- Question: Q-TAPEOUT-64 passes the LVS item "only on the unique-match classification of `lvs-reports`", but the JSON file of `lvs -json` holds the lists, not the classification.
- Options:
  - (a) A compared pair is a unique match when its circuit 1 and circuit 2 device lists and net counts are equal, its `badnets`, `badelements` and `properties` lists are empty and its two pin lists are equal; the item passes when every pair is, and fails (or warns, on a warning item) otherwise, with one message per pair; a file with no pair is no match.
  - (b) Run `lvs` again in list mode and read the classification from the command result.
- Recommendation: (a). The file is the evidence the item links, and these are the conditions under which netgen prints "Circuits match uniquely." without further lists.
- Resolution: approved 2026-12-06 with (a). `providers/providers.cpp` (`read_lvs_json`, `lvs_outcome`); spec scenario "LVS file without pairs" (Requirement "LVS item"); test "LVS mismatch".

### Q-TAPEOUT-194: `.lyrdb` items with several values or none
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 2 (KLAYOUT).
- Question: Q-TAPEOUT-62 makes each `<item>` one marker, but an item can carry several `<value>`s, values without geometry (`float:`) or none at all, and its category path can be quoted (`'M2.b'.'sub'`).
- Options:
  - (a) The marker takes the first value with geometry; values without geometry are ignored; an item with none is still a marker (kind `point`, no points), so it still fails the item; a quoted category path is unquoted segment by segment and joined with `.`; a polygon's holes are dropped (its hull is the marker).
  - (b) One marker per geometric value.
- Recommendation: (a). The marker count equals KLayout's item count, which is what the program's precheck counts.
- Resolution: approved 2026-12-06 with (a). `klayout/lyrdb.cpp`; spec scenario "Report item without geometry" (Requirement "KLayout deck invocation and report import"); test "read_lyrdb maps categories, cells and every value kind to database units".

### Q-TAPEOUT-195: Power pins in the pin item, and which power pins are ground
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 2 (PINS).
- Question: the pin item fails on "extra pins", but a Tiny Tapeout template has no power pins while the LEF must have them; and the power-pin item needs to know which pins must be `USE GROUND`.
- Options:
  - (a) LEF pins with `USE POWER`/`USE GROUND`, or named in the profile's power pins, are not extra pins; a power pin whose name holds `GND` or `VSS` must be `USE GROUND`, any other `USE POWER` (tt's `VGND`, `VDPWR`, `VAPWR`).
  - (b) Power pins listed in the template only.
- Recommendation: (a). It matches tt's `pin_check.py` and `power_pin_check` on the program's own templates (TAPEOUT-SIGNOFF-08).
- Resolution: approved 2026-12-06 with (a). `pins/pins.cpp`; spec scenario "Power pins are not extra pins" (Requirement "Pin and power-pin checks"); test "TAPEOUT-SIGNOFF-08 replay: missing and moved template pins".

### Q-TAPEOUT-196: Children a deck leaves behind, and the version probe
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-signoff` round 2 (HOSTS).
- Question: Q-TAPEOUT-61 stops the deck's process group on timeout and cancel. What about children still running when the deck exits normally, and how long may `klayout -v` take?
- Options:
  - (a) After every run the runner sends SIGKILL to the deck's process group, so no child outlives it; `klayout -v` has a 60 s timeout, and a failure there makes the deck items `not-run` with the "needs a desktop with KLayout" note.
  - (b) Leave such children running.
- Recommendation: (a). A sign-off run must not leave processes behind, and a hanging `klayout -v` must not hold the run.
- Resolution: approved 2026-12-06 with (a). `src/cli/external_tool_runner_posix.cpp`, `klayout/evaluator.cpp`; spec scenario "Deck child processes" (Requirement "KLayout deck invocation and report import"); test "the POSIX runner stops a deck and its children on timeout and on cancel".

### Q-TAPEOUT-197: New input limits of round 2
- Kind: input-limit
- Status: approved 2026-12-06 (pre-approved: new crafted-input resource limits in both modes take the recommended value). Raised by `m13-tapeout-signoff` round 2.
- Question: two inputs had no cap: the report sidecar `<report>.meta.json` an attach reads, and the words of the `signoff` command.
- Options:
  - (a) A sidecar is at most 1 MiB and nested at most 64 levels (TAPEOUT-SIGNOFF-309); `signoff` reads at most 64 words of at most 4 096 bytes each, with no NUL byte (TAPEOUT-SIGNOFF-602). Both modes.
  - (b) No caps.
- Recommendation: (a). Real sidecars are a hundred bytes and real command lines a dozen words.
- Resolution: approved 2026-12-06 with (a). Spec scenario "Oversized command word" (Requirement "Sign-off input safety and limits"); tests "sidecars round-trip and malformed sidecars are refused" and "signoff argument errors".

### Q-TAPEOUT-235: Region rules of a density deck
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-fill` round 2 (RECIPE, task 4.5). Numbered in 235..238 because the range given to this round (135..144) was taken on main by `m13-operations`.
- Question: TAPEOUT-FILL-DEN-10 captured, besides the global rules of Q-TAPEOUT-77, the gf180mcu deck rule DCF.1a ("all area between COMP polygons spaced 20 µm or more must be filled with dummy COMP"), which bounds no density. The rule-set schema has only `global` and `window` scopes. How is DCF.1a carried?
- Options:
  - (a) A third scope `region`: listed in the rule set with its trace, never measured natively, never blocking; reports show it as "not checked (region rule)".
  - (b) Leave DCF.1a out of the rule set.
- Recommendation: (a). The rule set stays a complete copy of the deck's rule list (the DEN-10 replay checks every id) without claiming a native check Hefesto does not do.
- Implemented: (a) (`recipe/parse.cpp` scope `region` with no window or step, `assets/tapeout/fill/gf180mcu.json` DCF.1a, `density/check.cpp` `RuleResult::checked = false`, `report/report.cpp`). Same in both magic-compat modes.
- Resolution: approved 2026-12-06 with (a): scope `region` in the rule-set data, DCF.1a in `gf180mcu-precheck`, reported unchecked and non-blocking; spec scenario "Region rule listed, not measured" (Density rule sets); tests in `tests/unit/tapeout/fill/recipe_gf180_deck_test.cpp` and `density/check_test.cpp`.

### Q-TAPEOUT-236: What a GDS layer term of a density rule measures
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-fill` round 2 (RULES, task 6.3).
- Question: Native rules name GDS layers (`8/0 + 8/22 - 8/24`), but Hefesto's layout holds Magic paint types, not GDS layers. Which geometry does a GDS term measure?
- Options:
  - (a) The geometry the layout writes to that GDS layer: the session's current output style generated flat over the boundary, and every non-temporary style layer whose `calma` pair the term matches; a term no layer matches measures zero. A style-layer name measures that layer.
  - (b) Keep the GDS layers of read GDS files beside the paint and measure those only.
- Recommendation: (a). It measures what the PDK deck would see in the GDS Hefesto writes, works for drawn layouts as for read ones, and needs no second geometry store.
- Implemented: (a) (`density/rules.cpp` `parse_layer_expression`, `resolve_terms`; `density/check.cpp` generation). Same in both magic-compat modes; non-Manhattan tiles count their triangle, clipped exactly to each window it crosses (`AreaGrid::add_triangle`, since the round-2 review fix; native rules are not Magic's coverage).
- Resolution: approved 2026-12-06 with (a): GDS terms resolve against the current output style's `calma` numbers; spec text and scenario "GDS terms measure the written layers" (Density rule sets); tests in `density/rules_test.cpp`, `density/check_test.cpp`; TAPEOUT-FILL-DEN-06 replays against the KLayout precheck deck.

### Q-TAPEOUT-237: `density check` on named layouts, and where reports go without a project
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-fill` round 2 (COMMANDS, task 9.1).
- Question: The spec's `density check [-rules <id>] [-o <dir>]` checks the window's root cell, but scripts and the golden cases check a layout file the way `check_density.py <file>` does, and Hefesto has no project folder in the core session. Which syntax, which top cell, which report folder, and what does the reference text's first line name?
- Options:
  - (a) `density check [<layout>...] [-rules <id>] [-o <dir>]`: each named layout is read into the session (`gds read` for GDS files, else `load`) and its top cell is the cell named after the file, as `check_density.py` names it; without a layout, the root cell. Reports go to `-o <dir>`, else `tapeout/density/` beside the layout. The reference text names the layout by its file name (the reference runs from the layout's folder). `density rules [<pdk>|<rule-set>] [-json <file>]` writes a rule set as a `hefesto.density/1` rule list. `hefesto-cli --density <layout> [--rules <id>] [-o <dir>]`.
  - (b) Root cell only; scripts read the layout first.
- Recommendation: (a). One command covers the script and CLI use, the replay of TAPEOUT-FILL-DEN-02..06 needs it, and the reports stay next to the layout as Q-TAPEOUT-50 says for the no-project case.
- Implemented: (a) (`cmd/density_command.cpp`, `src/cli/options.cpp`, `app.cpp`). Same in both magic-compat modes.
- Resolution: approved 2026-12-06 with (a): the spec's "Fill and density commands" gives the extended syntax with scenario "Density check of a named layout"; tests in `tests/unit/tapeout/fill/cmd/commands_test.cpp` and `tests/unit/cli/fill_density_cli_test.cpp`.

### Q-TAPEOUT-238: Magic's console lines in `<top>.check_density.log`
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-fill` round 2 (REPORT, task 6.6); refines Q-TAPEOUT-78 (1).
- Question: Q-TAPEOUT-78 compares the run's message lines of `check_density.py`'s text as a multiset, while Hefesto writes only "the Magic-console lines it can reproduce". The message lines are Magic's banner, the PDK rc's start-up messages, the GDS read's messages and blank lines from a second Magic process; Hefesto runs the check in-process and cannot reproduce them, so no replay could pass. What does the comparator compare?
- Options:
  - (a) The script's first line, the run's data lines in order (XTILES, YTILES, XFRAC, YFRAC, the per-tile header and coverage lines), the exit line and the report part byte for byte; Magic's console lines are not compared.
  - (b) Keep the multiset and make Hefesto print Magic's start-up and read messages into the log.
- Recommendation: (a). Every value the script computes and prints is still compared exactly; the console lines are host mechanics (P-15) whose order differs even between two Magic runs.
- Implemented: (a) (`tools/golden/compare/density_text.py`, `tools/golden/tests/test_density_compare.py`; `report/report.cpp` writes the first line, the data lines, `Magic exited with status 0` and the report part).
- Resolution: approved 2026-12-06 with (a): "Density report" states the comparison; TAPEOUT-FILL-DEN-02, -03 and -05 replay (local replay 2026-12-06: 9 of the 15 captured fill cases pass).

### Q-TAPEOUT-198: Recognising a gf180mcu ring without a Magic layer for GUARD_RING_MK
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by `m13-tapeout-sealring` round 2 (WRAP). Numbered outside the round's assigned range Q-TAPEOUT-125..134, which `m13-operations` took on main first; integration renumbered it from Q-TAPEOUT-190 (taken by the sign-off rows 190..197).
- Question: "Seal ring recognition" also recognises a gf180mcu ring "as shapes on `GUARD_RING_MK` (167/5)". The gf180mcuD Magic technology has no layer for 167/5: `gf180mcuD-cifin.tech` maps it to `SCRIBE` and `ignore`s it (open_pdks 5740c4a8), so a ring read from GDS into the session keeps no marker shapes to find. How is a gf180mcu ring recognised?
- Options:
  - (a) By the reference top cell name only (`sealring`, the cell the pinned `sealring.py` writes and Hefesto's generator names), in both magic-compat modes; a flat ring without that cell is not recognised, and the result says no ring
  - (b) Also read the 167/5 shapes from the GDS file behind a GDS-backed vendor view (`GDS_FILE`), when the ring cell is one
- Recommendation: (a). Magic drops the marker on input, so the session never has it; (b) re-reads GDS for one query and still misses rings that are not vendor views. Sign-off's structural pass reads the GDS records itself (Q-TAPEOUT-58), where the marker is present.
- Implemented: (a) (`place::find_seal_ring` matches the technology's recipes' top cell names; gf180mcu's is `sealring`).
- Resolution: approved 2026-12-06 with (a): a gf180mcu ring is recognised by its `sealring` instance; "Seal ring recognition" amended with scenario "gf180mcu ring read from GDS"; unit tests "no ring is found in a cell without one" and "gf180mcu ring read from GDS" (both modes, `tests/unit/tapeout/sealring/place/wrap_test.cpp`).

### Q-TAPEOUT-239: Who may change operations consent from a command
- Kind: behaviour
- Status: proposed 2026-12-06 (raised by the review of the m13-operations round-1 pull request; implemented with the recommendation, awaiting the user)
- Question: The desktop's first-launch sheet and Settings > Privacy & Updates issue `preferences set <key> <value>`, `preferences firstlaunch done` and `updates channel <name>`. No row decided the `preferences` command, and as an ordinary script command any sourced script, project or PDK startup file, plugin or agent could turn sending on and mark the sheet answered, bypassing Q-TAPEOUT-126 and -127.
- Options:
  - (a) Both modes: the `preferences` command exists (`set` for the four consent keys only, `firstlaunch done`, `preview crash-report|telemetry|update-check`). The three consent changes run only from the user's own action, origin `gui` (desktop controls and the console) or `cli` (a line typed at `hefesto-cli`); any other origin (a script file, a plugin, an agent, internal) gets OPS-CONSENT-006 and nothing is saved. Reading (`preview`, `updates channel` with no name, `updates status`) works from every origin.
  - (b) Only `gui`.
  - (c) No restriction.
- Recommendation: (a). The `cli` origin is a person typing at the prompt; command-line flags never prompt (Q-TAPEOUT-131).

### Q-TAPEOUT-240: Tcl names of the operations commands in both modes
- Kind: compat
- Status: proposed 2026-12-06 (raised by the review of the m13-operations round-1 pull request; round 1 ships option (b), awaiting the user)
- Question: `project`, `crashreport`, `telemetry`, `updates` and `preferences` are exact-name `*script` procedures (Magic's abbreviations unchanged). Round 1 also makes them global Tcl commands in both modes, so with `magic-compat` ON they appear in `info commands` and clash with a user `proc project` or `proc preferences`, which Magic 8.3.694 does not have.
- Options:
  - (a) `magic-compat` ON: only `magic::<name>` (and `*script`), as Magic has none of them; OFF: also global. Scripts that must run in both modes call `magic::project`.
  - (b) Global in both modes (round 1).
- Recommendation: (a), per the standing rule (ON copies Magic, OFF the intended thing). It needs a mode-aware global-name hook in the script binding (`src/core/src/script/binding/bind.cpp`, owned by the script area).

### Q-TAPEOUT-241: Name of the update command
- Kind: compat
- Status: proposed 2026-12-06 (implemented with the recommendation in round 1, awaiting the user)
- Question: The specs name an update check but no command. In Magic `update` abbreviates `updatedisplay`.
- Options:
  - (a) `updates check|status|channel`; `update` keeps Magic's meaning in both modes.
  - (b) `update ...`, shadowing Magic's abbreviation.
- Recommendation: (a).

### Q-TAPEOUT-242: Site layer values, malformed site file and other layers
- Kind: behaviour
- Status: proposed 2026-12-06 (implemented with the recommendation in round 1, awaiting the user)
- Question: The spec says the site (administrator) layer "MAY force `never` or `off`". It does not say whether it may force `ask` or `stable`, what a malformed site file does, or what happens to a consent value found in a project, PDK or session layer.
- Options:
  - (a) The site file is `/Library/Application Support/Hefesto/site.json` (macOS) or `/etc/hefesto/site.json`. A site value applies only when it is more restrictive than the user's, in the order never < ask < always, off < on, and stable < beta (so it may force `ask` and `stable` too). A malformed or over-64-KiB site file restricts every setting (never, off, off, stable) with OPS-CONSENT-004 until fixed. Values in the project, PDK or session layers are ignored with the Hefesto-only warning OPS-CONSENT-001.
  - (b) Only `never`/`off`; a malformed site file is ignored.
- Recommendation: (a): fail closed, and the administrator can keep the beta channel and automatic sending away. Once approved the spec "Operations settings and consent" gets the wording and a scenario.

### Q-TAPEOUT-243: State folder override
- Kind: platform
- Status: proposed 2026-12-06 (implemented with the recommendation in round 1, awaiting the user)
- Question: Tests and portable installs need another app state folder than D-8's. Round 1 reads `HEFESTO_STATE_DIR` in every build, release included.
- Options:
  - (a) `HEFESTO_STATE_DIR`, when set and non-empty, replaces the D-8 folder in every build (portable installs).
  - (b) Test builds only (`HEFESTO_OPS_TEST=ON`).
- Recommendation: (a). It only moves files the user already owns; the site file stays at its fixed path, so the override cannot lift an administrator restriction.

### Q-TAPEOUT-244: Agent provider option of `project new`
- Kind: behaviour
- Status: proposed 2026-12-06 (implemented with the recommendation, awaiting the user)
- Question: Q-TAPEOUT-147's Settings step chooses an agent provider (default `none`), but the decided command `project new ... [-units] [-magic-compat] <folder>` has no option for it, so the wizard's command failed for any other provider.
- Options:
  - (a) `project new ... [-agent <provider>] <folder>`: a name `[a-z][a-z0-9-]{0,31}` recorded as the project setting `agent-provider`; `none` adds no option and writes nothing; a bad name fails with OPS-PROJECT-007 before anything is written. `hefesto-cli --new-project` has no flag for it yet (as for `-units`).
  - (b) Drop the provider from the wizard until M11 defines providers.
- Recommendation: (a). The spec "New-project command and atomic creation" carries the option and the scenario "Agent provider from the Settings step".

<!-- Q-TAPEOUT-245..249: raised by the M13 tapeout round-2 review fix (2026-12-06). First numbered 240..244; renumbered to 245..249 when merging origin/main, where m13-operations round 1 took Q-TAPEOUT-239..244. -->

### Q-TAPEOUT-245: Forbidden layers of a shuttle profile without GDS numbers
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by the round-2 review fix (`m13-tapeout-shuttle`, PACKAGE). Same in both modes (no Magic behaviour).
- Finding: every built-in Tiny Tapeout profile listed its forbidden layers by name only (`met5.drawing`, `Metal5`, `TopMetal2.drawing`, ...), and `validate_package` checked an entry only when it had a layer number, so a package with met5 validated clean against design D8 ("forbidden layers absent from the written GDS") and "met5 SHALL be forbidden". An entry with a layer number and no datatype was checked for datatype 0 only.
- Options:
  - (a) Give the built-in profiles' forbidden layers their GDS numbers (sky130A met5 72/20, 72/16, 72/5; gf180mcuD Metal5 81/0, Metal5_Label 81/10; IHP TopMetal2 134/0, 134/2, 134/25 and TopMetal1 126/0, 126/2, 126/25, from the pinned PDKs' GDS layer tables); a layer number without a datatype forbids every datatype of the layer; an entry with a name only is reported as not checkable (TAPEOUT-SHUTTLE-330, warning) instead of skipped.
  - (b) Resolve the names through the PDK's `.lyp` at validation time (needs the PDK, which `shuttle validate` does not otherwise read).
  - (c) Keep skipping name-only entries.
- Recommendation: (a). The numbers are profile data like the tile table, validation needs no PDK, and nothing passes silently.
- Implemented: (a) (`assets/tapeout/shuttle/profiles/tinytapeout-*.json`, `package/validate/validate.cpp` `check_forbidden`).
- Resolution: approved 2026-12-06 with (a): "Program profile format" states the forbidden-layer form; scenarios "met5 in a Tiny Tapeout package" and "Forbidden layer without numbers"; tests `tests/unit/tapeout/shuttle/package/validate_test.cpp` "Tiny Tapeout forbidden layers are checked in the written GDS".

### Q-TAPEOUT-246: Limits of the package GDS scan
- Kind: input-limit
- Status: approved 2026-12-06 (user's standing rule for crafted-input resource limits in both modes: the recommended values). Raised by the round-2 review fix (`m13-tapeout-shuttle`, PACKAGE).
- Finding: `shuttle validate` read a package GDS of up to 4 GiB whole, copied it again, inflated a `.gds.gz` up to another 4 GiB and stored every SNAME as a string, so a small gzip bomb or an SNAME flood in a folder needed well over 10 GiB.
- Options:
  - (a) Stream the records: a plain file of at most 4 GiB read from disk as it is scanned; a `.gz` file of at most 1 GiB held compressed and inflated as it is scanned, at most 4 GiB; references counted per name; a structure table of at most 256 MiB; over a limit, TAPEOUT-SHUTTLE-331 naming it. Both modes.
  - (b) Keep the whole-file read with a lower size cap.
- Recommendation: (a). Peak memory is bounded by the compressed size plus the table, and real packages (Tiny Tapeout tiles to a wafer.space die) stay far below every limit.
- Implemented: (a) (`package/validate/gds_scan.cpp` `scan_gds_file`, `scan_gds(ByteSource&)`).
- Resolution: approved 2026-12-06 with (a): "Package input limits" lists the scan limits; scenario "Package GDS over a scan limit"; tests `validate_test.cpp` "the package GDS scan counts references and stops at its table limit" and "a gzip package GDS over 1 GiB is refused before it is read".

### Q-TAPEOUT-247: `density check` of a layout under 700 µm
- Kind: magic-difference
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: magic-compat ON copies the reference, OFF does the intended thing; no row covered it). Raised by the round-2 review fix (`m13-tapeout-fill`, COVERAGE/REPORT), from TAPEOUT-FILL-DEN-04.
- Finding: `check_density.py` measures every 70 µm tile in Magic and prints its coverage, and only after Magic exits does it check the grid size and print `Layout is < 700um x 700um;  cannot run density checks.` (exit 1). `density check` stopped with TAPEOUT-DENSITY-001 before measuring and wrote no log, so TAPEOUT-FILL-DEN-04 could not replay.
- Options:
  - (a) magic-compat ON: measure the tiles, write `<top>.check_density.log` with the first line, the data lines, `Magic exited with status 0` and the too-small line (no JSON or table, as the script writes only its text), then fail with TAPEOUT-DENSITY-001; a grid with no tile in x or y still fails at once (Q-TAPEOUT-124). OFF: fail before measuring, nothing written.
  - (b) Both modes as OFF (keep the deferral).
- Recommendation: (a), the standing rule.
- Implemented: (a) (`density/stepped_run.cpp` `grid_of`, `stepped_check`; `density/check.cpp`; `report/report.cpp`; `cmd/density_command.cpp`).
- Resolution: approved 2026-12-06 with (a): scenario "Too small" amended for both modes; tests `tests/unit/tapeout/fill/density/stepped_test.cpp` "Too small" and `check_test.cpp` "Too small, end to end" (both modes), `report/report_test.cpp` "TAPEOUT-FILL-DEN-04 replay: a too-small layout's log"; TAPEOUT-FILL-DEN-04 leaves the deferral list (replayed in CI).

### Q-TAPEOUT-248: IHP density deck results that the native rules do not produce
- Kind: divergence
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Raised by the round-2 review fix (`m13-tapeout-fill`, RULES), from TAPEOUT-FILL-DEN-07.
- Finding: the captured IHP KLayout density deck reports rules `LBE.i` and `Slt.i_*` that the spec's IHP rule table does not list, and on the 1000 µm chip it reports no (0, 0) window where the native placement measures one. The reference is a KLayout deck, not Magic, so the magic-compat setting does not choose; the deck source is only read in CI (P-18).
- Options:
  - (a) Follow the deck in both modes: add `LBE.i` and `Slt.i_*` to the IHP rule set and place windows as the deck does, once its source is read in CI (round 3, with the gf180/IHP deck work); until then TAPEOUT-FILL-DEN-07 stays deferred with this row named.
  - (b) Keep the spec's table and placement and record the difference as permanent.
- Recommendation: (a). The native results are labelled "native (not sign-off)" but should still agree with the deck they mirror.
- Implemented: (a), 2026-12-31, from the deck source at IHP-Open-PDK 5e6d592e (`density.drc`, Apache-2.0): `LBE.i` (global, 157/0 ≤ 0.20) and `Slt.i_*` (a per-plate slit density, listed as `region` rules and not measured) in `assets/tapeout/fill/ihp.json`; `deck_skips_first_window()` in `density/rules.cpp`; the rule table, the placement text and the scenario "IHP chip of one whole window" of "Density rule sets"; test of the same name in `density/check_test.cpp`. The bound at equality is Q-TAPEOUT-341. `Slt.i_*` is accepted as listed but not measured (user, 2026-12-31, relayed by the coordinator) on condition that no report reads as a pass: the JSON gives `"result": "not measured"` and no `pass`, and the table, its verdict line, a note and the sign-off density item name the rules.
- Resolution: approved 2026-12-06 with (a); implementation in round 3 (fill design D1).

### Q-TAPEOUT-249: Limits of the sign-off pin reader
- Kind: input-limit
- Status: approved 2026-12-06 (user's standing rule for crafted-input resource limits in both modes: the recommended values). Raised by the round-2 review fix (`m13-tapeout-signoff`, PINS).
- Finding: the `-lef` and pin-template DEF files were tokenised whole into memory with no size cap and no fuzz target.
- Options:
  - (a) Lex as the parse goes (one token of lookahead); a file of at most 256 MiB as read (gzip inflates within the GDS reader's cap); at most 1 048 576 pins and pin shapes; over a limit, TAPEOUT-SIGNOFF-460. Both modes. A fuzz target `fuzz_signoff_pins`.
  - (b) A token-count cap on the whole-file tokenisation.
- Recommendation: (a). Memory no longer grows with the tokens outside the pins, and the limits are far above a Tiny Tapeout or Caravel LEF.
- Implemented: (a) (`pins/pins.cpp` `Cursor`, `parse_file`; `tests/fuzz/fuzz_signoff_pins.cpp`).
- Resolution: approved 2026-12-06 with (a): "Sign-off input safety and limits" lists the pin limits; scenario "Pin input over a limit"; tests `tests/unit/tapeout/signoff/pins/pins_test.cpp` "pin inputs over a limit are refused" and "a LEF RECT with a MASK number reads its four coordinates".

<!-- Q-TAPEOUT-300..309: m13-tapeout-sealring round 3 -->

### Q-TAPEOUT-300: Storing gf180mcu seal ring references too large to commit
- Kind: platform
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-sealring` round 3 (GOLDEN, task 2.5).
- Finding: the capture of TAPEOUT-SEAL-08 (run 47626531183) wrote five reference streams of 4 to 40 MB (120 MB in all) and TAPEOUT-SEAL-16 one of 40 MB; the largest golden file committed so far is about 10 MB. Most of each stream is the ring's vias (about 33 per micrometre of edge).
- Options:
  - (a) Commit a compact oracle instead of the stream: the `stream-geometry` canonical text summarised per layer (shape counts, twice the area, SHA-256 of the layer's canonical lines, SHA-256 of the whole text) as a new comparator `stream-geometry-digest`; the capture stores that digest in `expected/` and `provenance.json` keeps the SHA-256 of the raw stream, which any CI capture regenerates; the replay digests Hefesto's stream the same way, so a difference names its layers.
  - (b) Commit the streams gzip-compressed (about 6 MB per 40 MB stream), compared after decompression.
  - (c) Keep the streams out of the repository in a new external data set fetched by digest.
- Recommendation: (a). The digest keeps the exact per-layer equality of `stream-geometry` (zero XOR) at a few hundred bytes per stream, needs no new storage, and a fresh capture in CI reproduces the raw stream whose SHA-256 is pinned; (b) still adds tens of MB per die size, (c) adds a data set for files only the golden tests read.
- Implemented: (a) (`tools/golden/compare/geometry_digest.py`, registered in `compare/__init__.py` with `STORED_CANONICAL`; `tools/golden/capture.py` `stored_outputs`; TAPEOUT-SEAL-08 and -16 outputs use `stream-geometry-digest`).
- Resolution: approved 2026-12-17 with (a): "Native gf180mcu seal ring" amended with scenario "Reference too large to commit"; tests `tools/golden/tests/test_geometry_digest.py` (digest lines, a digest equals its stream, fragmentation and order ignored, a differing layer named, the capture stores the digest). The behaviour is the golden tooling's; Hefesto's output is the same in both magic-compat modes.

### Q-TAPEOUT-301: The Magic view of a generated gf180mcu ring
- Kind: platform
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option; a behaviour no row covered). Raised by `m13-tapeout-sealring` round 3 (GF, task 7.1).
- Finding: the pinned reference writes a GDS ring with 45-degree corners and GUARD_RING_MK (167/5), which the gf180mcuD Magic technology cannot hold (its cifinput ignores 167/5, Q-TAPEOUT-198). Design D7 allows a GDS-backed vendor view for shapes with no Magic layer; it does not say whether the shapes that do map are also painted in the cell. Magic itself only ever sees the reference ring through `gds read` (TAPEOUT-SEAL-18), whose DRC reports nothing on the ring.
- Options:
  - (a) `sealring.mag` is a GDS-backed vendor view only (`FIXED_BBOX`, `GDS_FILE`, `GDS_START`, `GDS_END`, no paint), and `sealring.gds` is Hefesto's own stream of the ported geometry; `gds write` copies it verbatim, in both magic-compat modes.
  - (b) Also paint the layers that map (metals, contacts, COMP) in the cell, Manhattan approximations of the corners included.
- Recommendation: (a). The written GDS is then exactly the reference's geometry (TAPEOUT-SEAL-08 zero XOR on every layer), the ring is recognised by its cell (Q-TAPEOUT-198), and no approximate paint can add DRC results Magic does not report for the reference ring; (b) would need a cifinput-equivalent conversion of the non-Manhattan corners for display only.
- Implemented: (a) (`src/core/src/tapeout/sealring/gf180/{ring,gf180}.cpp`).
- Resolution: approved 2026-12-17 with (a): "Native gf180mcu seal ring" amended with scenario "gf180mcu ring cell is a vendor view"; tests `tests/unit/tapeout/sealring/gf180/gf180_test.cpp` "gds write copies the gf180mcu ring's vendor GDS" and "wafer.space 1x1 die" (both modes).

### Q-TAPEOUT-302: The default IHP ring once the PCell differs (cell, die, labels, wrap offset)
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option; behaviours Q-TAPEOUT-13's conditional branch left open). Raised by `m13-tapeout-sealring` round 3 (IHP, task 6.4).
- Finding: Q-TAPEOUT-13's Verified line makes the PCell geometry the default IHP ring, with `-magic` for the assembly. It does not say what the size arguments of `sealring generate ihp-sg13g2 W [H] [-separation E]` mean for the PCell (which takes the die), how the ring cell is named and written (the PCell has no Magic layers for EdgeSeal's boundary purpose or the labels), what its `PDK version` label says, or where `sealring wrap` puts the chip.
- Options:
  - (a) Keep W, H and E as the padframe: the PCell die is W + 82.2 µm + 2·E by H + 82.2 µm + 2·E, so its metal coincides with the assembly's (the alignment TAPEOUT-SEAL-07 measures); the ring is the PCell's flat geometry as Hefesto's own GDS behind a GDS-backed vendor view named `sealring` (as LibreLane's script names the cell; no `sealring_top` wrapper), with the PCell's two labels, the version label as the PCell writes it for a PDK installed without git (ciel): `PDK version: Unknown (Not a Git repo or Git not installed)`; recognition knows `sealring` and `sealring_complete` for ihp-sg13g2; `sealring wrap` puts the chip at 41.1 µm + E; the same in both magic-compat modes.
  - (b) Make the arguments the die for the PCell and the padframe for `-magic`.
- Recommendation: (a). One meaning of the arguments for both rings, the PCell's geometry reproduced exactly (zero XOR, labels included), and the vendor view writes what the PCell writes without inventing Magic layers.
- Implemented: (a) (`src/core/src/tapeout/sealring/ihp/pcell_geometry.cpp`; `place::generate_ring`, `ring_cell_band_nm`, `inner_offset_nm`; the recipe's top cell `sealring`).
- Resolution: approved 2026-12-17 with (a): "IHP seal ring assembly" amended (default ring and scenario "Default IHP ring is the PCell"); tests `tests/unit/tapeout/sealring/ihp/pcell_test.cpp` ("the IHP PCell ring follows sealring_code.py", "the IHP PCell labels", "the default IHP ring is the PCell, -magic the assembly", both modes) and `place/wrap_test.cpp` "wrap an IHP chip at the padframe corner". TAPEOUT-SEAL-07 deviations: the hierarchy outputs (`sealring_top` is the script's wrapper), the KLayout-only XOR reports and the assembly outputs Hefesto's replay does not write.

### Q-TAPEOUT-303: The console of a reference ring read with `gds read` (TAPEOUT-SEAL-18)
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-sealring` round 3 (CLEAN, task 12.1).
- Finding: TAPEOUT-SEAL-18 compares Magic's DRC of a chip sealed with the gf180mcu reference ring, which Magic reads with `gds read ring.gds`, with Hefesto's DRC of the chip sealed with its own generated ring. Magic's console then holds the read's lines (`Warning: Calma reading is not undoable!  I hope that's OK.`, `Library written using GDS-II Release 6.0`, `Library name: LIB`, `Reading "sealring$1".` …) that Hefesto's run, which reads no GDS, does not print. The DRC lines (`drc listall why`, `drc count total`) are the same.
- Options:
  - (a) A documented deviation of `stdout.txt` for those read lines only, with the DRC lines compared through a replay check of the case's other outputs; both modes.
  - (b) Make Hefesto's run read its own ring's GDS too (different structure names, so the lines would still differ).
- Recommendation: (a). The case is about DRC cleanliness; the read messages belong to the reference's way of getting the ring.
- Amended 2027-01-01 (approved by the user): one more line is absorbed, `Cell sealring read from current working directory`, which Hefesto prints because its ring cell is a file in the case's folder (`RING_READ_MASK`: that exact line, only right before the result of its `getcell`). The case had been skipped in `ci.yml`, which did not install the seal ring sets; it does now, and `--require-inputs TAPEOUT-SEAL-18` makes a missing set a failure.
- Implemented: (a), as a mask rather than a whole-file deviation (review fix, 2026-12-21): `GDS_READ_MASK` of `tools/golden/authoring/tapeout_seal_cases.py` (in the case's `stdout.txt`/`stderr.txt` masks) matches the read's block, or nothing, right after the masked script line in both consoles, so only the read lines are absorbed and the DRC lines (`drc listall why`, `drc count total`) are compared by the replay; the former `deviations.toml` entry, which excluded all of `stdout.txt`, is removed. Hefesto's DRC output was checked against the capture locally on macOS: identical DRC lines, `Total DRC errors found: 1`.
- Resolution: approved 2026-12-17 with (a): "Seal ring DRC cleanliness" unchanged (its rule is DRC equality); the mask names this row.

### Q-TAPEOUT-304: Where the Tapeout menu sits on the menu bar
- Kind: ambiguity
- Status: approved 2026-12-18, the day it was raised (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by the round-3 integration (2026-12-18, PR #204).
- Finding: design D10 creates the Hefesto-native "Tapeout" menu "at the end of the bar". The menu bar keeps Hefesto's menus (Magic's wrapper menus, Digital, Agent) before a divider, and the PDK's toolkit menus (Devices 1, Devices 2) after it, so a menu appended at the end lands after the toolkit menus, past the divider. The desktop menu-bar tests caught this on CI run 50347852473 (macos-arm64-latest).
- Options:
  - (a) Insert "Tapeout" as the last menu before the divider, after Agent, and move the divider, as the Digital and Agent menus do.
  - (b) Append it after the toolkit menus.
- Recommendation: (a). The divider then separates Hefesto's menus from the PDK's, as it does for every other native menu.
- Implemented: (a) (`src/shell/desktop/src/menu_bar_model.cpp` `add_tapeout_menu_item`).
- Resolution: approved 2026-12-18 with (a): "Seal Ring dialog" amended with scenario "Tapeout menu before the toolkit menus". Tests: `tests/unit/shell/sealring_dialog_test.cpp` "Tapeout > Seal Ring… creates the Tapeout menu once", and `m4_menu_bar_test.cpp` "the trusted sky130A startup puts its device menus on the menu bar" and "declined sky130A scripts leave the bar without device menus".

<!-- Q-TAPEOUT-310..319: m13-tapeout-fill round 3 -->

### Q-TAPEOUT-310: `fillgen run <layout>`
- Kind: native-choice
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-fill` round 3 (SKYFILL, COMMANDS).
- Finding: the spec's `fillgen run` fills the window's root cell, but `generate_fill.py` and `generate_fill_mag.py` fill a layout file, and the TAPEOUT-FILL golden cases (and `hefesto-cli --fill <layout>`) name one. Reading the file the way the reference reads it is what makes the output equal to the reference's.
- Options:
  - (a) `fillgen run [<layout>] [options]`: with a layout, the private sessions read that file as the reference does (`gds read` with `gds rescale false`, or `load` of a `.mag`), the output goes where the reference writes it (`gds/`, `../gds/` or beside the layout, unless `-o`), and the fill is applied to the session's cell named after the file (read into the session first when it is not there); without one, the root cell is filled (Q-TAPEOUT-313). The result is `pass`, or `fail` when a window stays below its minimum (`TAPEOUT-FILLGEN-007`); `fillgen clear` returns the new status. `hefesto-cli --fill <layout>` runs `fillgen run <layout>`.
  - (b) Root cell only; the golden cases and the CLI read the file into the session first and fill the root cell.
- Recommendation: (a). The reference's input is a file; (b) would fill a layout re-derived from the session's technology, not the bytes the reference reads.
- Implemented: (a) (`cmd/fillgen_command.cpp` `layout_top`, `fill_generate`; `cmd/commands.cpp` `cli_fill_words`; `src/cli/app.cpp`).
- Resolution: approved 2026-12-17 with (a): "Fill and density commands" amended; scenario "Fill a named layout"; tests `tests/unit/tapeout/fill/sky130/flow_test.cpp` "fillgen run fills a layout file as generate_fill_mag.py does", `cmd/commands_test.cpp` "fillgen run checks its options and the session's recipe"; TAPEOUT-FILL-01, -02 and -04 replay.

### Q-TAPEOUT-311: The magicrc step of `generate_fill_mag.py`
- Kind: magic-difference
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: magic-compat ON copies the reference, OFF does the intended thing; no row covered it). Raised by `m13-tapeout-fill` round 3 (SKYFILL), from TAPEOUT-FILL-04.
- Finding: `generate_fill_mag.py` runs Magic with `-rcfile <variant>.magicrc`. The sky130 magicrc runs `scalegrid 1 2` before its `tech load`, so the internal grid of the `.mag` flow is half a lambda; without it every fill slot moved (TAPEOUT-FILL-04 differed on every layer). The magicrc's other steps (search paths, device scripts, DRC style, `snap lambda`, overridden by the script's `snap internal`) do not reach the fill.
- Options:
  - (a) Both modes: the `.mag` flow's private sessions run `scalegrid 1 2` first, as the magicrc does, and nothing else of it (the device scripts are host mechanics that run Tcl from the PDK).
  - (b) Source the whole magicrc in the private session.
- Recommendation: (a). It is the one step that changes the geometry, and (b) would run PDK Tcl in-process for a fill.
- Implemented: (a) (`sky130/tiled.cpp` `preamble`).
- Resolution: approved 2026-12-17 with (a): "sky130 tiled fill generation" amended; TAPEOUT-FILL-04 replays (local, 2026-12-17); test `flow_test.cpp` "fillgen run fills a layout file as generate_fill_mag.py does".

### Q-TAPEOUT-312: The seal ring as a fill obstruction
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-fill` round 3 (FILLCELL).
- Finding: design D10 says the recognised seal ring's "outer rectangle obstructs every fill layer", but the outer rectangle holds the whole chip; read literally, no fill would be placed inside a sealed chip. The spec says "the seal ring cell area".
- Options:
  - (a) The ring's band obstructs every layer: `find_seal_ring`'s outer rectangle less its inner one, as four rectangles; the chip inside is filled.
  - (b) The outer rectangle.
- Recommendation: (a), the spec's "seal ring cell area".
- Implemented: (a) (`obstruct/obstruct.cpp` `ring_band`, `collect_obstructions`; `find_seal_ring` of `tapeout/sealring/place/place.hpp`, read only).
- Resolution: approved 2026-12-17 with (a): "Fill blockage and protected regions" amended; scenario "Seal ring band"; test `tests/unit/tapeout/fill/obstruct/obstruct_test.cpp` "Seal ring band".

### Q-TAPEOUT-313: Filling the session's layout
- Kind: native-choice
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-fill` round 3 (SKYFILL).
- Finding: `fillgen run` without a layout fills the window's root cell, which may be unsaved, while the sky130 flow reads a file in a session of its own. There is also no project folder in the session for the spec's `<project>/.hefesto/cache/tapeout-fill/`.
- Options:
  - (a) The root cell and the cells it uses (the fill cell left out) are written as `.mag` text into the flow's tile store and read as `generate_fill_mag.py` reads a saved layout (the session's technology, Q-TAPEOUT-311); the output goes where the reference would write it for the top cell's file (else the working folder). The project folder of the cache is the layout's folder (the top cell's file's folder, else the working folder).
  - (b) Require a saved layout and read its file.
- Recommendation: (a). An unsaved edit is filled as the user sees it, and the files never leave the store unless spilled.
- Implemented: (a) (`sky130/export.cpp` `export_hierarchy`, `sky130/tiled.cpp` `cache_folder`).
- Resolution: approved 2026-12-17 with (a): "In-process execution on every platform" amended; test `flow_test.cpp` "The session's layout is filled as a saved one" (equal to the file form's output).

### Q-TAPEOUT-314: Fill shapes over a protected region
- Kind: native-choice
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-fill` round 3 (FILLCELL, SKYFILL, GFFILL).
- Finding: the reference flows have no "no fill over" instance, seal ring or reserved region; their styles only see blockage layers. Hefesto has to keep fill off those regions after the style has made it.
- Options:
  - (a) Remove every fill shape whose box overlaps a region (touching is not overlap): from the sky130 tile streams before the assembly, from the painted plan before `apply()`. Shapes are never clipped, so no piece below the style's minimum size appears; the fill elsewhere stays the reference's.
  - (b) Clip the shapes to the region's outside.
  - (c) Paint the recipe's blockage layer over the region before the style runs.
- Recommendation: (a). (b) makes slivers below the fill rules; (c) needs a blockage type every PDK style reads (sky130's GDS style has one per layer and none for li).
- Implemented: (a) (`sky130/stream_edit.cpp` `drop_obstructed`; `paint/painted.cpp`).
- Resolution: approved 2026-12-17 with (a): "Fill blockage and protected regions" amended; scenario "Fill shape across a protected edge"; tests `sky130/tiled_test.cpp` "Obstructed fill elements leave the tile stream", `flow_test.cpp` "Analog block protected", `paint/painted_test.cpp` "No painted fill over a "no fill over" use"; TAPEOUT-FILL-08 (equal to the reference outside the instance box, nothing inside; `tests/golden/deviations.toml` names Q-TAPEOUT-49).

### Q-TAPEOUT-315: Undo of HEFESTO_FILL_DIGEST with magic-compat ON
- Kind: magic-difference
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: magic-compat ON copies the reference, OFF does the intended thing; no row covered it). Raised by `m13-tapeout-fill` round 3 (FILLCELL).
- Finding: the undo recorder records property changes only with magic-compat OFF (D-10, Magic records none), but "Fill staleness" requires that undoing a fill regeneration restores the previous `HEFESTO_FILL_DIGEST`. Magic has no fill command, so nothing of the reference is copied by leaving it out.
- Options:
  - (a) `apply()` and `fillgen clear` record the property change as their own undo event in both modes, with the cell creation and deletion events of the same step.
  - (b) Record it only with magic-compat OFF.
- Recommendation: (a). Otherwise an undone regeneration leaves the new digest on the old fill and the status is wrong.
- Implemented: (a) (`cell/apply.cpp` `DigestEvent`).
- Resolution: approved 2026-12-17 with (a): "Fill staleness" amended; scenario "Undo restores the digest"; tests `tests/unit/tapeout/fill/cell/apply_test.cpp` "Edit after fill, then regenerate and undo (magic-compat ON)" and "(magic-compat OFF)".

### Q-TAPEOUT-316: Worker sessions of the sky130 fill
- Kind: input-limit
- Status: approved 2026-12-17 (user's standing rule for crafted-input resource limits in both modes: the recommended values). Raised by `m13-tapeout-fill` round 3 (SKYFILL).
- Finding: each worker of the tiled fill is a private session that reads the whole input layout; with one worker per hardware thread (design D13) a large chip on a many-core host would hold the layout that many times.
- Options:
  - (a) At most 8 worker sessions (and never more than the tiles), `threads` still lowering it; the output is the same for any count.
  - (b) One per hardware thread.
- Recommendation: (a). Past 8 the tile writes no longer scale on the M3 Pro, and memory stays bounded.
- Implemented: (a) (`sky130/grid.cpp` `fill_worker_count`, `kMaxFillWorkers` in `sky130/tiled.hpp`; `sky130/tiled.cpp` `worker_count`).
- Resolution: approved 2026-12-17 with (a): "In-process execution on every platform" amended; tests `sky130/tiled_test.cpp` "Worker sessions are capped at 8 and at the tiles" (64 threads asked give 8 sessions, never more than the tiles) and `flow_test.cpp` "Tile results do not depend on the thread count".

### Q-TAPEOUT-317: `fillgen run <layout>` on a cell open with unsaved edits
- Kind: ambiguity
- Status: approved 2026-12-21 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option; no row covered it). Raised by the review of the `m13-tapeout-round3` pull request.
- Finding: with the file's cell already in the session, Q-TAPEOUT-310 applies the fill to that cell but generates it from the file on disk. After `load chip; paint ...; fillgen run chip.mag` with no save, the fill matched the saved file while `HEFESTO_FILL_DIGEST` was taken from the session cell, so `fillgen status` said `current` for a fill that ignored the edit. Magic has no fill command; the reference script only reads files.
- Options:
  - (a) Both modes: when the session holds the file's cell with unsaved edits, the cell is filled from the session as `fillgen run` without a layout fills it (Q-TAPEOUT-313); otherwise the file is read as before.
  - (b) Refuse the run until the cell is saved.
- Recommendation: (a). The fill then matches the layout the digest describes, and a regeneration after an edit (the "Edit after fill" flow) needs no save.
- Implemented: (a) (`cmd/fillgen_command.cpp` `fill_from_file`).
- Resolution: approved 2026-12-21 with (a): "Fill and density commands" gains the scenario "Fill a named layout with unsaved edits"; test `tests/unit/tapeout/fill/sky130/flow_test.cpp` "An unsaved layout is filled from the session, not its file" (equal to the output of the saved layout; the same in both modes, as the flow reads no magic-compat setting). Fixed 2026-12-31: a session-filled cell that came from a stream has no file, so its output went to the working folder; it now goes beside the named layout as Q-TAPEOUT-310 says (`FillRequest::named_layout`; test "Fill of a named layout is written beside it, edited or not"). TAPEOUT-FILL-08 had compared nothing since (a) landed. The fill it now compares is not the reference's: Q-TAPEOUT-346.

<!-- Q-TAPEOUT-320..329: m13-tapeout-signoff round 3 -->

### Q-TAPEOUT-320: How the checklist reads the shuttle change's program profiles
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-signoff` round 3 (INTEGRATION 18.1).
- Finding: the shuttle change's program profile model and reader (`hefesto/tapeout/shuttle/profile/`) are on main, so Q-TAPEOUT-27 and -65 call for the checklist to read program profiles through them and retire its interim reader. The program format names checks by the program's own ids (`boundary-check`, `layer-check`, `klayout-feol`), gives severity as `error`/`warning`, decks as `klayout {deck, variables[]}`, layers as `{name, layer, datatype}`, top rules with several literal names and seal ring/fill cell patterns as lists, and lacks the checklist's optional fields (grid, informational categories, seal ring marker and cells, pin template, cell-name rules, a check's title and category). The generic profiles use those optional fields.
- Options:
  - (a) Read a program profile (a built-in id or alias of `shuttle::embedded_profiles`, or a file whose root has `package` and whose checks are not in the checklist's format) with `shuttle::read_profile` and map it with `from_program_profile`: the program check ids of a fixed table become the checklist's stable ids, a check with a deck becomes `klayout:<id>`, `error` is blocking, the waivable flag is the program's, the first literal name and the first seal ring/fill pattern are used, layers are `layer/datatype` when numbered (pin layers by name), optional power pins are left out, `seal-ring`, `fill` and `lvs` are added when required and not listed, a second check for one item is left out, and the checklist's optional fields are read from the members the shuttle reader keeps as unknown. The checklist reader stays for the generic profiles and checklist-format files until the program format carries the optional fields (M13 exit).
  - (b) Rewrite the generic profiles in the program format now and retire the checklist reader at once.
  - (c) Keep reading program profiles with the checklist reader.
- Recommendation: (a). It reads every program profile through the one model of Q-TAPEOUT-27, keeps the generic profiles' optional fields, and leaves the last step (the shuttle format's optional fields) to the M13 exit as Q-TAPEOUT-65 planned.
- Implemented: (a) (`profile/program.{hpp,cpp}`: `from_program_profile`, `parse_program_profile`, `is_program_profile_text`, `find_builtin_program_profile`, `builtin_program_profile_ids`; `parse_profile` routes program files; `resolve_profile` and `signoff profiles` list the program ids after the generic ones).
- Resolution: approved 2026-12-17 with (a): "Checklist profiles" gains the scenario "Program profile by id"; tests `tests/unit/tapeout/signoff/profile/program_test.cpp` (every built-in program profile maps and validates; the Tiny Tapeout and wafer.space mappings; a program file with the optional fields; refusals) and the TAPEOUT-SIGNOFF-04 and -15 replays in `tests/unit/tapeout/signoff/cli/signoff_cli_test.cpp`. Native: no magic-compat mode is read.

### Q-TAPEOUT-321: The result an item shows when waivers cover all its failures
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-signoff` round 3 (REPORT, 12.2).
- Finding: "Checklist model" lists `waived` as a result and TAPEOUT-SIGNOFF-15's oracle expects `waived` after a marker waiver, but `results.json` and `results.md` showed `fail` with a `waived` flag; the reports did not show lapsed waivers at all ("Waiver store": "shown as lapsed in every report").
- Options:
  - (a) The reports show `waived` for a failing or warning item of a waivable item whose failures the waivers cover (`results.json` `result`, the `results.md` table; `results.xml` already passes it with a `waived` property), and keep what the run found as `evaluated_result`, which the reader takes back so that a later `signoff unwaive` restores the failure; every item lists its waivers with their state (`active`, `lapsed`) in `results.json`, `results.md` gains a Waivers table and `results.xml` a `lapsed_waivers` property.
  - (b) Keep `fail` with the flag.
- Recommendation: (a). It is the model's result and the case's oracle, and the stored runs stay re-evaluable.
- Implemented: (a) (`report/results_json.cpp`, `report/results_text.cpp` `reported_result`; `waivers/waivers.cpp` `WaiverEvaluation::items`).
- Resolution: approved 2026-12-17 with (a): "Waiver store" gains the scenario "Lapsed waiver in the reports"; tests `tests/unit/tapeout/signoff/waivers/waivers_test.cpp` "reports list lapsed waivers as well as covered ones", "an item covered by waivers reads waived in the reports and reads back as evaluated". Native.

### Q-TAPEOUT-322: The seal ring provider over `find_seal_ring`
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-signoff` round 3 (INTEGRATION 18.1).
- Finding: `tapeout::sealring::place::find_seal_ring` (on main) recognises a recipe top cell placed by the top cell on a loaded layout and gives its outer and inner rectangles, but not the gf180mcu `GUARD_RING_MK` 167/5 marker or the profile's own cell names, which the record-based rule of Q-TAPEOUT-42/-64 recognises.
- Options:
  - (a) `SealRingQueryProvider` asks `find_seal_ring` on the sign-off session's read-back (opened only when the profile requires a seal ring); a ring it finds passes with its recipe and instance (the "seal ring found" note TAPEOUT-SIGNOFF-143) and the outer and inner rectangles as markers; otherwise, and without a session, the record rule decides, so the provider never recognises less than the fallback. Registered by `signoff run` and `hefesto-cli --signoff`.
  - (b) The provider decides alone (the 167/5 marker and profile cells would fail).
- Recommendation: (a).
- Implemented: (a) (`providers/tapeout_providers.cpp`).
- Resolution: approved 2026-12-17 with (a): "Density, fill and seal ring items" gains the scenario "Seal ring found by the seal ring query"; tests `tests/unit/tapeout/signoff/session/engine_test.cpp` "the seal ring adapter finds a recipe ring with find_seal_ring on the read-back", "the seal ring adapter falls back to the records without a session or a recipe ring". Native.

### Q-TAPEOUT-323: The density provider over the fill change's density check
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-signoff` round 3 (INTEGRATION 18.1).
- Finding: `tapeout::fill::check` (on main) runs a density rule set on a loaded layout; the checklist's density item was `not-run` without a provider. A layout under the 700 um density grid of sky130 stops the check (TAPEOUT-DENSITY-001): with magic-compat OFF before measuring, ON after measuring the tiles, with the note in the report (Q-TAPEOUT-247).
- Options:
  - (a) `DensityCheckProvider` runs the PDK's default rule set (`fill::default_rule_set` of the catalog with the pinned PDK's pack) on the read-back: `pass` when the report passes, else the item's failure result, one TAPEOUT-DENSITY-005 message and the failing windows (markers) per failing rule, the report's notes kept; the density reports of Q-TAPEOUT-50 are written into the item's evidence folder. No rule set, no session, a stopped check, or a too-small layout make the item `not-run` with the reason under the density check's own code (TAPEOUT-DENSITY-001, -011, ...) in both modes. Registered by `signoff run` and `hefesto-cli --signoff`.
  - (b) Leave the density item `not-run` until the fill change registers its own provider.
- Recommendation: (a). The item gives the check's verdict wherever the check can run.
- Implemented: (a) (`providers/tapeout_providers.cpp` `DensityCheckProvider`, `density_item_outcome`).
- Resolution: approved 2026-12-17 with (a): "Density, fill and seal ring items" gains the scenario "Density by the density check"; tests `tests/unit/tapeout/signoff/session/engine_test.cpp` "the density adapter runs the PDK's rule set and reports why it could not" (both modes), "the density outcome fails on a failing blocking rule and lists its windows". "Density provider missing" still holds for a run without the provider (a host that does not register it).

### Q-TAPEOUT-324: How Window > Sign-off and the DRC panel's Sign-off row open the panel
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-signoff` round 3 (SHELL, 16.2).
- Finding: design D15 says every panel action goes through the `signoff` command, but opening the panel had no command, and the menu and the DRC row would need hooks in the main window.
- Options:
  - (a) A tenth subcommand, `signoff panel`, opens the host's Sign-off panel through `SignoffHost::open_panel`; hosts without a panel (hefesto-cli, headless scripts) answer PLATFORM-UNSUPPORTED-001. Window > Sign-off runs it as its menu script and the DRC row runs it through the console.
  - (b) A desktop-only menu word intercepted by the main window.
- Recommendation: (a). The console logs the action, scripts can open the panel, and the menu and the row need no main-window hook.
- Implemented: (a) (`cmd/command.cpp` `panel_sub`; `src/shell/desktop/src/signoff_menu.*`, `drc_panel.cpp` Sign-off row, `signoff_tool_runner.hpp` `DesktopSignoffHost::set_open_panel`).
- Resolution: approved 2026-12-17 with (a): "Sign-off command and headless mode" lists `panel`; "Sign-off panel" gains the scenario "Open the panel from the menu"; tests `tests/unit/tapeout/signoff/cmd/command_test.cpp` "signoff panel opens the host's Sign-off panel or says the host has none" (both modes), `tests/unit/shell/signoff_shell_test.cpp` "Window > Sign-off opens the panel through signoff panel".

### Q-TAPEOUT-325: TAPEOUT-SIGNOFF-15's DRC marker that Magic does not report
- Kind: divergence
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-signoff` round 3 (12.2 replay).
- Finding: TAPEOUT-SIGNOFF-15's hand oracle expects one Magic DRC marker on a 0.10 um met1 strap at x = 20 um. Magic does not report a strap at that place: the captured Magic report of TAPEOUT-SIGNOFF-09 (the same tile with straps at 20, 30 and 40 um) lists only the straps at 30 and 40 um, and Hefesto's Magic DRC, which replays that report byte for byte, finds no error on -15's file either (also with the strap alone at 30 um). The case cannot reach its `waived` and `lapsed` states as authored.
- Options:
  - (a) Keep Magic's behaviour (Hefesto copies it in both modes, as -09 shows); the replay runs the waiver steps on -09's tile (all three straps; both markers waived, then all moved by 5 nm) and checks the case's own file for the DRC verdict and the Tiny Tapeout refusal; GOLDEN regenerates -15 with -09's straps in `signoff_cases.py`.
  - (b) Change the oracle to `pass` and drop the waiver steps.
- Recommendation: (a). The waiver lapse stays tested end to end through the real Magic DRC item.
- Implemented: (a) in the replay test; the case regeneration is GOLDEN's (open item).
- Resolution: approved 2026-12-17 with (a): test `tests/unit/tapeout/signoff/cli/signoff_cli_test.cpp` "TAPEOUT-SIGNOFF-15 replay: a waiver lapses and a Tiny Tapeout boundary waiver is refused".

### Q-TAPEOUT-326: The Sign-off panel as a secondary window until the main-window wiring
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-signoff` round 3 (SHELL, 16.2).
- Finding: "Sign-off panel" asks for a dockable panel; docking goes through the main window's panel host, which this workstream does not own, and the main window must construct the panel and call its per-frame sync.
- Options:
  - (a) The panel opens as a secondary window (as the Digital menu's screens) built from the raven_ui wrappers over the toolkit-free `SignoffPanelSession`; the main window constructs it, syncs it each frame and tears it down (an INTEGRATION edit of `main_window.hpp` and `m4_window.cpp`, listed in the round's open items); docking into the side panels follows in round 4.
  - (b) Wait for the main-window edits before building the panel.
- Recommendation: (a).
- Implemented: (a) (`src/shell/desktop/src/signoff_panel.{hpp,cpp}`).
- Resolution: approved 2026-12-17 with (a); "Sign-off panel" stays as written (dockable at the exit, 18.3).

### Q-TAPEOUT-327: Device-class pin lists in the LVS JSON file
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-signoff` round 3 (10.2, the TAPEOUT-SIGNOFF-14 replay).
- Finding: netgen's `-json` file, and Hefesto's `lvs -json`, which writes the same format, start with one object per device class holding only its `pins` comparison (`{"pins": [["1","2","3","4"], ["1","2","3","4"]]}`), then the circuit pairs. The checklist's reader required a `name` pair in every object and refused such a file (TAPEOUT-SIGNOFF-404), so the LVS item of a real run was `not-run`.
- Options:
  - (a) An object with only `pins` carries no pair: equal pins are skipped; unequal pins are a problem of the run ("(device pins): pins differ"), so the item fails. Any other object without a `name` pair is still refused.
  - (b) Skip every object without a name.
- Recommendation: (a). It reads the reference format and still fails a run whose device pins differ.
- Implemented: (a) (`providers/providers.cpp` `read_lvs_json`, `pins_only`).
- Resolution: approved 2026-12-17 with (a): "LVS item" gains the scenario "LVS file with device pin lists"; test `tests/unit/tapeout/signoff/providers/providers_test.cpp` "TAPEOUT-SIGNOFF-14 replay: the LVS JSON of netgen and of lvs give the one mismatching pair" (fails without the fix). Native.

<!-- Q-TAPEOUT-330..339: m13-tapeout-shuttle round 3 -->

### Q-TAPEOUT-330: Program checks run as sign-off checklist items
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (INTEGRATION, task 11.1).
- Finding: the shuttle profiles name each check by the program's id (`pin-check`, `check-size`, `topcell-check`, `klayout-feol`), while the sign-off checklist (`m13-tapeout-signoff`) evaluates items by its own stable ids (`pins`, `boundary`, `top-cell`, `klayout:<deck>`) and reports results the shuttle model has no word for (`warning`, `not-applicable`). The SignoffPort adapter needs a rule for both.
- Options:
  - (a) A check with a KLayout deck runs as `klayout:<id>`; a check whose id is a checklist id keeps it; a fixed table maps the program's structural ids to the checklist item with the same semantics (`topcell-check`/`check-top-level` -> `top-cell`, `boundary-check`/`check-size` -> `boundary`, `layer-check` -> `layers`, `cell-name-check`/`illegal-cellname-check` -> `cell-names`, `pin-check` -> `pins`, `power-pin-check` -> `power-pins`, `zero-area-polygons` -> `zero-area`, `seal-ring-present` -> `seal-ring`, `fillers-included` -> `fill`, `klayout-offgrid` without a deck -> `off-grid`); any other check keeps its id and is `not-run`. `warning` and `not-applicable` are `pass` with a message; `ready` is the checklist's own readiness of a complete run. Both modes.
  - (b) Only exact ids; every program-named check stays `not-run`.
- Recommendation: (a). The structural checks Hefesto evaluates natively then show their real result under the program's name, as "Reproduced program prechecks" asks; the program's CI still runs its own check.
- Implemented: (a) (`tapeout/shuttle/ports/signoff_adapter.cpp` `checklist_item_id`, `to_checklist_profile`, `ChecklistSignoffPort`).
- Resolution: approved 2026-12-17 with (a): scenario "Checklist items under the program's names" in "Reproduced program prechecks"; tests `tests/unit/tapeout/shuttle/ports/adapters_test.cpp` "program check ids run as checklist items", "every built-in profile is a valid checklist profile", "the checklist adapter runs the checklist on the written GDS" and "the checklist adapter reports a failing structural check" (both modes).

### Q-TAPEOUT-331: Where shuttle export's sign-off run folder goes
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (INTEGRATION, task 11.1).
- Finding: the checklist writes a run folder (reports, evidence) under an output base. Inside the package folder it would be shipped to the program and read by its precheck; the port request carried no base.
- Options:
  - (a) `SignoffRequest::report_base` (additive): `<project>/signoff` (the checklist's own default folder) when the export has a project, else `<folder>.signoff` beside the package folder; never inside the package. Both modes.
  - (b) A temporary folder, removed after the export.
- Recommendation: (a). The reports stay with the project, where `signoff status` and the Checks step find them.
- Implemented: (a) (`package/export.cpp` `signoff_base`, `ports/signoff_port.hpp`). Review fix (2026-12-21): the checklist adapter no longer falls back to the fixed, shared `/tmp/hefesto-shuttle-signoff` when no report folder is given; it refuses the run (TAPEOUT-SHUTTLE-003; test `ports/adapters_test.cpp` "the checklist adapter needs a report folder"). The adapter also reads the package and writes the run folder through the session's file system (`ctx.services().files`, so a sandboxed, redirected or in-memory session keeps its files there) instead of a fresh `LocalFileSystem`; the local disk only without a session (test `ports/adapters_test.cpp` "the checklist adapter runs on the session's file system").
- Resolution: approved 2026-12-17 with (a): scenario "Sign-off reports outside the package" in "Submission readiness summary"; tests `tests/unit/tapeout/shuttle/cmd/shuttle_command_test.cpp` "shuttle export writes the package and returns its summary" and `adapters_test.cpp` "the checklist adapter runs the checklist on the written GDS" (both modes).

### Q-TAPEOUT-332: Port adapters on main and existing seal-ring and fill cells
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (INTEGRATION, task 11.1).
- Finding: on origin/main the sign-off run API (`tapeout/signoff/run`) and the seal-ring placement (`tapeout/sealring/place::seal_into`) are available; the native gf180mcu ring generator still answers CORE-NOTIMPL-011 (m13-tapeout-sealring task 7.1) and the fill generation lands in parallel this round. With an available seal-ring port, assembly placed a second ring around a design that already holds one.
- Options:
  - (a) The sign-off checklist adapter is the default sign-off port (CLI and command); the seal-ring adapter serves the command's session where the technology's ring generator runs (sky130 and ihp-sg13g2 with the PDK's `libs.tech/magic`), and is unavailable for gf180mcu until its generator lands; FillPort stays the stub, which can never make a package ready. A cell matching the profile's `seal_ring_cell` or `fill_cell` patterns passes its step even when the port is available. Both modes.
  - (b) Keep every stub until all three adapters can land together.
- Recommendation: (a). Packages get real sign-off results and generated rings now; the existing-cell rule keeps a user's own ring.
- Implemented: (a) (`ports/session_ports.cpp`, `ports/sealring_adapter.cpp`, `package/views/assemble.cpp` `plan_steps`). Review fix (2026-12-21): the port's ring files go to a folder of its own, `<project>/.hefesto/cache/shuttle-sealring/run-<random>`, made by `platform::FileSystem::create_private_directory` (one exclusive mkdir with mode 0700 on the local disk, as mkdtemp makes) and removed with its files when the export ends, instead of the fixed `/tmp/hefesto-shuttle-sealring/<top>` that another user could create first and that two exports of one top shared (tests `ports/adapters_test.cpp` "Seal ring placed by the session port", "Two seal-ring ports never share a ring folder"; `tests/unit/platform/file_system_test.cpp` "a private folder is new per call and only its owner opens it").
- Resolution: approved 2026-12-17 with (a): scenarios "Seal ring placed by the session port" and "Existing seal ring with an available port" in "Final layout assembly"; tests `adapters_test.cpp` "Seal ring placed by the session port", "an existing seal ring passes the step with an available port" (regression), "a gf180mcu session's seal-ring port is available" (round-3 integration: the native gf180mcu generator landed, so the gf180mcu port is available as (a) says), `ports_test.cpp` "the stub ports are unavailable and the default ports are the stubs". Amended for the fill step by Q-TAPEOUT-343 (2026-12-31).

### Q-TAPEOUT-333: File > "Export for Shuttle…" before the wizard window is wired
- Kind: platform
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (SHELL, tasks 10.2, 10.3).
- Finding: the wizard's view model landed (task 10.2), but the main window's menu dispatch (`m4_window.cpp`, outside this change's files) does not open a wizard window yet, and a menu item's script that the window does not handle runs as Tcl.
- Options:
  - (a) Add the item after "Export Image…" with the script `hefesto::export_shuttle`, shown disabled with a tooltip ("the wizard window is not wired in this build; use the shuttle command") until the dispatch opens the wizard; `add_export_shuttle_item(view, true)` enables it then.
  - (b) Leave the item out until the window lands.
  - (c) Add it enabled (its sentinel would run as an unknown Tcl command).
- Recommendation: (a). The menu shows where the feature lives without running anything wrong.
- Implemented: (a) (`src/shell/desktop/src/shuttle_wizard_model.cpp` `add_export_shuttle_item`, one call in `menu_bar_model.cpp`).
- Resolution: approved 2026-12-17 with (a): scenario "Menu entry before the wizard window" in "Export for Shuttle wizard"; test `tests/unit/shell/shuttle_wizard_model_test.cpp` "File > Export for Shuttle… follows Export Image…". No magic-compat difference (a native menu).

### Q-TAPEOUT-334: Types of `shuttle metadata set` values in `info.yaml`
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (SHELL, task 10.2; found by the wizard's metadata form).
- Finding: `shuttle metadata <profile> <folder> set project.uses_vapwr true` wrote `uses_vapwr: "true"`, a string. PyYAML (and so tt-support-tools) and `tt::validate` read it as a string, not a boolean, so the VAPWR rule never fired; integers such as `analog_pins` had the same problem.
- Options:
  - (a) `yaml::typed_scalar`: a value replacing a quoted scalar stays a string; otherwise `true`/`false` are written as plain booleans and a decimal integer (optional `-`, at most 18 digits) as a plain integer; anything else a double-quoted string. Both modes.
  - (b) A type argument on `shuttle metadata set`.
- Recommendation: (a). It writes what a person editing the file would, keeps quoted fields quoted, and needs no new argument.
- Implemented: (a) (`meta/yaml/document.cpp` `typed_scalar`; `cmd/commands.cpp` `yaml_set`; the wizard's metadata form; `package/export_files.cpp` for `shuttle export -set`). Review fix (2026-12-21), within (a): the existing value's type is kept, so a value replacing a plain string stays a string, a boolean or integer is typed only when it replaces one of its kind (or a new key, or a null), and an integer is one written without leading zeros ("007" stays text); `shuttle export -set` uses the same rule instead of its own.
- Resolution: approved 2026-12-17 with (a): scenarios "Typed metadata values" and "Metadata values keep their field's type" in "Tiny Tapeout metadata"; regression tests `tests/unit/tapeout/shuttle/cmd/shuttle_command_test.cpp` "shuttle metadata set keeps booleans and integers plain" and "shuttle metadata set keeps a field's type" (both modes).

### Q-TAPEOUT-335: What the weekly shuttle-drift job reports
- Kind: platform
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (INTEGRATION, task 11.3).
- Finding: Q-TAPEOUT-21 asks for an informative weekly job; it does not say which facts it compares, whether a change fails it, or how a change to the job itself is checked.
- Options:
  - (a) `tools/golden/shuttle_drift.py` reads tt-support-tools, cf-precheck, gf180mcu-precheck and Open-Silicon-MPW at their heads (blob-less clones; files read as data, no program code run) and compares with the `[program_tools.*]` pins: tile tables, pin-template names, the precheck check list and `yaml_version` (tt-support-tools), `ALL_CHECKS` (cf-precheck), `precheck.py` (gf180mcu-precheck), the IP categories, the `info.json` keys and the TRL templates (Open-Silicon-MPW), plus the changed files under those paths. A change never fails the job; an unreadable repository does. Weekly, on dispatch, and on a push that changes the job or its script.
  - (b) Fail the job on any change.
- Recommendation: (a). Drift is work for the re-verification of task 13.1, not a broken build.
- Implemented: (a) (`.github/workflows/shuttle-drift.yml`, `tools/golden/shuttle_drift.py`).
- Resolution: approved 2026-12-17 with (a): scenario "Weekly drift report" in "Program sources and verification"; runs 50028713145 (push) and 50029804021 (dispatch). The first report lists the tt-support-tools precheck check list as changed (19 -> 24 entries at head a329b99e), for task 13.1.

### Q-TAPEOUT-336: Catalog profile source without a `programs` index
- Kind: platform
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (PROFILE, task 11.2).
- Finding: Q-TAPEOUT-22 plans `CatalogProfileSource` "once the catalog has a `programs` index". On origin/main the PDK catalog (`hefesto/pdk/`) has no `programs` field or index.
- Options:
  - (a) Record the catalog source as a later item: the registry keeps `ProfileOrigin::catalog` and its precedence (project > catalog > built-in); the adapter is written with the catalog change that adds the additive optional `programs` field, with a signed-catalog fixture.
  - (b) Add the `programs` field to the catalog in this change.
- Recommendation: (a). The catalog schema belongs to the PDK capability; adding a field from this change would edit another capability's files.
- Implemented: (a) (no code; task 11.2 left open with this row).
- Resolution: approved 2026-12-17 with (a): no behaviour change, so no scenario or test; open item for the PDK catalog owner.

### Q-TAPEOUT-337: Where gf180mcu-precheck runs in the capture image
- Kind: platform
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (GOLDEN, task 8.6).
- Finding: gf180mcu-precheck @ `9b4e7dab` imports LibreLane (`from librelane.flows ...`) and runs its steps; a Python virtual environment as in Q-TAPEOUT-101 cannot hold it, while LibreLane is already pinned for the digital fixtures (`pins.toml` `[tools.librelane]`, run as its official image).
- Options:
  - (a) Run gf180mcu-precheck inside the pinned LibreLane image in the shuttle-validate job (a later round, with the wafer.space captures of TAPEOUT-SHUTTLE-11 and -12); until then its verdicts are `not-run` with the reason.
  - (b) Install LibreLane into the capture image.
- Recommendation: (a). One LibreLane pin and image serve both changes, and the capture image stays small.
- Implemented: not yet (later round); `shuttle_validate.py` reports `not-run` for `waferspace`.
- Resolution: approved 2026-12-17 with (a); no Hefesto behaviour changes, so no scenario or test.

### Q-TAPEOUT-338: Peak-memory reference of the ChipFoundry export workload
- Kind: ambiguity
- Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (PERF, task 12.1).
- Finding: design D15 sets the ChipFoundry wrapper export's peak RSS at most 1.2 × that of `gds write` alone. The package also holds the LEF and DEF of the top, and those writers flatten a 500 000-rectangle top: on this Mac (debug build) `gds write` alone peaked at 128 MB, the three writes in one session at 272 MB and the export at 309 MB. No export that writes the required LEF and DEF can meet the D15 figure.
- Options:
  - (a) Compare the export's peak RSS with that of `gds write`, `lef write` and `def write` of the same top in one session, at most 1.2 ×; report the ratio to `gds write` alone for information.
  - (b) Keep the D15 figure and leave the gate failing.
- Recommendation: (a). It bounds what the export adds over the views it must write, which is what D15 means to catch.
- Implemented: (a) (`bench/shuttle/shuttle_gate.py` `rss_check`; `hefesto-performance` "Shuttle export throughput").
- Resolution: approved 2026-12-17 with (a): the requirement text and scenario "Wrapper export memory" of `hefesto-performance` say so; test `bench/shuttle/tests/test_shuttle_bench.py` "test_rss_above_1_2_times_the_views_fails".

### Q-TAPEOUT-339: What the shuttle export's instruction gate counts
- Kind: ambiguity
- Status: approved 2026-12-18, the day it was raised (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option). Raised by `m13-tapeout-shuttle` round 3 (PERF, task 12.1), 2026-12-18.
- Finding: design D15 sets the Tiny Tapeout tile target "with the stub sign-off port"; the `hefesto-performance` text says "with the build's default ports". Since round 3 the default sign-off port is the checklist adapter (Q-TAPEOUT-332), whose run (m13-tapeout-signoff's code) cost 283 M instructions on the runner against 515 M for the tile's views (perf run 50245591219). Without it (runs 50279194556, 50285976396) the tile export is 1.41 × the views and the ChipFoundry wrapper 1.18 ×. Most of the rest is the manifest hash: `pdk::Sha256` takes about 70 instructions per byte (hash workload, run 50285976396), so hashing the 19.6 MB of the wrapper's LEF and DEF alone adds 14 % to its views; the tile adds about 150 M for hashing and 45 M for the validation scan of its GDS.
- Options:
  - (a) Count the export as D15 states it, with the stub sign-off port: callgrind leaves out the checklist adapter's `run` (`--toggle-collect`). The 1.10 × ratio is kept and still counts the manifest hash and the validation scan. The gate fails until `pdk::Sha256` is accelerated (a full-block fast path and SHA-NI / ARMv8 SHA-2 instructions with the portable code as fallback; outside this change, an open item for the `pdk` area) and the tile's remaining overhead is measured again; no baseline is recorded before the ratios are met.
  - (b) Count the checklist run as well (the "default ports" text) and keep 1.10 ×.
  - (c) Raise the ratios to what the current code measures (1.45 × and 1.20 ×).
- Recommendation: (a). The gate bounds what the shuttle export adds to the views it must write; the checklist run is the sign-off change's cost and its own requirement covers it. (c) would weaken a target that the measurements show is reachable once the hash is fast, and recording a baseline now would replace the ratio with today's numbers.
- Implemented: (a) (`bench/shuttle/shuttle_bench.py` `SIGNOFF_TOGGLE`; `shuttle_gate.py` fails a workload with no instruction count; `hefesto-performance` "Shuttle export throughput" says the stub sign-off port). In this round: the layout hashed once (the sign-off request reuses the manifest hash), package files read in one read, the validation scan reads 1 MiB blocks (tile: 746 M to 724 M; hash workload 88 to 72 instructions per byte).
- Resolution: approved 2026-12-18 with (a): the requirement text and scenario "Tile export against the views" of `hefesto-performance` name the stub sign-off port; tests `bench/shuttle/tests/test_shuttle_bench.py` "test_signoff_toggle_keeps_collection_on" and "test_views_counted_as_nothing_fails". Both modes (the bench measures the default mode; magic-compat does not change the export path).

<!-- Q-TAPEOUT-340: m13-tapeout-shuttle round 3, D15 gate decision (2026-12-23) -->

### Q-TAPEOUT-340: The manifest hash in the shuttle export's instruction ratio
- Kind: ambiguity
- Status: approved 2026-12-23 by the user (Option 1 of the D15 gate decision). Raised by `m13-tapeout-shuttle` round 3 (PERF, task 12.1), 2026-12-22.
- Finding: under Q-TAPEOUT-339 the tile export's callgrind count includes the manifest hash. Callgrind runs the guest on a CPU model without the SHA extensions, so the hash takes the AVX + BMI2 form at about 34 instructions per byte (`src/core/src/pdk/sha256_blocks.cpp`, the `hash` workload), whatever the export does. The tile's views cost 510 M instructions, so 1.10 × leaves 51 M for everything the export adds; hashing its 2.15 MB of GDS and LEF alone takes at least 52 M (a scalar SHA-256 round is about 24 instructions; no portable form fits). Perf runs 50982283151 to 51245679214: tile 1.192 to 1.197 × (fail), wrapper 1.076 × (pass).
- Options:
  - (1) Leave the manifest hash out of both export ratios (callgrind `--toggle-collect` on the shuttle writer's `sha256_hex`, kept out of line) and gate hashing by its own throughput: the `hash` workload (200 MB copied and hashed into `MANIFEST.sha256`) at 300 MB/s or more on the M3 Pro, as before, and at 250 MB/s or more on the CI runner (newly gated there). The 1.10 × ratios, the workloads and the baselines are unchanged.
  - (2) Raise the tile ratio to what the hash needs (about 1.20 ×).
  - (3) Keep the gate failing until a cheaper hash exists under callgrind.
- Recommendation: (1). The ratio then bounds what the export adds besides hashing, a cost fixed by the bytes written; the hash keeps a gate of its own, measured where it is real (wall time with the CPU's SHA-256 forms) instead of on callgrind's CPU model.
- Runner floor: the `hash` workload on ubuntu-24.04 measured 510 to 903 MB/s over the six perf runs of the current hash code (50947956011, 50982283151, 51012799026, 51042639135, 51157902124, 51245679214; best of three, op minus base). The floor of 250 MB/s is about half the slowest: runner-to-runner spread passes, a hashing path twice as slow fails.
- Implemented: (1) (`bench/shuttle/shuttle_bench.py` `HASH_TOGGLE`; `shuttle_gate.py` `MACHINE_FLOORS`; `[[gnu::noinline]]` on `sha256_hex` in `src/core/src/tapeout/shuttle/package/fs/atomic_writer.cpp`). Should the toggle stop matching, the hash is counted again and the ratio only gets stricter.
- Resolution: approved 2026-12-23 by the user with Option 1: the requirement text and scenarios "Sign-off checklist run and manifest hash left out of the export count" and "Manifest hashing on the runner" of `hefesto-performance` "Shuttle export throughput"; design D15; tests `bench/shuttle/tests/test_shuttle_bench.py` "test_hash_toggle_names_only_the_shuttle_writer_hash", "test_callgrind_runs_with_the_toggles", "test_hash_floor_gates_the_runner", "test_hash_floor_is_the_runners_only", "test_export_ratio_unchanged". Both modes (magic-compat does not change the export path).

<!-- Q-TAPEOUT-341 to 346: m13 tapeout round 4 (lane A), 2026-12-31 and 2027-01-01 -->

### Q-TAPEOUT-341: A density exactly at its bound
- Kind: compatibility
- Status: approved 2026-12-31 (user, relayed by the coordinator: follow the recommendation). Raised by `m13-tapeout-fill` round 4 (RULES, task 6.4).
- Finding: "Density rule sets" says a rule fails when the value is strictly outside its bounds. The captured IHP deck run of TAPEOUT-FILL-DEN-07 reports M1Fil.k for a window whose density is exactly its maximum (0.75), so the deck treats the bound itself as a violation there. This is the last known difference of that case after Q-TAPEOUT-248.
- Options:
  - (a) Keep the inclusive bound for every rule; TAPEOUT-FILL-DEN-07 records the equality windows as a decided deviation.
  - (b) A per-rule field in the data file (`"exclusive": true`, optional, default false) set for the IHP rules whose deck text compares with "not less than" / "not greater than"; both modes.
  - (c) Exclusive bounds for every rule set.
- Recommendation: (b). The deck is the program's verdict, and only a layout exactly at the bound is affected; the other PDKs' decks have not shown this. (a) lets Hefesto pass a window that the deck fails.
- Implemented: (b): `DensityRule::exclusive` (`recipe/recipe.hpp`, `recipe/parse.cpp`), `within_bounds` (`density/rules.cpp`). The flag is set for the 12 IHP window rules (AFil.g2, AFil.g3, M1Fil to M5Fil `.h` and `.k`) and for no other rule. Evidence: `density.drc` at 5e6d592e selects the failing windows of all of them with one function and the closed ranges `0.0..min` and `max..1.0`; the captured report of TAPEOUT-FILL-DEN-07 shows that function including both ends of a range (M1Fil.k, range 0.75..1.0, fails windows at exactly 0.75 and at exactly 1.0). The other 11 rules have no captured value at their own bound. The deck's global rules compare with `<` and `>`, so they keep the inclusive bound. Nothing is known about the decks of the other PDKs at a bound.
- Resolution: approved 2026-12-31 with (b), both modes: "Density rule sets" amended, scenario "Value at an exclusive bound"; tests `density/rules_test.cpp` (same name), `density/check_test.cpp` "Window at an exclusive bound, end to end", `recipe_builtin_test.cpp` "only the IHP window rules have exclusive bounds", `recipe_parse_test.cpp` "a rule's exclusive flag is optional and needs a bound".

### Q-TAPEOUT-342: Details of the native fill lattice
- Kind: ambiguity
- Status: approved 2026-12-31 (user, relayed by the coordinator: follow the recommendation). Raised by `m13-tapeout-fill` round 4 (NATIVE, tasks 8.1, 8.2).
- Finding: "Native fill for KLayout-only PDKs" fixes the rules to satisfy, the window order and the target, but not where the lattice starts, how a layer whose rule refers to another fill layer is aligned, which geometry gf180mcu uses, or what bounds the work of a large die.
- Options:
  - (a) As built. The lattice starts at the lower-left corner of the fill region with half a space of margin, so each shape is centred in its pitch square. A layer may name an earlier layer of the same pitch (`on`), and is then placed only where that layer has a shape (gf180mcu Poly2 on COMP). Keep-outs of the deck are data (`keepouts`, at most 64 per layer). The gf180mcu geometry is the design manual's (13.1 to 13.3), not the `metfill` style's. At most 2^28 lattice sites per layer, then `TAPEOUT-FILLGEN-003`. At most 100 `TAPEOUT-FILLGEN-007` notes per layer, then one summary note.
  - (b) As (a), but a lattice per window, shifted to fit more shapes in crowded windows.
- Recommendation: (a). One lattice per layer cannot break fill-to-fill spacing at a window edge, and its result does not depend on the window order. Known limits of (a): the gf180mcu rule GFil.j (0.18 µm end cap) is not met by square Poly2 on square COMP; the gf180mcu global minimum can stay short where whole windows are blocked, and is then reported; the gf180mcu top-metal fill (53/x, MT.3) is not generated; no margin to `prBoundary` is kept beyond the deck's own rules.
- Implemented: (a) (`src/core/src/tapeout/fill/native/`, `assets/tapeout/fill/{ihp,gf180mcu}.json`). The KLayout verdict on the output (TAPEOUT-FILL-07, -10) has not been captured, so "satisfies the deck" is unproven.
- Resolution: approved 2026-12-31 with (a), as built. The missing gf180mcu top-metal fill (53/x, MT.3) is not accepted as final: it is the open task 8.3 of `m13-tapeout-fill`.

### Q-TAPEOUT-343: Standard-cell fillers and stale fill pass the shuttle fill step
- Kind: ambiguity
- Status: approved 2026-12-31 (user, relayed by the coordinator: follow the recommendation). Raised by `m13-tapeout-shuttle` round 4 (INTEGRATION, task 11.1).
- Finding: a cell matching the profile's `fill_cell` patterns passes the fill step (Q-TAPEOUT-332). The patterns `*fill*` / `*FILL*` also match standard-cell fillers (`gf180mcu_fd_sc_mcu7t5v0__fill_1`), so a digital design never gets metal fill from the export although the port can now make it. A stale fill cell of the design passes the same way, while "Final layout assembly" says "regenerated if stale".
- Options:
  - (a) When the fill port is available, only the design's own fill cell counts (`<design>_fill`, `<design>_fill_pattern`, or a direct child that matches the pattern and is not a leaf used more than once), and a stale one stops the export and names `fillgen run`. Without a port, the patterns decide as now.
  - (b) Keep the patterns; warn when the only matches are standard-cell fillers or the fill is stale.
  - (c) Keep as is.
- Recommendation: (a). It is what the step is for, and it never edits the user's cell.
- Implemented: (a): `has_own_fill` and `plan_fill` in `package/views/assemble.cpp`; `TAPEOUT-SHUTTLE-332` for a stale fill cell, in a draft export too. An array counts as more than one use. A fill cell without a stored digest (made outside Hefesto and named `<design>_fill` or `<design>_fill_pattern`) is stale by "Fill staleness", so it stops the export as well.
- Resolution: approved 2026-12-31 with (a); amends Q-TAPEOUT-332 for the fill step. Scenarios "Standard-cell fillers do not pass the fill step" and "Stale fill stops the export" in "Final layout assembly"; tests of the same names in `package/export_test.cpp`.

### Q-TAPEOUT-344: Fill freshness in `signoff run` of a file
- Kind: ambiguity
- Status: approved 2026-12-31 (user, relayed by the coordinator: follow the recommendation). Raised by `m13-tapeout-signoff` round 4 (PROVIDERS, task 18.1).
- Finding: `tapeout::fill::status()` compares a digest kept as a cell property, which a GDS file does not carry. A shuttle export knows the status of what it wrote; `signoff run <file>` and `hefesto-cli --signoff` do not, so their fill item stays a `warning` (freshness unknown), and a profile that blocks on fill is never `ready` that way without a waiver.
- Options:
  - (a) `gds write` records in the session the path, size and SHA-256 of its output and the fill status of the cell at that moment; `signoff run` uses it when the input has the same SHA-256. This also supplies the `ExportRecord` that `SignoffHost` already has a place for. A file from another session stays unknown.
  - (b) Write the digest into the GDS as a property. This changes the output bytes, so not with magic-compat ON.
  - (c) Leave it unknown.
- Recommendation: (a), with the hash taken only when the written cell has fill, so other writes cost nothing.
- Implemented: (a): `EditorState::written_layouts` (`fill/cell/written.{hpp,cpp}`, the 16 newest writes), filled by `gds write` (`gds/command/command.cpp`) after a successful write of a cell with fill; `WrittenFillProvider` uses it in `signoff run` and the desktop Sign-off panel. The record also holds the write's GDS-WRITE-007 messages, which the renamed-cell finding (Q-TAPEOUT-59) lists. A write of a cell without fill is not hashed, so that finding stays not-applicable for it. `hefesto-cli --signoff` starts a new session and stays unknown.
- Resolution: approved 2026-12-31 with (a), both modes; the stream is unchanged. Scenario "Fill status of a file this session wrote" in "Density, fill and seal ring items"; tests `signoff/providers/providers_test.cpp` "the fill item uses the record of the session's own gds write", `fill/sky130/flow_test.cpp` "gds write keeps the fill status of a layout with fill for the sign-off run".

### Q-TAPEOUT-345: The default PDK variant of a sign-off run when it is not installed
- Kind: ambiguity
- Status: approved 2026-12-31 (user, relayed by the coordinator: follow the recommendation). Raised by `m13-tapeout-signoff` round 4 (task 18.1, TAPEOUT-SIGNOFF-22 replay).
- Finding: Q-TAPEOUT-191 (approved) makes the default of `-pdk` the profile's first variant. `generic-gf180mcu` lists gf180mcuA first, so with only gf180mcuD installed, `signoff run` leaves Magic DRC and density `not-run` although a variant the profile allows is there. `hefesto-cli --signoff` has no `--pdk` option, so it cannot name the variant at all.
- Options:
  - (a) The first of the profile's variants that is installed, else the first one; the report names the variant used, as now. Add `--pdk <variant>` to `hefesto-cli --signoff`.
  - (b) Keep Q-TAPEOUT-191 and add only the `--pdk` option.
- Recommendation: (a). It changes nothing where the first variant is installed. A machine with every gf180mcu variant still gets gf180mcuA (three metals), so a five-metal design must name its variant in either option.
- Implemented: (a): `default_variant` (`signoff/cmd/run_command.cpp`), `--pdk` (`src/cli/options.cpp`, `signoff_mode.cpp`, which also prints the variant).
- Resolution: approved 2026-12-31 with (a); amends the default of Q-TAPEOUT-191. Scenario "Default PDK variant" in "Sign-off command and headless mode"; tests `signoff/cli/signoff_cli_test.cpp` (same name; the TAPEOUT-SIGNOFF-22 replay names no variant any more) and `cli_test.cpp` "hefesto-cli --signoff takes --pdk".

### Q-TAPEOUT-346: The sky130 fill of a session layout uses the legacy fill style
- Kind: magic-difference
- Status: approved 2027-01-01 (user: export the session as GDS and run the normal GDS fill on it). Raised by `m13-tapeout-fill` round 4 (SKYFILL), from TAPEOUT-FILL-08.
- Finding: a layout filled from the session (`fillgen run` without a layout, Q-TAPEOUT-313; with a layout that has unsaved edits, Q-TAPEOUT-317; the shuttle export) takes the `.mag` flow, whose technology is `sky130A.tech`. Its fill style writes x/28, although the recipe's `gds_layers` is `x99` (Q-TAPEOUT-9), and places other li1 fill. So one `chip.gds` gets other fill after an edit that touches no mask layer, such as `fillgen nofill add`. Measured on TAPEOUT-FILL-08 against the reference, outside the "no fill over" box: FOM, poly and met1 to met5 have the same rectangles on x/28 instead of x/99; li1 has 87 rectangles that the reference lacks and lacks 417 of the reference's. No shape touches the box, as Q-TAPEOUT-49 says.
- Options:
  - (a) When the named layout is a GDS file, or none is named and the top cell did not come from a `.mag` file, write the session's layout as GDS into the tile store and run the `-GDS.tech` flow on it. A `.mag` layout keeps the `.mag` flow.
  - (b) Keep the `.mag` flow and remap x/28 to x/99 when `gds_layers` is `x99`. The li1 fill still differs.
  - (c) Keep as is, and say in the report which layers were written.
- Recommendation: (a). The fill then depends on the layout and the recipe, not on whether the cell was edited.
- Implemented: (a), and wider where no layout is named: `export_stream` (`sky130/export.cpp`), chosen by `export_session` (`sky130/tiled.cpp`).
- Resolution: approved 2027-01-01. Every layout filled from the session is written as GDS into the tile store (default output style of the session's technology, in a private session) and filled as `generate_fill.py` fills a stream. That includes a top cell that came from a `.mag` file when no layout is named and on shuttle export: no reference script runs there, and the result goes to a stream whose layers the recipe and the program choose (option (a) as written kept the `.mag` flow for it). Only `fillgen run <layout>.mag` keeps `generate_fill_mag.py`'s flow, edited or not. "In-process execution on every platform" and "Fill and density commands" amended; amends Q-TAPEOUT-313. Test `flow_test.cpp` "A session layout is filled with the recipe's technology".
- Correction of the finding: the li1 difference of TAPEOUT-FILL-08 (87 rectangles more, 417 fewer) is not the style's and remains. `sky130A.tech` does not know the li1 fill blockage 67/10 that `chip.gds` carries, so `gds read` drops it with an error (GDS-READ-006), and the session's layout has no li1 blockage. The fill is right for that layout and for a stream exported from it; filling the file before it is read keeps the blockage. The case is now a documented deviation.

