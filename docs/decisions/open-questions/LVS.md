# Open Questions: LVS area

These entries cover the capabilities `lvs-netlist-input`, `lvs-setup-file`, `lvs-comparison-algorithm`, `lvs-device-reduction`, `lvs-property-matching`, `lvs-hierarchy`, `lvs-reports` and `lvs-command`.

The reference is netgen, not Magic: `RTimothyEdwards/netgen` @ `93dcda14d36349d0b0ca63168d3cbbab20fe2ece` (version 1.5.327). The "Magic behavior" field below therefore describes **netgen behavior**, and "Evidence" cites netgen sources.

Decision X-2 (tiered bug handling) applies to these entries, behind the `netgen-compat` setting chosen in Q-LVS-28 (capability `hefesto-magic-compat-mode`). Contributors resolving these entries SHALL follow the clean-room rule in capability `hefesto-licensing`.

### Q-LVS-1: Legacy `.ext` reader drops modern device records
- Kind: doc-mismatch
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: netgen's `readnet ext`/`extflat` parses `device` records but creates no device. Only obsolete `fet` records become transistors, so a current Magic `.ext` file loads as nets with no devices. The documented flow is `ext2spice` to SPICE and then netgen.
- Evidence: base/ext.c:239-308, base/ext.c:310-362
- Options: replicate (support the reader with the same gap) | fix (map `device` records to devices) | omit (do not offer `readnet ext`)
- Recommendation: omit from the GUI. Keep `readnet ext` for script compatibility and replicate it. LVS layout input always goes through the internal `ext2spice lvs` path (capability `lvs-command`).
- Resolution: other — keep `readnet ext` for script compatibility and replicate its gap in both `netgen-compat` modes (`device` records create no device; only obsolete `fet` records become transistors); it has no GUI entry, and LVS layout input always goes through the internal `ext2spice lvs` path (`lvs-command`). Approved by the user 2026-11-22.

### Q-LVS-2: Report order inherits netgen hash and partition order
- Kind: quirk
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: several orders are not stable: they change as refinement splits classes, or they follow from how names hash. This affects pin table rows, mismatch fragment groups, `Contents of circuit` class lists, the indices of properties of interest, and property-error blocks.
- Evidence: base/netcmp.c:7703-7895, base/netcmp.c:1615-2100, base/query.c:820-830, base/netcmp.c:4970-4990
- Options: replicate (emulate the hash tables and partition lists exactly) | fix (deterministic order, compared order-insensitively)
- Recommendation: fix, following decision X-1. Compare these sections as sets (capability `lvs-reports`, Requirement "Canonical golden comparison").
- Resolution: fix — every report section is written in one deterministic order on every platform (X-1); the hash- and partition-ordered sections (pin table rows, mismatch fragment groups, `Contents of circuit` class lists, property indices, property-error blocks) are compared as sets (`lvs-reports` "Canonical golden comparison"). Approved by the user 2026-11-22.
- Amendment (spec text, round 6, 2026-11-30; no decision change, `Resolution:` unchanged): the capture-fixed texts of the set sections are written into `lvs-reports` from the committed NG-* captures (task 3.8): the lines between the summary's empty line and its heading, pairs without devices, summary class rows, fragment rows, pin rows, and the `-list`/JSON `devices`, `pins` and fragment orders, each compared as a set (`docs/decisions/m9-decision-table.md` "Round 6 (2026-11-30)"). R6-8 (`-noflatten` patterns matched in hash order) is raised to the user, not approved.
- Amendment (round 8, R4-3 and R6-8): Status: approved 2026-12-01 (user decision with the recommended options; `docs/decisions/m9-decision-table.md` R4-3 (A), R6-8 (A); the `Resolution:` above is unchanged and these apply it)
- Resolution (amendment, approved 2026-12-01): the printed `cells` lines (`Cell: <name> (instanced <k> times)`) are written in the cells' read order, not netgen's hash order, and golden cases compare them as a set; the header's bins-used count, which depends on netgen's hashing, is printed as the smaller of the cell count and 1000 (R8-2). With `netgen-compat` ON a `-noflatten` pattern prohibits the first matching cell in the netlist's read order instead of hash order; with it OFF every matching cell (`lvs-setup-file` "Query and output commands available to setup files", `lvs-hierarchy` "Black boxes and flattening prohibitions").
- Amendment (round 8, R8-2 and R8-5): Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; `docs/decisions/m9-decision-table.md` R8-2 (A), R8-5 (A); the `Resolution:` above is unchanged)
- Resolution (amendment, approved 2026-12-02): the `cells` header's bins-used count is min(cell count, 1000) and its per-bin ratio the cell count over it with `%.2f` (`0.00` for an empty database), in both modes (R8-2). With `netgen-compat` ON a `Cell:` line's `instanced` count leaves out the calls made while the cell was a placeholder (NG-READ-03: `instanced 0 times`); OFF counts every instance (R8-5).

### Q-LVS-3: Case-insensitive matching versus hashing; high bytes
- Kind: bug
- Status: approved 2026-11-07 (X-2 tier 1); rewording amendment approved 2026-11-27 (user decision, OI-3 of `docs/decisions/m9-paraphrase-review.md`; `docs/decisions/m9-decision-table.md` R3-4; same decided behaviour)
- Magic behavior: case-insensitive equality folds `[{<` and `]}>` into one bracket pair, but finding a cell by name folds only letter case. So `a[1]` and `a<1>` compare equal, yet a lookup by one of the two names does not find a cell named by the other. On platforms where `char` is signed, a name containing a byte ≥ 0x80 is folded by reading outside netgen's fold tables (undefined behaviour: wrong matches or a crash).
- Evidence: base/objlist.c:193-258, base/hash.c:116-152
- Options: replicate | fix (fold brackets in the hash too; index by unsigned byte)
- Recommendation: fix (tier 1 for the out-of-bounds index). Folding brackets in the hash changes only lookups that netgen fails. Golden cases NG-NAME-02 and NG-NAME-03 measure the effect.
- Resolution: fix — names with bytes ≥ 0x80 are folded without out-of-range reads, and finding a cell by name folds brackets as name equality does (X-2 tier 1, 2026-11-07; reworded 2026-11-27, OI-3).
- Amendment (raised 2026-11-30, awaiting the user; `Resolution:` unchanged): NG-NAME-03 shows netgen pairing `nét1` with `NÉT1` through the out-of-range reads this entry fixes; R6-2 of `docs/decisions/m9-decision-table.md` asks whether to record that as a decision deviation. `lvs-netlist-input` scenario "Bytes above 0x7F are compared as bytes" states the current rule.
- Amendment (round 8, R6-2): Status: approved 2026-12-01 (user decision with the recommended option; `docs/decisions/m9-decision-table.md` R6-2 (A); replaces the "awaiting the user" amendment above, `Resolution:` unchanged)
- Resolution (amendment, approved 2026-12-01): the spec holds in both `netgen-compat` modes: bytes above 0x7F compare as bytes, so `nét1` and `NÉT1` differ; NG-NAME-03's pin table and final result, which netgen 1.5.327 reached through the out-of-range reads this entry fixes, are a decision deviation under this entry (`lvs-netlist-input` "Name matching and case sensitivity").

