# Open Questions — RELIABILITY (electromigration and IR drop)

Capabilities: `reliability-em-rules`, `reliability-ir-drop`, `reliability-em-check`, `reliability-visualization`. Product decision: `docs/decisions/product.md#P-21`.

These capabilities are `native`. Magic has no EM or IR-drop analysis. The nearest Magic features are `extresist` (resistance networks, capability `extresist-*`) and the FastHenry export. "Evidence" therefore points at PDK documents.

The following sources were cloned read-only into the session scratchpad, and were neither built nor run:
- IHP-Open-PDK @ `5e6d592e4002946a4616f798c357f0f3c06cf3b6`, docs `ihp-sg13g2/libs.doc/doc/`
- gf180mcu-pdk @ `de3240d7529a6970437ac3344820aaae7839f215`
- skywater-pdk @ `7198cf647113f56041e02abf3eb623692820c5e1`
- open_pdks @ `c6df28c1fccb05c286aa0a15e9c4c7dcd8502607`

### Q-RELIABILITY-1: sky130 publishes no EM limits; no PDK publishes RMS or peak limits
- Kind: doc-mismatch
- Magic behavior: none.
- Evidence: skywater-pdk docs/rules/periphery-rules.rst rule (x.4): "Electrical DR cover layout guidelines for electromigration", flagged NC (not checked). No table of values exists anywhere in the public docs; a search of `docs/` for "electromigration", "current density" and "mA/um" finds only this line. open_pdks has no EM data for any PDK. IHP SG13G2 process spec §2.15 gives DC limits only. The gf180mcu design manual §14.2 gives average limits (unidirectional) and averaged-over-the-dominant-direction limits (bidirectional), but no RMS (Joule heating) or peak limits.
- Options: (a) ship sky130 with `status: unavailable` and no limits, and leave RMS and peak checks to user-supplied files (specified); (b) derive sky130 limits from the SkyWater/Google design documents that circulate unofficially, which is not allowed because they are not publicly licensed; (c) ask SkyWater, Efabless' successors and the open_pdks maintainers to publish an EM table.
- Recommendation: (a) plus (c). Hefesto must not invent limits. The EM panel explains the gap, and the rule-file format already supports RMS and peak metrics for when data appears.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a), as specified: sky130A and sky130B ship `status: unavailable` with no limits, and RMS and peak checks come only from user-supplied files. Part (c), asking SkyWater, Efabless' successors and the open_pdks maintainers to publish an EM table, needs outside people and stays open (Q-RELIABILITY-28).

### Q-RELIABILITY-2: IHP SG13G2 metric and temperature dependence
- Kind: ambiguity
- Magic behavior: none.
- Evidence: SG13G2_os_process_spec.pdf Rev 1.2 §2.15 "Maximum Current Densities (11 years @105°C)" and note A.v ("determined via electromigration measurements … less than 0.01% failure in 11 years of operation at 105°C").
- Questions: the table does not say whether the limits are for DC or average current, or how to treat AC or bidirectional currents. It gives no derating to other temperatures, and no Ea or n. It also gives no limit for poly-resistor heads beyond "limited by contacts, chapter 2.9", RPPD 1.2 mA/µm and RHIGH 0.6 mA/µm (these are resistor-body limits, not interconnect).
- Options: (a) treat the values as `avg`, direction `any`, a single point at 105 °C, unchanged below 105 °C and unchecked above (specified); (b) apply Black's equation with assumed Ea and n to extend above 105 °C; (c) ask IHP.
- Recommendation: (a) plus (c). Consider adding the poly-resistor body limits as a later rule kind (`resistor`), once device-level EM is in scope.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a), as specified: `avg`, direction `any`, a single point at 105 °C, no credit below and unchecked above. Part (c), asking IHP, stays open (Q-RELIABILITY-28). Poly-resistor body limits (a `resistor` rule kind) are not in M10.

### Q-RELIABILITY-3: gf180mcu reliability basis and temperature formula
- Kind: doc-mismatch
- Magic behavior: none.
- Evidence: gf180mcu-pdk docs/physical_verification/design_manual/drm_14_2.rst. The text states a lifetime of "T0.1 > 100K Hours at 85 deg C". The tables give values at 85, 110 and 125 °C. The derating formula `I = I0 [exp(Ea/k (1/T − 1/T0))]^(1/n)` uses T0 = 110 °C, Ea = 0.7 eV and n = 2, and is stated as valid "below 110 deg C". The formula reproduces the table: from 1.0 mA/µm at 110 °C it gives 2.095 at 85 °C (table: 2.09) and 0.671 at 125 °C (table: 0.67). The 125 °C column therefore goes beyond the stated validity.
- Options: (a) use the tabulated points with log-linear interpolation in 1/T between them (equivalent to the formula), no credit below 85 °C, and unchecked above 125 °C (specified); (b) apply the formula for every T < 110 °C, which gives 18.7× the 110 °C limit at 27 °C; (c) use only the 110 °C column.
- Recommendation: (a). Set the default analysis temperature to 110 °C (`basis.temperatureC`), because the formula is anchored there. Confirm with GlobalFoundries or the gf180mcu maintainers which lifetime target applies at which temperature.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a), as specified, with the default analysis temperature 110 °C (`basis.temperatureC`). The confirmation by GlobalFoundries or the gf180mcu maintainers stays open (Q-RELIABILITY-28).

