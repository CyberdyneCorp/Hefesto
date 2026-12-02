# Open questions: TAPEOUT

Covers capabilities `hefesto-pdk-manager`, `tapeout-fill-and-density`, `tapeout-seal-ring`, `tapeout-signoff-checklist` and `tapeout-shuttle-packages`.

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
- Status: proposed 2026-11-30 (raised by M10 round 3 IROUTE; implemented as recommended)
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
- Status: proposed 2026-11-30 (raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: Q-LEGACY-45 assumed `-dRect 10 10 0 0` gives an inverted destination; but `irGetDestRect` passes the rectangle through `GeoTransRect(&EditToRootTransform, ...)`, which orders the corners, so Magic routes to the normalised rectangle.
- Evidence: irouter/irRoute.c:641-646, utils/geometry.c:205-240
- Options: replicate (normalise in both modes) | keep Q-LEGACY-45's ON wording (inverted rectangle)
- Recommendation: replicate: the rectangle is normalised in both modes, so the `-dRect` half of Q-LEGACY-45 has no ON/OFF difference. Test `an inverted -dRect is ordered in both modes`.

### Q-LEGACY-124: `*mzroute dumpEstimates` after a route
- Kind: quirk
- Status: proposed 2026-11-30 (raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: `MZClean` frees the estimate plane after every route, so `*mzroute dumpEstimates` prints `No estimate plane!` (LEG-MZ-13) unless `*iroute debug noclean true` was set, which skips `MZClean`; the dump names each tile by its address (`tile %p`).
- Evidence: irouter/irRoute.c:474-477, mzrouter/mzEstimate.c:1936-1955, :1979-2020; tests/golden/LEGACY/cases/LEG-MZ-13/expected/stdout.txt
- Options: replicate the plane lifetime and name tiles by their 1-based position (a memory address is not reproducible) | keep the plane after every route with magic-compat OFF
- Recommendation: keep Magic's lifetime in both modes (the plane is kept, `RunControls::keep_estimates`, only while `noclean` is set; without it Magic's two lines) and name each tile by its position in the plane's enumeration order (`tile 1`). Tests in tests/unit/route/diag/diag_test.cpp (ON: `No estimate plane!`; OFF with `noclean`: the tiles).

### Q-LEGACY-125: `*iroute parms` and `*mzroute parms` details
- Kind: quirk
- Status: proposed 2026-11-30 (raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: `mzPrintRT` prints a spacing for every type slot below TT_MAXTYPES, the unnamed ones as `(null)`; the bloat and effective-width values are recomputed by each route; `TxMore` waits for RETURN; `*mzroute plane` shows a `__BLOCK` cell's blockage plane and `dumpTags` walks the last route's tiles.
- Evidence: mzrouter/mzDebug.c:138-146, :227-260, :285-292; mzrouter/mzTestCmd.c; tests/golden/LEGACY/cases/LEG-MZ-31/expected/stdout.txt
- Options: list the defined types only, as Q-LEGACY-35 for `iroute spacings`; print the pager line without waiting; nothing to show for `plane`/`dumpTags` (the engine keeps no state between calls, design D4) | replicate
- Recommendation: the first option in both modes. LEG-MZ-31 is a documented deviation (its spacing lines only).

### Q-LEGACY-126: What `iroute route` coordinates Magic actually accepts
- Kind: ambiguity
- Status: proposed 2026-11-30 (raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: Q-LEGACY-45 said Magic rejects suffixed coordinates; `StrIsNumeric` only asks strtod to read a number at the start of the word, so `1um` or `4i` passes and `cmdParseCoord` converts the suffix (LEG-MZ-24 probes `-spoint 1um 1um` and gets `Can not use box for dest:  No Box.`). Only words strtod cannot start (`x`, `(2+3)`) are refused, and a word cmdParseCoord cannot read after its number is taken as 0 with a warning.
- Evidence: utils/strdup.c:154-165, irouter/irCommand.c:1545-1660, tests/golden/LEGACY/cases/LEG-MZ-24/expected/stderr.txt
- Options: keep Q-LEGACY-45 compat as Magic reads it: ON StrIsNumeric then cmdParseCoord; OFF the standard coordinate parser must read the whole word | treat ON as rejecting every suffix
- Recommendation: the first option; the spec scenario "Suffixed coordinates in both settings" is corrected (with ON `1um` is accepted, as LEG-MZ-24 shows). Tests `route coordinates with magic-compat on/off ...`.

### Q-LEGACY-127: The engine's `Zero length route!` with magic-compat OFF
- Kind: quirk
- Status: proposed 2026-11-30 (raised by M10 round 3 IROUTE; implemented as recommended)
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