### Q-LVS-4: Hash collisions and pseudo-random labels
- Kind: ambiguity
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: classes are separated by 64-bit wrap-around sums of pseudo-random labels (`lvs-comparison-algorithm` "Iterative refinement"). A collision can merge distinct classes, which may cause false symmetries or mask a mismatch. netgen does not detect collisions.
- Evidence: base/netcmp.c:3018-3021, base/netcmp.c:4125-4155, base/pdutils.c:39-114
- Options: replicate (reproduce the generator and seeds bit for bit) | fix (any deterministic generator, plus a collision check that splits classes by an exact structural signature)
- Recommendation: fix. The results are equal except on collisions, which are vanishingly rare. Label values are not observable.
- Resolution: fix — the pseudo-random choices use a seeded deterministic generator, and a structural-signature check splits classes whose hashes collide; the same inputs give the same partitions and labels on every run and platform (`lvs-comparison-algorithm` "Single-threaded comparison per pair"). Approved by the user 2026-11-22.

### Q-LVS-5: `permute forget <cell>` leaves a dangling pair list
- Kind: bug
- Status: approved 2026-11-07 (X-2 tier 1); rewording amendment approved 2026-11-27 (user decision, OI-3 of `docs/decisions/m9-paraphrase-review.md`; `docs/decisions/m9-decision-table.md` R3-4; same decided behaviour)
- Magic behavior: after `permute forget <cell>` forgets all permutations of a cell, a later use of that cell's permutations reads released memory (use after free: wrong results or a crash).
- Evidence: base/netcmp.c:6996-7004
- Options: fix (clear the list)
- Recommendation: fix (tier 1).
- Resolution: fix — after `permute forget`, the cell has no permutations and no released memory is used (X-2 tier 1, 2026-11-07; reworded 2026-11-27, OI-3).

### Q-LVS-6: `property add` single-word and `{key tol}` parsing
- Kind: quirk
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22); capture amendment approved 2026-11-28 (user decision, recommended option; `docs/decisions/m9-decision-table.md` R3-10 c)
- Magic behavior:
  - A single-word spec is typed by testing whether the *key text* is a number: numeric key → double, otherwise string with tolerance 0. So `property c add w` creates a **string** property `w`, compared exactly.
  - In `{key tol}`, a non-numeric `tol` that is not a type keyword passes an uninitialized tolerance.
- Evidence: tcltk/tclnetgen.c:3800-3846
- Options: replicate | fix (single word → string; non-numeric tol → error)
- Recommendation: replicate the single-word rule, since PDK files may depend on it. Fix the uninitialized tolerance by raising an error (tier 1).
- Resolution: replicate, with a tier-1 fix — netgen's single-word `property add` rule is copied in both modes; a `{key tol}` tolerance that is not a number raises an error in both modes instead of using an uninitialised value (X-2 tier 1). Approved by the user 2026-11-22.
- Resolution (amendment, approved 2026-11-28): the `property` option word matches by unique prefix; a third word that is no option is the first spec of an implied `add`, the command returns normally and leaves the bad-option message as its result (empty after a `{key tol}` spec); property lists print the tolerance of string properties as a double (NG-SET-06). `lvs-setup-file` "property add and type declarations" states it. The error for a non-numeric tolerance is `Property <k>: tolerance "<t>" is not a number`. Approved by the user 2026-11-28 (R3-10 c).
- Amendment (round 8, R8-7): Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; `docs/decisions/m9-decision-table.md` R8-7 (A); the `Resolution:` above is unchanged)
- Resolution (amendment, approved 2026-12-02): `property add {key double}` has tolerance 0 with `netgen-compat` ON (netgen prints `cutoff=0%`: NG-HIER-13, NG-PROP-16, NG-PROP-17, NG-HIER-18) and 0.01 with it OFF.

### Q-LVS-7: Relative tolerance for zero or negative values
- Kind: quirk
- Magic behavior: the double tolerance ratio is 2·|a−b|/(a+b):
  - a = b = 0 gives NaN, which counts as a match
  - a = −b ≠ 0 gives ∞, a mismatch
  - negative sums give negative ratios, which always match
  
  The sort routine divides by |a+b|, with the same edge cases.
- Evidence: base/netcmp.c:5817-5835, base/netcmp.c:4266-4280, base/netcmp.c:5090-5100
- Options: replicate | fix (use |a−b| / max(|a|,|b|), with 0 = 0)
- Recommendation: replicate behind the `netgen-compat` setting (it changes results). Cover with golden case NG-PROP-07.
- Resolution: compat — netgen's tolerance ratio 2·|a−b|/(a+b) with its NaN, ∞ and negative-sum outcomes, behind `netgen-compat`; with `netgen-compat` OFF, the ratio is |a−b| / max(|a|,|b|), and two zero values match (X-2 tier 2 as amended by D-2, D-5, approved 2026-11-07, 2026-11-07).

### Q-LVS-8: Inconsistent sort comparators
- Kind: bug
- Status: approved 2026-11-07 (X-1 platform-dependent sorts); sort-key amendment approved 2026-11-28 (user decision, recommended option; `docs/decisions/m9-decision-table.md` R3-7 g)
- Magic behavior: the sort of property records does not define a consistent order (its comparison never answers "less than"), so the resulting order depends on the C library's sort algorithm (glibc merge sort versus BSD/macOS). Series/parallel reconciliation can therefore differ between Linux and macOS netgen builds.
- Evidence: base/netcmp.c:4246-4280, base/netcmp.c:4413, base/netcmp.c:4599
- Options: replicate glibc behavior | fix (stable sort with a proper three-way comparator)
- Recommendation: fix with a stable sort. Capture golden outputs from Linux netgen and note any macOS divergence.
- Resolution: fix — stable sort with a proper three-way comparator, one order on every platform (platform-dependent sort) (X-1 platform-dependent sorts, 2026-11-07).
- Resolution (amendment, approved 2026-11-28): the three-way comparator keeps netgen's keys: records whose primary values are equal within tolerance are ordered by the secondary key of the sort table of `lvs-property-matching` "Series/parallel network reconciliation", never by their exact primary values. Approved by the user 2026-11-28 (R3-7 g).

### Q-LVS-9: Parallel signature uses only the first permutable pair
- Kind: quirk
- Magic behavior: when looking for parallel devices, netgen tries only the first declared pin permutation, so devices that are parallel only under another permutable pair are not merged. If the pin names are not found on an instance, netgen's behaviour is undefined (uninitialised data).
- Evidence: base/netgen.c:3335-3384
- Options: replicate | fix (generate signatures for all permutation-equivalent pin orders)
- Recommendation: replicate the single pair behind the `netgen-compat` setting, because merging more changes the device counts that are reported. Fix the uninitialized use (tier 1).
- Resolution: compat — only the first permutable pair gives an alternate parallel signature, behind `netgen-compat` (merging more changes the reported device counts); the uninitialised pointers when pin names are missing are always fixed (tier 1); with `netgen-compat` OFF, signatures are generated for every permutation-equivalent pin order (X-2 tier 2 as amended by D-2, D-5, approved 2026-11-07, 2026-11-07).

### Q-LVS-10: Property comparison failure is reported as a property error
- Kind: ambiguity
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: a pair whose properties cannot be compared (class-identity mismatch, malformed records) is recorded as a property check that could not compare. `verify unique` then returns −3, exactly as for property errors. Later pairs are still checked.
- Evidence: base/netcmp.c:6510-6522, tcltk/tclnetgen.c:2705-2712
- Options: replicate | fix (a distinct status)
- Recommendation: replicate in the netgen-compatible codes. Expose a distinct `property-check-failed` detail in Hefesto's structured result.
- Resolution: replicate — a property comparison failure keeps netgen's codes and texts in both modes; Hefesto's structured result also carries the detail `property-check-failed`. Approved by the user 2026-11-22.