### Q-RELIABILITY-4: Mapping foundry layer names to Magic types
- Kind: ambiguity
- Magic behavior: the IHP Magic technology (ihp-sg13g2.tech, `types` section) names TopMetal1 and TopMetal2 `metal6` and `metal7`, and the vias `via1`…`via6`. gf180mcu.tech names the top metal `metal3`, `metal4` or `metal5` depending on the variant.
- Evidence: ihp-sg13g2/libs.tech/magic/ihp-sg13g2.tech `types`; open_pdks gf180mcu/magic/gf180mcu.tech `types`; gf180mcu/Makefile.in:55-63 (gf180mcuA = 3 metals with 3.0 µm top metal, B = 4 metals with 1.1 µm, C = 5 metals with 0.9 µm, D = 5 metals with 1.1 µm).
- Questions: confirm that IHP `via5` and `via6` are TopVia1 and TopVia2. Confirm the full list of IHP and gf180 contact types to which the contact limits apply (diffusion, tap, substrate, poly, and the HV and MV variants). Decide whether the resistor-terminal types (`rmetal*`) and fill types get the parent metal's limits.
- Options: (a) bundle explicit type lists, verified against each pinned PDK version (specified, with these lists pending); (b) derive the lists from the tech file's planes and contact residues at load time.
- Recommendation: (a), with a CI test that every rule type exists in the pinned Magic tech file. Give `rmetal*` the parent metal's limits, and exclude fill types (they carry no current).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a): explicit bundled type lists, checked in CI against the pinned Magic technology files (REL-EMR-09); resistor-terminal types `rmetal*` take the parent metal's limits and fill types are not EM items (`reliability-em-rules` "Resistor-terminal and fill types", added by `openspec/changes/m10-reliability`).

### Q-RELIABILITY-5: gf180mcu "CB" and the bidirectional definition
- Kind: ambiguity
- Magic behavior: none.
- Evidence: gf180mcu table 14.3 heads its rows "Unidirectional (CB)" and "Bi-directional (CB)". "CB" is not defined in the manual. §14.2.1 defines bidirectional current as "the value of the current when averaged over one direction with the higher peak current (Ip maximum). The lower peak in the opposite direction is neglected."
- Questions: is "averaged over one direction" a time average over the whole period (Hefesto's `peakdir`: ∫ max(0, s·i) dt / T) or over only the time spent in that direction? Does CB mean "copper/barrier", "current-based", or something else?
- Options: (a) average over the whole window T (specified). This is the usual EDA convention, in which the average of the positive part and the average of the negative part are each taken over the full period. (b) Average over only the time spent in the dominant direction. This gives larger values, so it is more conservative.
- Recommendation: (a), because it matches common EM-tool practice and the wording "the lower peak … is neglected". Record the interpretation in the bundled gf180 rule file's `note`, and confirm it with the gf180mcu-pdk maintainers. If they confirm (b), change the `peakdir` definition in `reliability-em-check`.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a), as specified: `peakdir` averages over the whole window T; the interpretation is recorded in the bundled gf180 file's `note`. The confirmation by the gf180mcu-pdk maintainers stays open (Q-RELIABILITY-28); if they confirm (b), a later change amends `peakdir`.

### Q-RELIABILITY-6: [platform] Using extresist for power grids
- Kind: platform
- Magic behavior: `extresist` builds networks one net at a time. It stores resistances as single-precision floats in mΩ, merges nodes, and was designed for signal nets with a driver device as origin. Without the `all`/`force` options it applies cutoffs (capability `extresist-command`).
- Evidence: openspec/specs/extresist-network/spec.md (Purpose, units; Requirement "Start tile and origin"); openspec/specs/extresist-command/spec.md (Requirement "Command options")
- Questions: performance and memory on chip-level supply nets with 10⁶–10⁷ tiles. The precision of float mΩ for very low resistances, since a 1 mΩ wide strap has only about 7 significant digits. The origin for a net with many pads and no driver.
- Options: (a) reuse the extresist construction exactly, with reductions off (specified); (b) a separate grid extractor that uses the same tile-resistor formulas in double precision, with a regular mesh for wide straps; (c) (a) for cells and macros, (b) for full chips.
- Recommendation: (a) for the first release, because it keeps resistances identical to Magic-compatible output. Measure on a Caravel-sized user area, and move to (c) if construction exceeds the performance target. The origin choice does not affect the IR solve, because sources are set by supply definitions.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a): the extresist construction with reductions off, measured against the construction target of Q-RELIABILITY-29 in the PERF round; option (c) is planned only if that target is missed.

### Q-RELIABILITY-7: Hierarchy, black boxes and hardened macros
- Kind: ambiguity
- Magic behavior: `extresist` has a `blackbox` option that skips subcells with ports. Magic does not otherwise distribute currents through abstract views.
- Evidence: openspec/specs/extresist-command/spec.md (option `blackbox`); librelane `OpenROAD.IRDropReport` step (librelane/steps/openroad.py:2193-2260), which uses OpenROAD PSM for digital blocks.
- Options: (a) treat black-box subcells and LEF/GDS-only macros as current sinks at their power pins, with currents from a table or an estimate (specified); (b) import per-macro IR results from an OpenROAD PSM run (desktop only, digital flow P-17) and combine them; (c) require full flattening.
- Recommendation: (a) now, and (b) as a desktop feature of the digital-flow integration. Record macro currents in the block import metadata.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a) for M10: black-box subcells and LEF/GDS-only macros are current sinks at their power pins, with currents from a table or an estimate. Option (b) (per-macro OpenROAD PSM results) and a block-manifest member for macro currents are a later desktop change, not M10.

### Q-RELIABILITY-8: Load currents from simulation
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/simulation-ui-and-crossprobe/spec.md (Requirement "Probing device currents": `@m.xdut.xm1[id]` exists only with `all+currents`, and PDK wrapper subcircuits change the path); openspec/specs/simulation-netlist-preparation/spec.md (Requirement "Parasitic modes")
- Questions: which ngspice vectors give the supply-terminal current of every device type (MOSFET `id`/`is`/`ib`, BJT `ic`/`ie`, resistors, capacitors, diodes)? Can source and bulk currents be saved for PDK devices wrapped in subcircuits? What is the accuracy of the decoupled `sim` method against `cosim` when drops reach 10 % of VDD? `sim` ignores the feedback of the drop on device current.
- Options: (a) the decoupled `sim` method by default, with `cosim` for sign-off (specified); (b) `cosim` by default.
- Recommendation: (a). Capture golden cases REL-IR-07 and REL-IR-08 to measure the gap, and revisit the 10 % target of Requirement "Accuracy targets".
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a): the decoupled `sim` method by default and `cosim` for sign-off. The terminal-current vectors come from the per-PDK device-current map of Q-RELIABILITY-15; `cosim` jobs are prepared as Q-RELIABILITY-16 says; REL-IR-07 and REL-IR-08 measure the gap against the 10 % target.

### Q-RELIABILITY-9: Sparse solver implementation and license
- Kind: platform
- Magic behavior: none.
- Evidence: openspec/specs/reliability-ir-drop/spec.md (Requirement "Grid solver"); openspec/specs/hefesto-licensing/spec.md
- Options: (a) Eigen (MPL-2.0) SimplicialLLT and ConjugateGradient with IncompleteCholesky; (b) SuiteSparse CHOLMOD, which is LGPL/GPL depending on the module and not suitable for iPad static linking; (c) KLU, which is already present through ngspice but is LGPLv2 (Q-SIM-1); (d) Hefesto's own supernodal Cholesky.
- Recommendation: (a). MPL-2.0 is file-level copyleft and compatible with Apache-2.0 distribution and the App Store, provided Eigen's source stays unmodified or changes are published. Check the determinism requirement, bit-identical results across thread counts, with Eigen's threading disabled or fixed.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; D-39 approved the same day; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a), approved with D-39: Eigen (MPL-2.0, unmodified source, built with `EIGEN_MPL2_ONLY` and `EIGEN_DONT_PARALLELIZE`), single-threaded factorisation so results are bit-identical across thread counts; the pin, the MPL-2.0-only build check and the fallback are Q-RELIABILITY-20; P-21 amended. The legal review of distributing MPL-2.0 code in the App Store build is not signed here and stays open (Q-RELIABILITY-21).

### Q-RELIABILITY-10: Redistributing signal-net currents
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-em-check/spec.md (Requirement "Branch current sources")
- Questions: the redistribution uses one net voltage waveform for every node, the node capacitances from `extresist`'s area-proportional distribution, and ignores coupling capacitance to neighbours. How large is the error on clock and long signal nets compared with `cosim`?
- Options: (a) keep `redistribute` as the default for signal nets, marked `approximate` (specified); (b) require `cosim` for signal-net EM; (c) use the node voltages from a `cosim` run when one exists, and otherwise `redistribute`.
- Recommendation: (c). Capture golden case REL-EM-09 to quantify the error.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (c): a signal net uses the node voltages of a `cosim` job of the cell whose deck holds the net's analysis network when one exists, else `redistribute` (marked `approximate`). `reliability-em-check` "Branch current sources" and "The emcheck command" amended. REL-EM-09 quantifies the error.

### Q-RELIABILITY-11: Effects not modelled
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-em-check/spec.md (Requirement "Modelling limitations"); gf180mcu drm_14_6_1.rst (slots for metal wider than 30 µm)
- Questions: should Hefesto give short-length (Blech) immunity credit when a PDK publishes a jL product? Should it model current crowding at via junctions, or self-heating with an RMS-to-ΔT model?
- Options: (a) none in the first release (specified, and stated in every report); (b) add optional `blech` fields (a jL threshold per layer) to the rule file schema in schema 2.
- Recommendation: (a) now. Revisit (b) when a supported PDK publishes jL data.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a): none of these effects is modelled in M10, and every report states the limitations (as specified). Optional `blech` fields wait for a supported PDK that publishes jL data.

### Q-RELIABILITY-12: gf180mcu 6 kÅ top metal row
- Kind: ambiguity
- Magic behavior: none.
- Evidence: gf180mcu table 14.3 lists a 6 kÅ top metal. open_pdks builds no variant with it (gf180mcu/Makefile.in:40-63, where "Otherwise, the top metal is 0.6um thick" is unused by A–D).
- Options: bundle the row only as documentation | omit it.
- Recommendation: bundle the row in a commented `note`, and do not apply it to any shipped variant.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: bundle the 6 kÅ row in the gf180 files as documentation only; no shipped variant applies it (as specified).

## Rows raised by the M10 reliability plan

Q-RELIABILITY-13 to -29 were raised by `openspec/changes/m10-reliability` (plan of 2026-12-25). Every row except Q-RELIABILITY-21 (legal) and Q-RELIABILITY-28 (outside persons) was approved the same day with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"). Q-RELIABILITY-22 is also an input-limit row, which the user's standing rule for crafted-input limits pre-approves with the recommended values in both `magic-compat` modes. The two open rows are cited by no spec, so they block no milestone.