### Q-LVS-11: Pre-match flattening heuristic
- Kind: ambiguity
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: the decision to flatten a subcircuit before matching depends on instance counts adjusted in an order that follows how names hash, with three asymmetric cases. Results can depend on the order in which classes are visited.
- Evidence: base/flatten.c:1673-1960
- Options: replicate (exact emulation including order) | fix (an order-independent rule that agrees on all golden cases)
- Recommendation: behavioral compatibility, validated by the NG-HIER golden cases. Record any divergence as a new entry.
- Resolution: replicate (behavioural) — the pre-match flattening heuristic matches netgen's observable behaviour, validated by the NG-HIER golden cases; any divergence found is recorded as a new entry. Approved by the user 2026-11-22.
- Amendment (spec text, round 6, 2026-11-30; no decision change, `Resolution:` unchanged): `lvs-hierarchy` "Pre-match flattening" states the behaviour NG-PROP-10 and NG-SET-08 show: a child condition over no children holds, so empty subcircuit pairs whose counts differ are flattened in both circuits, circuit 1 first; scenario "Empty subcircuits with different counts".
- Amendment (round 8, R6-25): Status: approved 2026-12-01 (user decision with the recommended option; `docs/decisions/m9-decision-table.md` R6-25 (B); a divergence recorded as this entry's `Resolution:` asks, which is unchanged)
- Resolution (amendment, approved 2026-12-01): a zero-valued device removed during pre-match removes only that device, in both `netgen-compat` modes; NG-HIER-07, where netgen 1.5.327 leaves circuit 1's `buf` with no devices after the removal, is a decision deviation (`lvs-device-reduction` "Zero-valued device removal").

### Q-LVS-12: Report text used as a printf format
- Kind: bug
- Magic behavior: formatted two-column lines and blank separator lines are passed to the logger as the *format string*. A `%` in a net, pin or cell name produces garbage or a crash.
- Evidence: base/netcmp.c:1559, base/netcmp.c:1686, base/netcmp.c:2031
- Options: fix (print literally)
- Recommendation: fix (tier 1). Hefesto writes names literally.
- Resolution: fix — report text is written literally, never used as a format string (crash on `%`) (X-2 tier 1, 2026-11-07).

### Q-LVS-13: JSON file naming and escaping
- Kind: bug
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior:
  - **Naming.** The JSON name replaces the log name from its last `.`; a name with no `.` becomes `.json`. A `nolog` log name still produces a JSON file derived from it.
  - **Escaping.** Only backslashes are escaped. Quotes and control characters in names produce invalid JSON.
  - **Empty lists.** An empty `devices` list for one circuit writes `["", ]`.
- Evidence: tcltk/netgen.tcl.in:32-110
- Options: replicate | fix (append `.json` when there is no extension; full JSON escaping; valid empty lists)
- Recommendation: fix the escaping and empty lists (invalid output is data loss for consumers). Replicate the naming for names that have an extension, and append `.json` otherwise.
- Resolution: fix — JSON output uses full JSON string escaping and valid empty lists in both modes; the file name keeps netgen's rule when the given name has an extension, and `.json` is appended otherwise. Approved by the user 2026-11-22.
- Amendment (spec text, round 6, 2026-11-30; no decision change, `Resolution:` unchanged): `lvs-reports` "JSON file" now states this `Resolution:` (`.json` appended to a name without `.`, full JSON escaping, empty `devices` as an empty array) in place of netgen's naming and escaping, plus the capture-fixed JSON texts of NG-REP-02..-04; NG-REP-04's `comp.json` (invalid JSON from netgen) is a decision deviation under this entry.
- Amendment (round 8, R6-28): Status: approved 2026-12-01 (user decision with the recommended option; `docs/decisions/m9-decision-table.md` R6-28 (C); `Resolution:` unchanged)
- Resolution (amendment, approved 2026-12-01): the `M` written in `comp.json` for a series-merged device follows netgen's value with `netgen-compat` ON once a series capture case is recorded (until then the sum over all records); with it OFF a series chain counts once (`lvs-reports` "JSON file").
- Amendment (round 8 fix pass, R6-28 ON): Status: approved 2026-12-01 (unchanged; implemented 2026-12-02 from the capture NG-REP-08; the `Resolution:` above is unchanged)
- Resolution (amendment, approved 2026-12-01, implemented 2026-12-02): the `M` written in `properties` for a merged device counts a series chain once in both `netgen-compat` modes; NG-REP-08 (two series-merged 1k against one 3k) lists no `M`, where NG-REP-02 lists a parallel pair's `M` of 2 against 1.

### Q-LVS-14: `.include` home-directory expansion [platform]
- Kind: platform
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: `~/` uses `$HOME` and `~user/` uses the password database.
- Evidence: base/spice.c:800-835
- Options: platform alternative (map `~` to the user's Hefesto documents root; reject `~user`)
- Recommendation: platform alternative on iPadOS. Desktop keeps netgen behavior.
- Resolution: platform — on iPadOS a leading `~` in an `.include` path maps to the user's Hefesto documents root and `~user` is rejected with a diagnostic; desktop keeps netgen's home-directory expansion (X-4). Approved by the user 2026-11-22.

### Q-LVS-15: Environment variables in setup files [platform]
- Kind: platform
- Magic behavior: setup files read `$env(...)`, for example `NETGEN_COLUMNS` and `PDK_ROOT`.
- Evidence: tcltk/netgen.tcl.in:772-783; open_pdks setup files
- Options: platform alternative (`env` array backed by Hefesto settings, per decision X-4)
- Recommendation: platform alternative on all platforms, for determinism.
- Resolution: platform — the setup-file `env` array is backed by Hefesto settings on every platform (X-4, 2026-11-07).

### Q-LVS-16: Column widths: no validation and right-column overflow
- Kind: bug
- Status: approved 2026-11-07 (X-2 tier 1); deviation amendment approved 2026-11-28 (user decision, recommended option; `docs/decisions/m9-decision-table.md` R3-10 e)
- Magic behavior:
  - `format` with a width ≤ 0 reports an error but applies the widths anyway.
  - The right column is truncated at the *left* column width. When w2 < w1, a long right-column entry overruns the line netgen builds (memory corruption or a crash).
- Evidence: tcltk/tclnetgen.c:2073-2082, base/netcmp.c:1539-1545, base/netcmp.c:1582-1590
- Options: fix (reject widths ≤ 0; truncate the right column at its own width)
- Recommendation: fix (tier 1). With default and equal widths the output is identical.
- Resolution: fix — reject widths ≤ 0 and truncate the right column at its own width (buffer overflow); output is unchanged for default and equal widths (X-2 tier 1, 2026-11-07).
- Resolution (amendment, approved 2026-11-28): the `Resolution:` above stays, in both modes: a width at or below zero sets `Column width cannot be zero or less` and is not applied. The capture NG-SET-13 shows netgen applying `0 0`; the difference is a decision deviation, recorded for NG-SET-13 in `tests/golden/deviations.toml` (entry written by the LVS implementation team through `tools/golden/authoring/lvs_cases.py`). `lvs-setup-file` "Query and output commands available to setup files" now states Hefesto's behaviour and names the deviation. Approved by the user 2026-11-28 (R3-10 e).

### Q-LVS-17: Pin-match results −1 and −2 are never produced
- Kind: quirk
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: the pin matcher returns only 2, 1 or 0. The `lvs` branch that flattens a subcell on a −1 pin result, and the message `Attempt to match empty cell to non-empty cell.`, are unreachable.
- Evidence: base/netcmp.c:7636-8525, tcltk/netgen.tcl.in:672-686, tcltk/tclnetgen.c:3180-3186
- Options: replicate
- Recommendation: replicate (dead behavior). Document it in capability `lvs-hierarchy`.
- Resolution: replicate — pin-match results −1 and −2 are never produced; `lvs-hierarchy` documents them as dead values. Approved by the user 2026-11-22.
- Amendment (spec text, round 6, 2026-11-30; no decision change, `Resolution:` unchanged): `lvs-hierarchy` "Pin matching" adds what NG-PIN-03 and NG-PDK-01 show of results 1 and 0 (an unconnected extra subcell pin keeps result 1; the placeholder warning once per placeholder cell) and the proxy-pin names; −1 and −2 stay dead values.
- Amendment (round 8, R8-4): Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; `docs/decisions/m9-decision-table.md` R8-4 (A); the `Resolution:` above is unchanged)
- Resolution (amendment, approved 2026-12-02): with `netgen-compat` ON each circuit-2 pin of a forced placeholder pair that pairs with no circuit-1 pin is listed twice as `(no matching pin)` | `<pin>` (NG-PIN-10); with it OFF once; an unpaired circuit-1 pin once in both modes.
- Amendment (round 8 fix pass, R8-13): Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; option (A); was proposed, `docs/decisions/m9-decision-table.md` R8-13): the same doubling with `netgen-compat` ON for two cells without devices matched without `-force` and without a partition (NG-SET-09).
- Resolution (amendment, approved 2026-12-02): with `netgen-compat` ON each circuit-2 pin that pairs with no circuit-1 pin is listed twice as `(no matching pin)` | `<pin>` whenever each cell of the pair is a placeholder or holds no device, on every matching path (forced or not, with or without a partition: NG-PIN-10, NG-SET-09); with it OFF once; an unpaired circuit-1 pin once in both modes (R8-13 (A)).