### Q-RELIABILITY-13: Rectangles of the analysis network's resistors
- Kind: ambiguity
- Magic behavior: the network's resistor records keep the centerline, width (or via counts) and type, not the tile they came from (`extresist` keeps no geometry in `.res.ext`).
- Evidence: `src/core/include/hefesto/extresist/network/network.hpp` (`NetResistor`: `centerline`, `width`, `type`, `area`); openspec/specs/reliability-em-check/spec.md (Requirement "Check scope and items": "the rectangle in cell coordinates")
- Options: (a) record each resistor's source rectangle (the tile or the contact rectangle, in cell coordinates) during construction, as an additive field filled only when the network is built for analysis; `.res.ext` output and every extresist golden unchanged; (b) recompute the rectangle afterwards from the centerline and width.
- Recommendation: (a). (b) is ambiguous for split and abutting tiles.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-ir-drop` "Power-grid network extraction" amended; the edit to `extresist/network` is hook R1 of the change's design, reviewed by the EXTRESIST owner.

### Q-RELIABILITY-14: The "tile region" of a node in the `ir.drop` overlay
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-visualization/spec.md (Requirement "Overlay datasets": "each network node's tile region"); network nodes are points.
- Options: (a) each wire resistor's rectangle is cut at its midpoint across the current direction, and each half belongs to the nearer end node; a contact rectangle belongs to the contact's node; a node's region is the union of its pieces, coloured by that node's stored drop; (b) colour each resistor rectangle by the larger drop of its two ends; (c) draw markers at node points.
- Recommendation: (a). It covers the net without gaps and shows each stored value exactly once, without computing new values.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-visualization` "Overlay datasets" amended.

### Q-RELIABILITY-15: Which simulator vectors give device terminal currents
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/simulation-ui-and-crossprobe/spec.md (Requirement "Probing device currents"); the PDK device subcircuits (sky130 `sky130_fd_pr__nfet_01v8` wraps an `M` card; sg13g2 and gf180mcu wrap their models the same way); Q-RELIABILITY-8.
- Options: (a) a bundled per-PDK device-current map `hefesto/reliability/device-currents.json` in the PDK store (model name → instance path template inside the wrapper, terminal → vector name, sign), verified in CI by running the reference ngspice on INV-CHAIN for each PDK; the `sim` source saves exactly these vectors when the user enables "save currents"; (b) infer the vectors from the deck at run time; (c) require explicit saves from the user.
- Recommendation: (a). One data file per PDK, testable, and the same mechanism as the EM rule files.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-ir-drop` "Load current sources" amended; golden case REL-IR-15.

### Q-RELIABILITY-16: How a `cosim` job is prepared
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-ir-drop/spec.md (Requirement "Load current sources", source `cosim`: "a stored job whose DUT netlist contained the analysis networks of the supply nets"); openspec/specs/simulation-netlist-preparation/spec.md (Requirement "Parasitic modes") has no mode that writes supply grids.
- Options: (a) `irdrop -source cosim -prepare` (and the dialog's "Prepare co-simulation") takes the base job's testbench, writes the DUT netlist with each supply net replaced by its analysis network (`R` cards between nodes named `<net>.g<k>`, the load attachment points tied to the device terminals), adds the map entries for those nodes, and submits the job through the simulation job manager; the job is stored and reused by later IR and EM runs; (b) a new parasitic mode in `simulation-netlist-preparation`; (c) ask the user to prepare the deck.
- Recommendation: (a). It needs only an additive post-processing hook in the deck preparation (hook R2 of the design), not a new simulation mode.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-ir-drop` "Load current sources" amended; golden case REL-IR-16.

### Q-RELIABILITY-17: Run identifiers
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-ir-drop/spec.md (Requirement "Reliability run storage": `<yyyymmdd-hhmmss>-<cell>-<kind>`)
- Questions: the time zone, two runs in the same second, and cell names with characters that are not safe in file names.
- Options: (a) UTC; a second run in the same second of the same cell and kind gets `-2`, `-3`, …; the cell part keeps `[A-Za-z0-9_.-]` and writes every other byte as `%XX` (upper-case hex); (b) local time and a random suffix.
- Recommendation: (a). Deterministic and portable across devices that sync a project.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-ir-drop` "Reliability run storage" amended.

### Q-RELIABILITY-18: What makes a run stale
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-ir-drop/spec.md ("cell modification stamp"; "A run SHALL be marked stale when the cell, the job, or the rule file it used changes")
- Options: (a) `run.json` records the SHA-256 of the analysed hierarchy's saved cell files (in sorted cell-name order), the extract style, the job id and its result digest, the effective rule file's SHA-256 and the setup file's SHA-256; a run is stale when any differs, or when a cell of the hierarchy has unsaved edits in the session; (b) an in-memory modification counter only.
- Recommendation: (a). It survives restarts and sync.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-ir-drop` "Reliability run storage" amended.

### Q-RELIABILITY-19: Where supply and run setup is kept
- Kind: ambiguity
- Magic behavior: none.
- Evidence: the supply definitions (nominal voltages, source points, series resistances, budgets, decoupling capacitance) have no home in the specs, so a headless rerun cannot repeat a desktop run.
- Options: (a) `reliability/setup/<cell>.json` in the project (deterministic JSON, sorted keys), written by the dialogs and read by `irdrop` and `emcheck` as defaults that command options override; its hash is part of the staleness record; (b) only command options.
- Recommendation: (a).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-ir-drop` "Reliability run storage" amended.

### Q-RELIABILITY-20: Eigen pin, MPL-2.0-only build and fallback
- Kind: platform
- Magic behavior: none.
- Evidence: D-39; Q-RELIABILITY-9. Eigen's `EIGEN_MPL2_ONLY` macro makes any header that is not MPL-2.0 fail to compile.
- Options: (a) Eigen 3.4.0, vendored unmodified (header-only) under `third_party/eigen` with its licence files, built with `EIGEN_MPL2_ONLY` and `EIGEN_DONT_PARALLELIZE`; Cholesky through `SimplicialLLT` with AMD ordering and CG with `IncompleteCholesky`, provided they compile in that mode; if a needed module does not, Hefesto's own simplicial Cholesky (up-looking, with Eigen's ordering if that compiles, else Hefesto's AMD) replaces only that module; (b) Hefesto's own solver from the start.
- Recommendation: (a). The build itself proves what is used is MPL-2.0; a fallback is planned, not assumed.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-ir-drop` "Grid solver" amended.