### Q-LVS-18: Missing double property takes a garbage default during merging
- Kind: bug
- Magic behavior: when parallel/series merging compares records and one record lacks a double or value property, netgen does not use the property definition's double default but a meaningless value (the definition read as an integer).
- Evidence: base/netcmp.c:5096-5108
- Options: fix (use the double default)
- Recommendation: fix (tier 1, an uninitialized-style read). Golden case NG-PROP-10 records any divergence.
- Resolution: fix — use the double default of the property definition (garbage read) (X-2 tier 1, 2026-11-07).

### Q-LVS-19: List/JSON value for value-type and expression properties
- Kind: bug
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: in `-list`/`-json` property entries, a circuit-1 value of type `value` or `expression`, or a circuit-2 value of type `value`, is not converted. The previous list element (the key) is appended again.
- Evidence: base/netcmp.c:5447-5500
- Options: fix (write the numeric value, or `(unresolved expression)`)
- Recommendation: fix. It affects only structured output.
- Resolution: fix — list and JSON outputs write the numeric value of a value-type or expression property, or `(unresolved expression)`; only the structured outputs change, `comp.out` keeps netgen's text. Approved by the user 2026-11-22.
- Amendment (round 8, R8-11): Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; `docs/decisions/m9-decision-table.md` R8-11 (A); the `Resolution:` above is unchanged)
- Resolution (amendment, approved 2026-12-02): `M` is reported in the list result and `comp.json` as the merged count (each record without `M` counting 1) also for a class that declares no `M`, in both modes; it was `(no matching parameter)`.

### Q-LVS-20: Symmetry result missing from the log
- Kind: quirk
- Magic behavior: `verify only` reports `Circuits match with <k> symmetries.` to the console only. If symmetries survive resolution, `comp.out` ends with `Final result: ` and no verdict.
- Evidence: tcltk/tclnetgen.c:2697-2701, tcltk/netgen.tcl.in:705-715
- Options: replicate | fix (also log it)
- Recommendation: replicate behind the `netgen-compat` setting. The structured result always carries the status.
- Resolution: compat — the symmetry verdict goes to the console only and `comp.out` ends with `Final result: `, behind `netgen-compat`; the structured result always carries the status; with `netgen-compat` OFF, `comp.out` also records `Circuits match with <k> symmetries.` (X-2 tier 2 as amended by D-2, D-5, approved 2026-11-07, 2026-11-07).

### Q-LVS-21: Extra `.` line after a unique match
- Kind: quirk
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: `verify only` prints `Circuits match uniquely.` and then a separate line `.` when there are no property errors. Downstream scripts grep for this.
- Evidence: tcltk/tclnetgen.c:2710-2715
- Options: replicate
- Recommendation: replicate (exact format; tools depend on it).
- Resolution: replicate — the extra `.` line after a unique match is kept exactly, in both modes. Approved by the user 2026-11-22.

### Q-LVS-22: `ignore` without a keyword
- Kind: bug
- Magic behavior: `ignore <cell>` fails with a wrong-argument error. `ignore <x> <cell>`, where `<x>` is not `class` or `shorted`, behaves unpredictably (the option is left uninitialised).
- Evidence: tcltk/tclnetgen.c:2880-2916
- Options: fix (error `bad option`)
- Recommendation: fix (tier 1). Keep the wrong-argument error for the one-argument form.
- Resolution: fix — an unknown option word reports `bad option` instead of using an uninitialised option index; the one-argument form keeps its wrong-argument error (X-2 tier 1, 2026-11-07).

### Q-LVS-23: Pin matching writes to freed memory
- Kind: bug
- Status: approved 2026-11-07 (X-2 tier 1); rewording amendment approved 2026-11-27 (user decision, OI-3 of `docs/decisions/m9-paraphrase-review.md`; `docs/decisions/m9-decision-table.md` R3-4; same decided behaviour)
- Magic behavior: after the ports are paired, netgen's check for port connection errors writes to memory it has already released (use after free).
- Evidence: base/netcmp.c:8144, base/netcmp.c:8409
- Options: fix
- Recommendation: fix (tier 1). It has no effect on printed output.
- Resolution: fix — the check for port connection errors uses no released memory; printed output is unchanged (X-2 tier 1, 2026-11-07; reworded 2026-11-27, OI-3).

### Q-LVS-24: Placeholder test uses logical instead of bitwise AND
- Kind: bug
- Status: approved 2026-11-07 (X-2 tier 2 as amended by D-2, D-5); rewording amendment approved 2026-11-27 (user decision, OI-3 of `docs/decisions/m9-paraphrase-review.md`; `docs/decisions/m9-decision-table.md` R3-4; same decided behaviour)
- Magic behavior: the size-1-array pin-name equivalence is meant for placeholder cells. netgen applies it whenever circuit 2's cell has *any* of its cell attributes set (`lvs-netlist-input` "Netlist database model"), not only when it is a placeholder, so the relaxation applies far more often than intended.
- Evidence: base/netcmp.c:7935
- Options: replicate | fix (test the placeholder flag)
- Recommendation: replicate behind the `netgen-compat` setting, because it changes pin pairing results. Measure with golden case NG-PIN-06.
- Resolution: compat — the relaxation applies whenever circuit 2's cell has any attribute set, behind `netgen-compat`; with `netgen-compat` OFF, only to placeholder cells (X-2 tier 2 as amended by D-2, D-5, approved 2026-11-07; reworded 2026-11-27, OI-3).

### Q-LVS-25: Orphan-net summary printed with missing arguments
- Kind: bug
- Magic behavior: the console summary line for orphan nets is printed without its two count arguments (undefined behavior).
- Evidence: base/netcmp.c:540
- Options: fix
- Recommendation: fix (tier 1). It is console-only and not part of `comp.out`.
- Resolution: fix — print the orphan-net summary with its two counts (missing printf arguments) (X-2 tier 1, 2026-11-07).

### Q-LVS-26: No-connect pins merged as one net for parallel detection
- Kind: ambiguity
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: in non-top cells, all single-connection nets are treated as the same net when finding parallel devices. Devices whose open pins are unrelated can merge. Top cells are excluded.
- Evidence: base/netgen.c:3252-3300
- Options: replicate | fix
- Recommendation: replicate. It is intended behavior (`property parallel connected` disables it).
- Resolution: replicate — no-connect pins are merged as one net for parallel detection, as netgen intends; `property parallel connected` turns the merge off. Approved by the user 2026-11-22.

### Q-LVS-27: Running PDK setup scripts on iPadOS [platform]
- Kind: platform
- Magic behavior: setup files are arbitrary Tcl executed by netgen.
- Evidence: tcltk/netgen.tcl.in:503-526
- Options: platform alternative (the sandboxed Tcl of decision X-3; curated bundled setup files if App Review rejects user scripts)
- Recommendation: follow the X-3 fallback. Ship validated setup files for sky130A/B, gf180mcuD and sg13g2 in PDK packs.
- Resolution: platform — setup files run in the sandboxed Tcl on every platform; if App Review rejects user scripts, iPadOS uses the validated setup files bundled in curated PDK packs (X-3, hefesto-scripting, 2026-11-07).

### Q-LVS-28: Compatibility switch for netgen quirks
- Kind: ambiguity
- Magic behavior: n/a. This is a Hefesto policy question.
- Evidence: decision X-2; capability `hefesto-magic-compat-mode`
- Options: reuse `magic-compat` | add a separate `netgen-compat` setting (default ON)
- Recommendation: a separate `netgen-compat` setting, so LVS fidelity can be toggled independently of layout output.
- Resolution: decided by D-2 (2026-11-06): a separate `netgen-compat` project setting, default ON, defined in capability `hefesto-magic-compat-mode` next to `magic-compat` (X-2 amendment).
- Amendment (round 8, R8-1, R8-3, R8-6, R8-8, R8-9, R8-10): Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; `docs/decisions/m9-decision-table.md` R8-1, R8-3, R8-6, R8-8, R8-9, R8-10, each (A); the `Resolution:` above is unchanged)
- Resolution (amendment, approved 2026-12-02): a failed read takes no file number, in both modes (R8-1). With `netgen-compat` ON the compared value of a merged network uses the par rule over every record against a single record and the sum against a series chain; OFF the electrical value (R8-3; ON against a series chain not yet implemented). With ON a class instanced inside itself prints netgen's `Fatal:` line, stops the read and keeps what was read; OFF the read fails and is rolled back (R8-6). Indices of `{name index}` pin lists count from 1 in both modes (R8-8). With ON the `Parallelized instances disagree on pin connections` block has no `<i1> vs. <i2>:` header and names each pin by its net; OFF keeps the header and the class pin name (R8-9). OFF folds `M` and `S` into each record and reads the markers as series terms and parallel branches (R8-10).
- Amendment (round 9, R8-3 implementation; `docs/decisions/m9-decision-table.md` "Round 9 (2026-12-02)"; the `Resolution:` lines above are unchanged): with `netgen-compat` ON a network whose partner is a series chain is now summed over every record (NG-HIER-08: 4000), each record counting `M` x `S` times (row R9-CORE-1 for an `M` read from the netlist); capture P8-4 (NG-PROP-19 to -23) agrees, a parallel pair against a chain being summed too.

### Q-LVS-29: `equate classes -unique` uses a random suffix
- Kind: quirk
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Magic behavior: a fresh class identity is made by hashing the name plus a pseudo-random uppercase letter. The letter depends on the generator state, which depends on everything compared before.
- Evidence: base/netcmp.c:7290-7312
- Options: replicate | fix (a deterministic unique identity)
- Recommendation: fix. The identity is not observable except through collisions (see Q-LVS-4).
- Resolution: fix — `equate classes -unique` uses a deterministic unique identity drawn from the seeded generator of Q-LVS-4 instead of a random suffix. Approved by the user 2026-11-22.

### Q-LVS-30: How the two-team clean-room process applies to the `lvs-*` specs
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan, `openspec/changes/m9-lvs-simulation` design D2; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- Magic behavior: n/a, because this is a Hefesto process question. The header of this file says that the entries' "Evidence" cites netgen source, so the eight `lvs-*` specs were written by reading GPL source. netgen's `Copying` file is GNU GPL version 1 text. The approved requirement "Two-team clean-room process for specs written from GPL source" in `hefesto-licensing` already applies: it covers any Hefesto spec "written by reading GPL source". Its "Today this covers" list, its `(xschem ref: ...)` rule and its scenarios name only xschem, so the question is how it is applied to netgen, not whether.
- Evidence: this file's header; `openspec/specs/hefesto-licensing/spec.md` (Requirements "Clean-room rule for GPL-sourced behavior" and "Two-team clean-room process for specs written from GPL source"); `docs/contributing/cleanroom.md`; `docs/decisions/m8-decision-table.md` (J-1)
- Options:
  - (a) Apply the M8 process to LVS as it stands:
    - a spec team and an implementation team (roles, not names, for agents);
    - a MODIFIED delta of the requirement that adds the eight `lvs-*` capabilities and this file to its list, extends the source-trace rule to `(netgen ref: ...)` and adds netgen scenarios;
    - a roster rule: a session that read netgen source does not work on the `lvs` command (LVSCMD) or on schematic-driven LVS (SCHEMSIM task 16.3);
    - a paraphrase review of the eight `lvs-*` specs and this file before any LVS implementation starts;
    - `check_cleanroom.py` extended to detect netgen's GPL header and `netgen ref:` traces;
    - golden inputs authored by Hefesto only.
  - (b) Rewrite the `lvs-*` specs using only netgen's public reference manual and black-box runs, so that the requirement no longer applies to them.
  - A single team working from the specs is not an option: it would break the approved requirement.
- Recommendation: (a). The LVS specs were written from source in the same way as the schematic specs, and the M8 process and checks already exist. (b) would discard work that has already been reviewed.
- Resolution: other — option (a), the M8 two-team process applied to netgen: an LVS spec team and an LVS implementation team (roles, not names, for agents); the MODIFIED `hefesto-licensing` requirement "Two-team clean-room process for specs written from GPL source" adds the eight `lvs-*` capabilities, this file and the `(netgen ref: ...)` traces; roster rule: a session that read netgen source is on the LVS spec team for the whole milestone and never takes the LVS command (LVSCMD, task 12) or schematic-driven LVS (SCHEMSIM task 16.3); a paraphrase review of the eight `lvs-*` specs and this file before LVS implementation starts; `check_cleanroom.py` extended to netgen's GPL header and `netgen ref:` traces; Hefesto-authored golden inputs only; the counsel review joins the Desktop 1.0 item. Approved by the user 2026-11-22.

### Q-LVS-31: The IHP netgen setup file is `ihp-sg13g2_setup.tcl`
- Kind: doc-mismatch
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- Magic behavior: n/a (PDK data).
  - IHP-Open-PDK @ `5e6d592e` installs `ihp-sg13g2/libs.tech/netgen/ihp-sg13g2_setup.tcl`.
  - The "Purpose" section of `lvs-setup-file` names `sg13g2_setup.tcl` instead, and `tests/golden/LVS/CASES.md` refers to an "sg13g2" setup file.
  - The bare-name rule (`<PDK>_setup.tcl`) in the `lvs-command` requirement "Setup file and input resolution" finds the file only when the PDK name is `ihp-sg13g2`. That is the name the PDK manager uses.