### Q-RELIABILITY-21: Legal review of MPL-2.0 code in the App Store build
- Kind: platform
- Magic behavior: none.
- Evidence: D-39; Q-RELIABILITY-9 ("compatible with Apache-2.0 distribution and the App Store, provided Eigen's source stays unmodified or changes are published").
- Question: does distributing an iPadOS build that compiles in unmodified MPL-2.0 Eigen headers meet MPL-2.0 §3 (source availability notice) under the App Store terms, and what notice text is needed?
- Options: legal review | avoid Eigen on iPadOS (Hefesto's own solver there).
- Recommendation: legal review before the iPadOS beta (M14), together with the ngspice review of Q-SIM-26; the desktop builds proceed with the notice in `THIRD_PARTY_NOTICES.md`.
- Status: open — a legal item, not signed under the standing rule; the user or counsel decides.

### Q-RELIABILITY-22: [input limits] Reliability input limits
- Kind: platform
- Magic behavior: none.
- Evidence: rule files, current tables, setup files, review notes and stored run files are read from projects that may come from other people.
- Options: (a) rule file ≤ 1 MiB and ≤ 4 096 rules; current table CSV ≤ 64 MiB and ≤ 1 000 000 rows; device-current map ≤ 1 MiB; setup file ≤ 1 MiB; `review.json` ≤ 16 MiB; analysis network ≤ 2^25 nodes and 2^25 resistors per run; dynamic run ≤ 1 000 000 time points; run files read back for views ≤ 2^22 rows each (the 3D view's E3); each in both `magic-compat` modes, as a diagnostic naming the limit, nothing past it read; (b) no limits beyond the memory budget.
- Recommendation: (a).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; input-limit row pre-approved with the recommended values in both modes; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-ir-drop` "Reliability input limits" added.

### Q-RELIABILITY-23: Desktop entry points
- Kind: ambiguity
- Magic behavior: none.
- Options: (a) a top-level "Reliability" menu on the desktop (IR Drop…, EM Check…, EM Rules…, Runs, Violation Browser, Heat Map ▸ with the five datasets and Off), the dialogs and panels in their own window like the LVS and Digital windows, and the 3D tab's existing IR drop and Electromigration entries bound to the newest run; (b) items under the Simulation menu.
- Recommendation: (a). The digital flow and tapeout already have their own menus.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-visualization` "Desktop reliability entry points" added.

### Q-RELIABILITY-24: The author of a review note
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-visualization/spec.md (Requirement "Review notes": `author`)
- Options: (a) the display name from user settings, empty by default, written as `""` when unset; never the OS account name or e-mail; (b) the OS account name.
- Recommendation: (a). Projects are shared; the user decides what name appears.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-visualization` "Review notes" amended.

### Q-RELIABILITY-25: iPadOS screens and simulator cases
- Kind: platform
- Magic behavior: none.
- Evidence: the iPadOS screens of every M10 workstream are M14 work; `ci.yml` has no iPadOS simulator test job (digital-flow exit table).
- Options: (a) M10 builds the core and the view models for every reliability view and tests them on desktop; the core is built for iPadOS in CI; REL-IR-13 (memory budget on the simulator) and REL-VIS-09 (long press) are listed as deferred to M14 in the coverage report, and the budget logic is unit-tested with an injected 64 MiB budget; (b) add an iPadOS simulator job in this change.
- Recommendation: (a), the same split as the 3D view and the digital flow.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a).

### Q-RELIABILITY-26: Reference designs for the accuracy and EM cases
- Kind: ambiguity
- Magic behavior: none.
- Evidence: tests/golden/RELIABILITY/CASES.md (INV-CHAIN on sg13g2 only)
- Options: (a) INV-CHAIN on sg13g2 (EM and IR) and on gf180mcuD (EM with bidirectional rules, IR), plus a sky130A variant for IR only (no EM rules); all three authored by a script and captured in CI with the reference ngspice; (b) sg13g2 only.
- Recommendation: (a). Each bundled rule set gets a real run, and sky130A shows the "no rules" path on a real design.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). Cases REL-IR-17 and REL-EM-14, -15 added.

### Q-RELIABILITY-27: How the producers reach the 3D view
- Kind: ambiguity
- Magic behavior: none.
- Evidence: `openspec/changes/m10-3d-view` design ("Reliability datasets (`reliability_source.hpp`)": `DatasetFieldSource` holds the sets a producer hands over); task 15.4 waits for the producers.
- Options: (a) a core reader turns a stored run's files into the five datasets (values copied, never recomputed) and fills a `DatasetFieldSource`; the 3D tab's factory binds the newest non-stale reliability run of the rendered cell (an IR run for IR drop, an EM run for Electromigration), names the run in the legend, and shows a notice naming the reason when there is none or it is stale; the 2D heat map uses the same reader; (b) separate readers for 2D and 3D.
- Recommendation: (a). One reader keeps 2D and 3D identical, as "3D overlays" requires.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a); each run also stores `geometry.csv` (one row per resistor with its rectangle and end nodes) so that views never rebuild networks. `reliability-visualization` "Overlay datasets" and `reliability-ir-drop` "Reliability run storage" amended.

### Q-RELIABILITY-28: Confirmation of the bundled limits by their publishers
- Kind: doc-mismatch
- Magic behavior: none.
- Evidence: Q-RELIABILITY-1 (c), -2 (c), -3, -5.
- Question: asking SkyWater, Efabless' successors and the open_pdks maintainers for a sky130 EM table; asking IHP about the metric and temperature dependence of SG13G2 §2.15; asking GlobalFoundries or the gf180mcu maintainers about the lifetime basis and the meaning of "CB" and of the bidirectional average.
- Options: contact the publishers | leave the bundled interpretation as recorded.
- Recommendation: contact them; until they answer, the bundled files carry the interpretations recorded in Q-RELIABILITY-2, -3 and -5.
- Status: open — needs outside people; not signed under the standing rule. The user decides whether and when to contact them.

### Q-RELIABILITY-29: Construction target for supply networks
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-ir-drop/spec.md (Requirement "Performance and memory" excludes network extraction); Q-RELIABILITY-6 asks for a construction target.
- Options: (a) on the M3 Pro reference machine, building the analysis networks of supply nets with 1 000 000 tiles in total within 30 s and 4 GiB of additional memory; a runner gate at 3 × the recorded baseline; a Caravel-sized user area (the sky130A `user_project_wrapper` power grid) measured and recorded; (b) no target.
- Recommendation: (a). If construction misses it, Q-RELIABILITY-6 (c) is planned as a later change.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-reliability`)
- Resolution: option (a). `reliability-ir-drop` "Performance and memory" amended.

Q-RELIABILITY-30 to -32 were raised by round R1 of `openspec/changes/m10-reliability` (2026-12-27) and approved the same day with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation").

### Q-RELIABILITY-30: How a resistor-terminal type finds its parent metal
- Kind: ambiguity
- Magic behavior: none. In the Magic technologies the resistor-terminal metals (`rmetal*`) are ordinary types on a metal plane, connected to the metal; they are not contacts, so they have no residue list.
- Evidence: openspec/specs/reliability-em-rules/spec.md (Requirement "Resistor-terminal and fill types": "SHALL take the limits of their parent metal"); `openspec/changes/m10-reliability` design D5 ("through the technology's residue lists"); `tests/data/reliability/rel.tech`.
- Options: (a) derive the parent from the technology: a non-contact type with no rule of its own whose home plane holds exactly one type that it connects to and that has wire rules takes that type's rules (no parent when there are none or several); (b) the name pattern `rmetalN` → `metalN`; (c) an explicit parent list in the rule file (a schema change of "EM rule file in the PDK store").
- Recommendation: (a). It works for every bundled PDK without a schema change, does not depend on naming, and gives fill types (connected to nothing) no limit, as the requirement wants.
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/rules/resolve.cpp` (`parent_of`); the rule id reported is the parent's.

### Q-RELIABILITY-31: Default of `maxInclusive` in a rule's width range
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-em-rules/spec.md (Requirement "EM rule file in the PDK store": "defaults are min 0 inclusive and max +∞"; no default is given for `maxInclusive` when `max` is present).
- Options: (a) `maxInclusive` defaults to true (a range is closed unless the file says otherwise, like `minInclusive`); (b) false.
- Recommendation: (a). Both flags then default alike, and an omitted flag never opens a gap between two adjacent bundled ranges.
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/rules/reader.cpp`; the bundled files write both flags explicitly wherever a `max` is given.

### Q-RELIABILITY-32: How `irdrop`, `emcheck` and `emrules` are looked up
- Kind: compat
- Magic behavior: Magic has none of these commands. A typed command word is matched by unique prefix in the window command tables (`Lookup()`), so a new command in the layout table can make an existing abbreviation ambiguous (`ir` for `iroute`, `e` prefixes).
- Evidence: `src/core/include/hefesto/cmd/registry.hpp` (`kScriptClient`: exact names only); the operations and plugin commands are registered the same way.
- Options: (a) register the three commands in the `*script` table, found by exact name only, in both `magic-compat` modes; (b) register them in the layout table and accept new ambiguities.
- Recommendation: (a). No abbreviation of an existing command changes in either mode (task 2.2's test checks every prefix of every name).
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/cmd/commands.cpp`.

Q-RELIABILITY-33 to -37 were raised by round R2 of `openspec/changes/m10-reliability` (2026-12-28) and approved the same day with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation").

### Q-RELIABILITY-33: How an IR run names the devices of the analysed cell
- Kind: ambiguity
- Magic behavior: the `.ext` device records carry no instance names; `ext2spice` names devices by per-class counters while it writes the netlist (`M1000…` for MOSFETs, `X0…` for subcircuit devices, `R0…`, `C0…`, `D0…`).
- Evidence: openspec/specs/reliability-ir-drop/spec.md ("Load current sources": the device-current map's vector "of that device"; REL-IR-010 "one per device"); `src/core/src/netlist/spice/device_lines.cpp` (`counter_name`); `extresist::InputModel::annotations` names devices by model only.
- Options: (a) name the analysed cell's own devices with the flat netlister's counter names in `.ext` order (MOSFET `M<1000+k>`, subcircuit `X<k>`, resistor `R<k>`, capacitor `C<k>`, diode `D<k>`), the simulator path `xdut.<lower-case name>`; (b) name devices by model and location; (c) add device instance entries to the simulation net-name map (a SIM change) and look names up there.
- Recommendation: (a) now, (c) when the simulation area records device entries. (a) matches the deck of a flat layout DUT and needs no change outside the area; hierarchical DUTs and gate-attribute names (`M<attr>`) need (c).
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/cmd/session.cpp` (`device_names`); (c) is listed for the simulation owner.

### Q-RELIABILITY-34: How fill types are recognised
- Kind: ambiguity
- Magic behavior: none. Fill types are ordinary types in the Magic technologies; nothing marks them as fill.
- Evidence: openspec/specs/reliability-em-rules/spec.md ("Resistor-terminal and fill types": fill types SHALL NOT be EM items nor counted as `unchecked`); Q-RELIABILITY-4.
- Options: (a) a type whose name contains `fill` (any case); (b) a type that connects to no other type; (c) an explicit list in each bundled rule file (a schema change).
- Recommendation: (a). The metal and via fill types of the bundled PDKs are named that way; (b) wrongly drops single-type nets such as a diffusion strap; fill never joins a net's analysis network anyway, so the filter only guards against technologies that connect fill to metal.
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/em/metrics.cpp` (`is_fill_type`); REL-EMR-09 (task 3.5) can check the names in CI.

### Q-RELIABILITY-35: Where an unchecked row of `em-items.csv` gives its reason
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-em-check/spec.md ("Check scope and items": "`unchecked` with reason `no-resistance`"; "EM report file": one row per unchecked item with metric `-`, a fixed column list).
- Options: (a) the reason (`no-resistance`, `no-rules`, `no-rule`, `above-table`, `width-adjust`) in the `rule_id` column, which is otherwise empty for such a row; value, limit, ratio and temperature empty; (b) a new `reason` column (a spec change); (c) the reason only in `run.json`.
- Recommendation: (a). The row format of the spec stays as written and the reason travels with the row.
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/em/check.cpp` (`render_em_csv`); flagged for the spec owner to state it in "EM report file".

### Q-RELIABILITY-36: How `emcheck -source irdrop` obtains branch currents from a stored IR run
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-ir-drop/spec.md ("Reliability run storage": the run folder lists no branch-current file); openspec/specs/reliability-em-check/spec.md ("Branch current sources": "The branch currents of a completed IR-drop run").
- Options: (a) `run.json` records the run's request (nets, source, job, window, mode, method, step, currents, table); `emcheck` re-runs that analysis in memory (deterministic, D-39) when the run is not stale; (b) store the branch currents in a new `irdrop-branches.csv` (a spec change, and a large file for dynamic runs); (c) let EM run its own IR analysis from the setup file.
- Recommendation: (a). Same numbers as the stored run, no new file, and a stale run is refused as for views.
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/em/run.cpp` (`replay_options`, `irdrop_currents`).

### Q-RELIABILITY-37: A project device-current map before the bundled maps
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-ir-drop/spec.md ("Load current sources": the map lives in the PDK store entry, bundled for seven PDKs, task 7.2).
- Options: (a) read `reliability/device-currents.json` in the project when present (it wins over the bundled map, as the project EM rule file does); (b) only the PDK store entry and the bundled maps.
- Recommendation: (a). It lets a design use a PDK whose map is not bundled and is what the tests use until task 7.2 bundles the maps.
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/cmd/session.cpp` (`device_map`); flagged for the spec owner.

Q-RELIABILITY-38 to -40 were raised by round R3 of `openspec/changes/m10-reliability` (2026-12-29) and approved the same day with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"). Each is flagged for the spec owner.

### Q-RELIABILITY-38: Where a headless `irdrop` or `emcheck` reports its progress
- Kind: ambiguity
- Magic behavior: none.
- Evidence: openspec/specs/reliability-ir-drop/spec.md ("The irdrop command": "SHALL run in the background, report progress, and be cancellable"); openspec/specs/reliability-em-check/spec.md ("The emcheck command", the same sentence). Neither says where progress goes when there is no window.
- Options: (a) progress lines go to the session's run host (the desktop's progress card); a headless session (`hefesto-cli`, scripts, tests) has none and prints only the final `<command>: run <id> stored in <folder>` line; (b) a headless session also prints each progress line as REL-CMD-003; (c) a `-verbose` option.
- Recommendation: (a). Script and CLI output stay stable for goldens such as REL-IR-14 and REL-EM-13, and the desktop gets every phase; this is how `lvs` runs report progress (lvs/cmd/run_host.hpp).
- Status: approved 2026-12-29 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/session.hpp` (`RunHost`) and `reliability/cmd/background.cpp`; flagged for the spec owner.

### Q-RELIABILITY-39: What "the cell's modification stamp" of the network cache key is
- Kind: ambiguity
- Magic behavior: none. A Magic cell's timestamp changes when the cell is saved, not on each edit.
- Evidence: openspec/specs/reliability-ir-drop/spec.md ("Power-grid network extraction": "A network SHALL be cached by (cell, net, the cell's modification stamp, the extract style). An edit to the cell SHALL make its cached networks and every run built on them stale"); design D6 (the staleness digest of D11).
- Options: (a) the SHA-256 of the saved files of the analysed hierarchy and of the `.ext` files the run reads (the digests of the staleness record), plus the net's source points; while a cell of the hierarchy has unsaved edits, the cell's cached networks are dropped and the cache is not used; (b) the cell's `timestamp` field; (c) a per-session edit counter.
- Recommendation: (a). The cache then agrees with run staleness (an edit both drops the networks and makes runs stale), and a re-extraction, which changes the `.ext` file but not the layout, also misses; (b) does not change on an unsaved edit, and (c) needs an edit hook in the database.
- Status: approved 2026-12-29 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), in `reliability/cmd/session.cpp` (`open_cell`, `net_network`); flagged for the spec owner.

### Q-RELIABILITY-40: A reliability run asked for while one is in progress
- Kind: gap
- Magic behavior: none.
- Evidence: openspec/specs/reliability-ir-drop/spec.md ("The irdrop command"); openspec/specs/reliability-em-check/spec.md ("The emcheck command"). Both run in the background; neither says what a second request does meanwhile.
- Options: (a) refuse it with REL-CMD-005 naming the running command; nothing starts (the shell may later offer to cancel the running run first, as LVS does); (b) queue it; (c) cancel the running run and start the new one.
- Recommendation: (a). Runs read the layout and write run folders, so one at a time keeps both simple; the desktop can cancel and retry.
- Status: approved 2026-12-29 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (a), REL-CMD-005 in `reliability/cmd/background.cpp`; flagged for the spec owner.

### Q-RELIABILITY-41: Branch currents and time series in the run folder
- Kind: gap
- Magic behavior: none.
- Evidence: openspec/specs/reliability-visualization/spec.md ("Overlay datasets": `ir.current` is each resistor's |branch current|, and dataset values are "copied from the files and never recomputed"; "Time scrubbing": drops and branch currents at the cursor's time; "Cross-probing": "the stored redistributed or IR series"); openspec/specs/reliability-ir-drop/spec.md ("Reliability run storage"), whose files hold no branch current and only each node's worst drop.
- Options: (a) add files to the run folder: `irdrop-branches.csv` (net, item, current: the static value or the maximum over the window) and a decimated series file for dynamic IR runs and redistributed EM items, within the existing row and size limits; old runs without them stay readable and say the data is not stored; (b) recompute from the run's request when a view needs it; (c) drop `ir.current` and the values at the cursor's time from the spec.
- Recommendation: (a). The views stay a pure reader of stored files, as the spec asks; (b) breaks that rule and needs the original job and layout, and (c) loses what a designer looks at after a violation.
- Status: approved 2026-12-31 (user)
- Resolution: option (a). `irdrop-branches.csv`, `irdrop-series.csv` and `em-series.csv`, specified in `reliability-ir-drop` "Reliability run storage"; "Overlay datasets", "Time scrubbing" and "Cross-probing" of `reliability-visualization` amended. Code: `reliability/store/series.cpp`, `reliability/vis/`.

### Q-RELIABILITY-42: The setting of the review-note author
- Kind: gap
- Magic behavior: none.
- Evidence: openspec/specs/reliability-visualization/spec.md ("Review notes": the author is the display name from user settings); no such setting existed (docs/decisions/open-questions/RELIABILITY.md#Q-RELIABILITY-24 decided only what the value must not be).
- Options: (a) a personal setting `reliability.review-author` in the user preferences, empty by default, read from that layer only; (b) a general display-name setting for every feature; (c) no setting, the author always empty.
- Recommendation: (a). It does what the spec asks without deciding for other features; a project cannot put a name on somebody's notes.
- Status: approved 2026-12-31 (user)
- Resolution: option (a). An empty value leaves the author blank; it is never filled from the operating-system user, the git identity or anything else. `reliability-visualization` "Review notes" amended; `app::kReviewAuthor`, `reliability::review_author()`.

### Q-RELIABILITY-43: What headless sign-off compares stored EM and IR runs with
- Kind: gap
- Magic behavior: none.
- Evidence: openspec/specs/reliability-em-check/spec.md ("Sign-off checklist item": the newest non-stale runs); openspec/specs/reliability-ir-drop/spec.md ("Reliability run storage": stale against the current state and the session's unsaved edits). `hefesto-cli --signoff` checks a stream file and has no session.
- Options: (a) compare the stored run folders with the saved layout of the top cell, loaded through the command line's search paths with the pinned PDK's technology and its default extract style; no technology, no saved layout, or any difference is `not-run` with the reason; (b) trust the `stale` flag written in `run.json` when the run was made; (c) always `not-run` in headless mode; (d) as (a), and also compare the saved layout with the stream file.
- Recommendation: (a). (b) would pass a run whose layout changed later; (c) makes the item useless in CI. With (a) a run made with another extract style than the default is `not-run`, which is strict but safe. (d) needs an equivalence rule for streamed layouts that no spec defines.
- Status: approved 2027-01-01 (user)
- Resolution: option (a), as implemented in the round. It does not check that the stream file came from the saved layout.