- Evidence: GitHub contents API for `IHP-GmbH/IHP-Open-PDK` `ihp-sg13g2/libs.tech/netgen` @ `5e6d592e4002946a4616f798c357f0f3c06cf3b6`; `openspec/specs/lvs-setup-file/spec.md` (Purpose); `openspec/specs/lvs-command/spec.md` (Requirement "Setup file and input resolution")
- Options: (a) correct the spec and golden texts to `ihp-sg13g2_setup.tcl`, and add a bare-name scenario for `ihp-sg13g2`; (b) also accept `sg13g2` as an alias of the PDK name when looking up the setup file; (c) leave the text as it is.
- Recommendation: (a). The file name comes from the PDK. An alias would be a name that exists only in Hefesto and that netgen users do not type.
- Resolution: fix (doc) — option (a): the spec and golden texts name the installed file `ihp-sg13g2_setup.tcl`, and `lvs-command` gains a bare-name scenario for PDK `ihp-sg13g2`; no `sg13g2` alias is added. Approved by the user 2026-11-22.

### Q-LVS-32: Layout side of `lvs -layout` extracts incrementally
- Kind: ambiguity
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- Magic behavior: n/a.
  - Step 1 of the `lvs-command` requirement "Layout netlist from extraction" extracts "as `extract all` would".
  - Design D18 of the M7 plan gives M9 `extract::ensure_extracted` instead. It re-extracts only stale or missing cells and their parents, as Magic's `extract` does. Magic's `extract all` ignores timestamps.
- Evidence: `openspec/specs/lvs-command/spec.md` (Requirement "Layout netlist from extraction"); `openspec/changes/archive/2026-11-30-m7-extraction/design.md` D18; Magic `extract/ExtMain.c:284-299`, `:360-384`
  - Magic's incremental check (`extTimestampMisMatch`, `extract/ExtMain.c:968-990`) compares only the `timestamp` line of the `.ext` file with the cell's timestamp. A `.ext` file written under another extract style or technology therefore looks current, although its `tech` and `style` lines (`extract/ExtCell.c:573-582`) say otherwise.
- Options: (a) extract incrementally with `ensure_extracted`, treating a `.ext` file as stale when it is missing, when its timestamp differs, or when its `tech` or `style` line differs from the current ones (an open item against M7's `ensure_extracted`); the netlist equals the `extract all` netlist whenever the `.ext` files are current; (b) always run `extract all`; (c) a setting, defaulting to incremental.
- Recommendation: (a). For an up-to-date hierarchy the result is the same, and LVS reruns on large layouts become fast. The header check closes the one case in which Magic's timestamp check would accept a file that `extract all` would not produce. A user who wants a full re-extraction can run `extract all` first.
- Resolution: other — option (a): `lvs -layout` extracts incrementally through `extract::ensure_extracted` (m7-extraction D18); a `.ext` file is stale when it is missing, when its timestamp differs, or when its `tech` or `style` line differs from the current ones (an open item against M7's `ensure_extracted`); with current `.ext` files the netlist equals the `extract all` netlist. Approved by the user 2026-11-22.
- Resolution (amendment, approved 2026-12-01; R5-7 (b) of `docs/decisions/m9-decision-table.md`, user decision with the recommendation; recorded by the GOLDEN/DECIDE workstream of M9 round 7, append only): a cell whose `.ext` is stale only by its `tech` or `style` line is re-extracted alone; its parents are re-extracted only when their own file is stale (an edited cell's parents are, by Magic's timestamp update), since a parent's file is written under the current technology and style and stays valid. Both `magic-compat` modes. Spec: `lvs-command` "Layout netlist from extraction", scenario "One cell written under another technology".

### Q-LVS-33: Name map from the layout netlist back to layout objects
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- Magic behavior: n/a.
  - Three requirements need a map from every device instance and net name in the generated SPICE back to the layout objects: "Layout netlist from extraction" and "Cross-probing" in `lvs-command`, and "Net name map" in `simulation-netlist-preparation`.
  - M7's `netlist::spice::render` returns only the text (`src/core/include/hefesto/netlist/spice/spice.hpp:44-45`).
  - M8's `schem::netlist` returns no map of instances or nets (`src/core/include/hefesto/schem/net/netlist.hpp:99-107`).
  - M7 design D18 makes any change to these entry points after M7 exits an open item for M9.
- Evidence: the files above; `openspec/changes/archive/2026-11-30-m7-extraction/design.md` D18 ("Stability")
- Options:
  - (a) Add entry points without changing the existing ones:
    - `netlist::spice::render_with_map`, and a `NameMap` field in `schem::NetlistResult`;
    - the map takes each net name to a hierarchical node with one layout point or schematic wire, and each device name to a use path and device location or to a schematic instance;
    - it is filled by the code that already chooses the names;
    - the existing `render` stays unchanged.
  - (b) M9 rebuilds the map by flattening the `.ext` files again with `extflat` and matching the names.
  - (c) Parse the names back out of the SPICE text.
- Recommendation: (a). The netlister is the only place that knows why a name was chosen (renumbering, `global` merges, case collisions). (b) would duplicate that logic, and (c) cannot recover positions.
- Resolution: platform — option (a): additive entry points `netlist::spice::render_with_map` and a `NameMap` field in `schem::NetlistResult` (`NetlistResult::names`), filled by the code that chooses the names; each net name maps to a hierarchical node with one layout point or schematic wire, each device name to a use path and device location or a schematic instance; the existing `render` is unchanged. They are written by the MAPS workstream (design Open Question 4 (a)). Approved by the user 2026-11-22.

### Q-LVS-34: LVS threading
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`); second-run amendment approved 2026-11-28 (user decision, recommended option; `docs/decisions/m9-decision-table.md` R3-11)
- Magic behavior: netgen compares one cell pair at a time on one thread. The `lvs-command` requirement "Execution model" requires a background worker. The `hefesto-architecture` requirement "Concurrency model" requires parallel results to equal single-threaded results.
- Evidence: `openspec/specs/lvs-command/spec.md` (Requirement "Execution model"); `openspec/specs/hefesto-architecture/spec.md` (Requirement "Concurrency model"); netgen reference manual (http://opencircuitdesign.com/netgen/reference.html)
- Options:
  - (a) One background worker per run. Each pair is compared single-threaded in queue order. The comparison state holds no globals, so pairs can run in parallel later.
  - (b) Compare the independent pairs of one hierarchy level in parallel, and write the reports in queue order.
  - (c) Parallel refinement inside a pair.
- Recommendation: (a) in M9. The report order and the pseudo-random choices of Q-LVS-4 and Q-LVS-29 stay deterministic without extra work. (b) is a later optimisation that needs no format change.
- Resolution: platform — option (a): one background worker per LVS run; each cell pair is compared single-threaded in queue order, and the comparison state holds no globals, so pairs can run in parallel later without a format change. Approved by the user 2026-11-22.
- Resolution (amendment, approved 2026-11-28): one run per document at a time. The headless tool and the core command API refuse a second `lvs` on a document whose run is in progress with `LVS-CMD-008`; the GUI offers to replace the running run after confirmation, through its non-blocking entry; runs are never queued (`lvs-command` "Execution model"). Approved by the user 2026-11-28 (R3-11).

### Q-LVS-35: LVS performance target
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- Magic behavior: n/a. The `hefesto-performance` requirement "Batch throughput relative to Magic" has no LVS line, and netgen is the reference tool for LVS.
- Evidence: `openspec/specs/hefesto-performance/spec.md` (Requirement "Batch throughput relative to Magic"); `tools/golden/container/Containerfile` (netgen is built in the capture image)
- Options:
  - (a) Callgrind instruction counts on the x86_64 runner:
    - at most netgen 1.5.327's count on each of three reference workloads: the `sky130_fd_sc_hd` library cell by cell, a 50k-device flat block, and a hierarchical 1M-device block;
    - after that, at most the recorded baseline + 2 %;
    - netgen is only run as a subprocess in the benchmark job.
  - (b) Wall time against netgen, reported for information only.
  - (c) Absolute wall-time targets on the M3 Pro.
- Recommendation: (a). The requirement already uses this method for DRC, GDS and extraction. Running the netgen binary to measure it does not involve its source.
- Resolution: platform — option (a): Callgrind instruction counts on the x86_64 runner, at most netgen 1.5.327's count on the three reference workloads (`sky130_fd_sc_hd` cell by cell, a 50k-device flat block, a hierarchical 1M-device block), then at most the recorded baseline + 2 %; netgen runs only as a subprocess in the benchmark job. Approved by the user 2026-11-22.

### Q-LVS-36: LVS input and run limits
- Kind: bug
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`); addition `LVS-READ-025` approved 2026-11-26 (raised by LVSREAD in round 1; approved under the user's standing rule for crafted-input resource limits in both modes, with the recommended values)
- Magic behavior: the netgen manual states no limits. Deep `.include` chains, very long continuation lines and deep hierarchies are bounded only by memory and stack. A crash or hang must be fixed in both `netgen-compat` modes (X-2 tier 1).
- Evidence: `openspec/specs/lvs-netlist-input/spec.md` (Requirements "SPICE lexical structure" and "Globals, includes and parameters"); `openspec/specs/lvs-hierarchy/spec.md`; decision X-2
- Options:
  - (a) Fixed limits in both modes. Each has its own diagnostic, and exceeding one ends the run as `error`:
    - include depth 64;
    - one logical line (after continuations) 16 MiB;
    - one name 4 KiB;
    - hierarchy depth 256, with iterative traversal and no recursion;
    - 50 million devices per run.
  - (b) Memory-only limits: the run fails when an allocation fails.
  - (c) Configurable limits, with (a)'s values as defaults.
- Recommendation: (c) with (a)'s defaults. Every PDK and golden input is far below these limits, and hostile inputs fail with a message instead of a stack overflow.
- Resolution: fix — option (c): configurable limits in both modes, with option (a)'s values as defaults (include depth 64; one logical line 16 MiB; one name 4 KiB; hierarchy depth 256 with iterative traversal; 50 million devices per run); each has its own diagnostic, and exceeding one ends the run as `error`. Approved by the user 2026-11-22.
- Resolution (addition, approved 2026-11-26): fix, in both modes — one read also stops with `LVS-READ-025` after 65,536 `.INCLUDE` reads, and once the files it includes hold more than 64 times the logical-line limit in bytes (1 GiB with the default limit), so an include tree that multiplies below the depth limit cannot make a read run for hours; these two guards follow from the limits above and are not separate settings. The include depth counts the top file (the top file is depth 1, so the default allows 63 nested includes). The device limit counts every instance of the netlist database the read adds to (all files read into it), not the instances of one file. `lvs-netlist-input` "Input limits" states this with four scenarios. Approved under the user's standing rule 2026-11-26.
- Amendment (round 8, R8-12 and R8-14): Status: approved 2026-12-01 (R8-12) and 2026-12-02 (R8-14) under the user's standing rule of 2026-11-25 for crafted-input resource limits in both modes (`docs/decisions/m9-decision-table.md` R8-12, R8-14; the `Resolution:` above is unchanged)
- Resolution (amendment, approved under the standing rule): one setup evaluation makes at most 256 `readnet`/`readlib` reads (`LVS-SETUP-006` past it; lowerable, capped at 512) (R8-12); one structural Verilog read makes at most 65536 generate-loop iterations (`LVS-READ-028`; it was 16777216; lowerable, capped at 131072) (R8-14). Both modes.

- Amendment (LVS-F1, 2026-12-16): one structural Verilog read also takes at most 65536 tokens inside generate loops (`LVS-READ-028`; lowerable, capped at 131072); recorded in row LVS-F1 below. Both modes.

## Round 9 rows (M9, 2026-12-02)

Behaviours no Q-row covered, raised by M9 round 9 (`docs/decisions/m9-decision-table.md` "Round 9 (2026-12-02)", "Rows of round 9", which holds each row's question, options and tests) and approved with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation).

### R9-CORE-1: a record with `M` > 1 summed against a series chain
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (A): with `netgen-compat` ON every record counts `M` x `S` times in series in the sum against a series chain (R8-3), whatever the origin of `M`; OFF unchanged. Capture P9-1 is added to the next capture batch.

### R9-CMD-1 to R9-CMD-4: the `--netgen` console texts
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: (A) for each: with `netgen-compat` ON the console copies netgen's banner (R9-CMD-1), the `Will not flatten these subcells: <entries>` announcement (R9-CMD-2), the undefined-cell warnings on stdout (R9-CMD-3) and the `Logging to file "<log>" enabled|disabled` texts (R9-CMD-4); OFF prints one Hefesto banner line, no announcement, the warnings on stderr and no log texts.

### R9-CMD-5: probe hierarchy levels (standing rule for crafted-input limits)
- Status: approved 2026-12-02 under the standing rule of 2026-11-25 (both modes, the recommended value)
- Resolution: `lvs probe` peels at most 512 hierarchy levels of one probed name (`lvs::kMaxProbeLevels`). Past it the rest of the name is looked up as a plain name only, so the probe normally fails with LVS-CMD-011 `no layout counterpart`; failed lookups are remembered per probe (M9 R9 fix pass).

### R9-CORE-2: R8-13 for a cell whose only instances are subcircuit calls
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (M9 round 9 fix pass; implemented as recommended); question, options and tests in `docs/decisions/m9-decision-table.md` "Rows of round 9").
- Resolution: (A); reopen if the next capture batch shows a cell whose only instances are subcircuit calls doubling its pins.
- Recommendation: (A): R8-13 doubles the unpaired circuit-2 pins only of cells that hold no instance at all; a cell whose only instances are subcircuit calls lists them once in both modes. A capture of that shape goes into the next capture batch.

### R10-BETA-2: the NG-RED-04 capture compared with a tolerance of 100 %
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed in the round-9 findings. Options in `docs/decisions/m9-decision-table.md` "Round 10".
- Resolution: (A): NG-RED-04 and NG-RED-07 replay with a 100 % tolerance on the compared property value of the 2x2 network only (exit status, verdict and every other line exact) until the R6-5 (A) ON reconciliation order is settled; the deviation entry is the LVS replay owner's (open item of round 10).

### R10-PERF-1: the `cells` workload of `lvs-bench` (Q-LVS-35)
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): a generated library of 400 standard-cell-like subcircuits stands in for `sky130_fd_sc_hd` until a pinned data set holds its SPICE netlist; base scripts start and quit the tool, op scripts run `lvs`, so reading and setup evaluation count in both tools' op.

### R10-PERF-4: which `lvs-bench` workload runs only on the schedule (Q-LVS-35)
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): `flat50k` (netgen 1 766 s, Hefesto over 3 h under callgrind) runs only on the schedule and `workflow_dispatch`; `hier1m` (netgen 9 s under callgrind) runs on pull requests that touch LVS. Measurements in `docs/decisions/m9-decision-table.md` "Round 10".

### R10-LVS-2, R10-LVS-4, R10-LVS-5, R10-LVS-6: `--netgen` console and probe behaviours of round 10
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration). Question and options in `docs/decisions/m9-decision-table.md` "Rows of round 10 recorded at integration".
- Resolution: (A) for each. R10-LVS-2: with `netgen-compat` ON the reader's undefined-subcircuit and case-sensitivity notes go to stdout uncounted; OFF counted warnings on stderr. R10-LVS-4: ON prints `No more changes can be made to series/parallel networks.` only when both networks hold several records and one carries a series marker; OFF whenever more than one reconciliation round ran. R10-LVS-5: ON keeps the session's netlist database across `lvs` runs (files numbered across the session, no second read, no Magic `reset`); OFF reads both files again per run and keeps `reset`. R10-LVS-6 (both modes): probing a schematic object without a layout partner returns its own schematic places with the note `no layout counterpart`; `LVS-CMD-011` only when there is no place.

### Q-LVS-37: NG-CMD-01 console output (records R10-LVS-7)
- Kind: other
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration). Question and options in `docs/decisions/m9-decision-table.md` "Rows of round 10 recorded at integration".
- netgen behavior: NG-CMD-01's capture reads the extracted netlist `inv_ext.spice` (`Reading netlist file inv_ext.spice`); Hefesto's replay runs `lvs -layout`, extracting the layout in the same session, so its stdout holds Magic's extraction lines and `Reading layout cell` instead.
- Evidence: `tests/golden/LVS/cases/NG-CMD-01`; lvs-command "Layout netlist from extraction"
- Options: (A) a decided deviation by design; (B) keep it deferred.
- Recommendation: (A).
- Resolution: (A): NG-CMD-01's `stdout.txt` is an approved deviation (`tests/golden/deviations.toml` `[NG-CMD-01]`, `lvs_cases.COMP_DECIDED`); every other output of the case is compared. Both modes.
## Fuzz-hardening rows (2026-12-16)

Crafted-input limits found by the CI fuzz job, approved with the recommended value under the user's standing rule of 2026-11-25 (both modes).

### LVS-F1: tokens taken inside generate loops per Verilog read (standing rule for crafted-input limits)
- Kind: bug
- Status: approved 2026-12-16 under the standing rule of 2026-11-25 (both modes, the recommended value)
- Magic behavior: n/a (netgen's Verilog reader has no generate-loop limit; a loop whose condition never fails runs until memory runs out). A hang is fixed in both `netgen-compat` modes (X-2 tier 1).
- Evidence: `fuzz_lvs_verilog` timeout on PR #199 (`tests/fuzz/corpus/fuzz_lvs_verilog/regression-generate-for-always-true.raw`, 354 bytes): `for (i = 0; !i < 3; i = i + 1)` never ends because `!i` is 0 or 1, each iteration elaborates two instances, and the read stopped only at the 65536-iteration limit (R8-14): 15.8 s in a macOS Debug ASan build of the harness, more than libFuzzer's 10 s. The iteration limit does not bound the size of an iteration's body, and the generate-loop token limit (R6-9) credits what an iteration elaborates.
- Options:
  - (a) A budget of tokens taken inside generate loops per read: every token the reader takes while it expands a generate loop counts once, nested loops and generate `if` included, with no credit for what is elaborated; checked before each iteration of every loop.
  - (b) Lower the generate-loop iteration limit to 4096 (does not bound the body size, so a larger body still multiplies).
  - (c) A budget of instances elaborated inside generate loops (misses loops that elaborate nets only or skip large branches).
- Recommendation: (a) with a default of 65536 tokens per read (lowerable, capped at 131072 by the twice-the-default rule). The crafted input then stops in 0.2 s in the same ASan build, and nested loops of 1000000 x 1000000 iterations, a loop of 2147483647 iterations, a generate `if` inside an endless loop and an endless loop with a 300-instance body all stop in under 0.4 s per harness run. A loop of about 4000 iterations of a one-instance body still reads; structural netlists from synthesis hold no generate loops.
- Resolution: (a), 65536 tokens per read (`ReadLimits::generate_work`); past it the read stops with `LVS-READ-028` (`Verilog limit of 65536 tokens read inside generate loops per read exceeded`). The R8-14 scenario now lowers the iteration limit, and the R6-9 scenario reads 1024 productive iterations with the token limit lowered to 1024. Spec: `lvs-netlist-input` "Input limits" (new item, scenario "Tokens taken inside generate loops per read"). Test: "LVS-F1: tokens taken inside generate loops are limited per read in both modes".

## Round 11 rows (M9 `--netgen` console, 2026-12-22)

### R11-LVS-1 to R11-LVS-6, R11-LVS-8: console and reader behaviours of round 11
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-11 integration). Question, options and tests in `docs/decisions/m9-decision-table.md` "Rows of round 11 recorded at integration".
- Resolution: (A) for each. R11-LVS-1: with `netgen-compat` ON the duplicate-cell lines go to stdout uncounted (NG-READ-05); OFF counted warnings on stderr. R11-LVS-2: ON the console `log start|end` print `Logging to file "<f>" enabled|disabled` (NG-REP-05); OFF nothing. R11-LVS-3: ON a missing setup file's error is printed between empty lines (NG-SET-02); OFF the line alone. R11-LVS-4: a failed top-level `readnet` prints its message and returns `-1` in both modes; ON names a missing SPICE file `Error in SPICE file read: No file <f>` (NG-READ-01). R11-LVS-5: ON a failed cell lookup's result ends in a line end (NG-SET-03, NG-READ-13). R11-LVS-6: a class keeps the keys its calls and cards pass (`Cell::call_keys`); ON `property add` of such a key prints `Device <c> already has property named "<k>"`; both modes warn `LVS-READ-030` on a call parameter the defined subcircuit does not declare. R11-LVS-8: ON the `-list` and `comp.json` pin pairs follow netgen's net order (NG-REP-01); OFF port order.

### R11-LVS-7: the SPICE reader's warning summary and cap with `netgen-compat` ON
- Kind: other
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-11 integration). Not implemented yet: the lvs-netlist-input text belongs to the LVS spec team (cleanroom.md).
- netgen behavior: NG-READ-03, -04, -07 and -08 print neither `File <f> read with <n> warnings.` nor a warning cap (NG-READ-03 prints all 102 `Badly formed line in input.` lines), and they add `line number <n> = '<line>'` after the `.ENDS`, parameter-mismatch and self-instance warnings.
- Evidence: `tests/golden/LVS/cases/NG-READ-03`, `-04`, `-07`, `-08`; lvs-netlist-input "SPICE lexical structure", scenario "Warnings counted per file".
- Options: (A) ON copies netgen (no summary, no cap, the `line number` lines); OFF keeps the spec's summary and cap; (B) keep the spec text in both modes and record the three cases as decided deviations.
- Recommendation: (A).
- Resolution: (A). Until the spec team amends the scenario and the implementation team lands it, NG-READ-03, -04 and -08 stay recorded deviations.

### Q-LVS-38: LVS cross-check with ohmic
- Kind: other
- Status: approved 2027-01-01 (proposed 2027-01-01 by the change `ohmic-engines`; approved by the user as recommended, its decisions D1 and D6)
- netgen behavior: n/a. Hefesto's verdicts are compared with those of ohmic, a program independent of Hefesto.
- Options: (a) the job only reports for two weeks, then a failure blocks a merge; (b) it blocks from the start; (c) it never blocks.
- Recommendation: (a).
- Resolution: other — option (a). P-5 names ohmic as the intended LVS engine.

### Q-LVS-39: provenance of ohmic's LVS
- Kind: other
- Status: answered 2027-01-01 by the user, the author of ohmic (raised the same day as D5 of the change `ohmic-engines`)
- netgen behavior: n/a. netgen is under the GPL, and Hefesto's own LVS is clean-room (Q-LVS-30).
- Options: (a) ohmic's authors state that its LVS was written without netgen's source; (b) they state that the source was used, and counsel reviews it before any product use.
- Recommendation: ask ohmic's authors. The cross-check in CI runs ohmic as a separate program and does not depend on the answer.
- Resolution: other — option (a). ohmic's LVS was written without netgen's source; netgen was used only to validate its results. This is the recorded answer that `hefesto-licensing` "Process boundary for external engines" asks for before a product binary contains ohmic's LVS.
