# Open Questions: NETLIST area

These entries cover the capabilities `ext-flattening-read`, `ext-flattening-hierarchy`, `ext-flattening-names`, `netlist-spice-options`, `netlist-spice-devices`, `netlist-spice-hierarchy`, `netlist-sim`, `netlist-extcheck`, `extresist-command`, `extresist-network` and `extresist-output`. The Magic reference is commit fc5daa9e (8.3.694).

### Q-NETLIST-1: Coupling-capacitor order depends on memory addresses
- Kind: platform
- Magic behavior: flat coupling capacitances are accumulated in a hash table whose key is the pair of node addresses. The lower address is stored first. Both the order of the `C` lines and which node is printed first therefore depend on the allocator, and are not reproducible even between Magic builds.
- Evidence: extflat/EFflat.c:1140-1150, extflat/EFvisit.c:629-650, extflat/EFhier.c:681-700
- Options: replicate (impossible) | fix (deterministic order: by first-creation order of the node pair, with terminals in canonical-name order)
- Recommendation: fix with a documented deterministic order. Golden comparison of `C` coupling lines must be order-insensitive and symmetric in the two terminals. The capacitor counter values in the names then differ, so compare after renumbering.
- Resolution: fix — address-keyed order: coupling capacitors are written in the documented deterministic order and golden comparison is order-insensitive and symmetric in the terminals (X-1 memory-address order, as amended by D-1, 2026-11-07).

### Q-NETLIST-2: Output order inherits Magic's hash-table internals
- Kind: quirk
- Magic behavior: device order, subcircuit and instance order, flatten order, and implicit port numbering come from iterating chained hash tables. These use a specific string hash, power-of-two bucket counts, prepend-on-insert, and growth by a factor of 4.
- Evidence: utils/hash.c:218-262, utils/hash.c:405-470, utils/hash.c:492-530, extflat/EFdef.c:256-272
- Options: replicate (emulate the table exactly) | fix (sort by key)
- Recommendation: replicate. It is required for line-by-line identical netlists. Encapsulate it as a `MagicOrderedTable` utility. Bytes ≥ 0x80 in keys hash differently on signed-char and unsigned-char platforms in Magic; Hefesto should use signed char, as on x86-64 Linux, and record this.
- Resolution: decided by X-1 as amended (2026-11-06, D-1): replicate. The table is defined once in capability `hefesto-output-determinism` (requirement "Magic string hash table"), with signed key bytes.

### Q-NETLIST-3: `ext2spice rthresh` has no effect
- Kind: doc-mismatch
- Magic behavior: the value is stored in the resistance threshold but is never consulted by the SPICE writer. All explicit resistors are written.
- Evidence: ext2spice/ext2spice.c:840, ext2spice/ext2spice.c:4041-4060
- Options: replicate | fix (filter resistors below the threshold)
- Recommendation: replicate, and document the option as inert.
- Resolution: n/a — spec follows Magic's code; documentation is wrong (D-5, 2026-11-07).

### Q-NETLIST-4: Flat CDL/value writer prints resistance for an unnamed `c` parameter
- Kind: bug
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: in flat mode, an unnamed `c` parameter writes the device resistance instead of the capacitance. Hierarchical mode writes the capacitance.
- Evidence: ext2spice/ext2spice.c:2128-2134 vs ext2spice/ext2hier.c:158-163
- Verified 2026-11-13: Confirmed. In ext2spice/ext2spice.c:2131-2136 (spcWriteValue, flat), case 'c' writes dev->dev_res. The hierarchical writer at ext2spice/ext2hier.c:158-163 writes dev->dev_cap.
- Options: replicate | fix | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. ON: the flat writer writes the device resistance for an unnamed `c`, as Magic does. OFF: it writes the capacitance, matching hierarchical mode. This is a wrong output value, so the compat rule applies. Hierarchical mode writes the capacitance in both modes. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON the flat SPICE writer writes the device resistance for an unnamed `c` parameter, as Magic does; with it OFF the capacitance, as hierarchical mode does in both modes. Approved 2026-11-13.

### Q-NETLIST-5: Flat-mode tee for `rsubckt` never writes its second half
- Kind: bug
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the code that writes the `X<n>B` line comes after a `break`, so it is unreachable. Flat output has only `X<n>A` with half the length. Hierarchical output writes both halves.
- Evidence: ext2spice/ext2spice.c:3056-3100
- Verified 2026-11-13: Confirmed. In ext2spice/ext2spice.c:3051-3056 the subckt case ends with `break;`, so the X<n>B block at :3058-3100 is unreachable. In flat mode the first half (X<n>A, :2890/:2914) is written with l/2 (:2988-2995) between source and body, and the drain side is never connected. ext2hier.c:1000 writes the B half. Resistor tee is off by default (esDoResistorTee = FALSE, :54).
- Options: replicate | fix (write the B half as in hierarchical mode) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. ON: flat tee output writes only X<n>A, as Magic does. OFF: write the X<n>B half as hierarchical mode does, including zeroing the body node's cap when a substrate pin is written. This bug changes the netlist, so the compat rule applies, and it only shows with `ext2spice resistor tee` in flat mode. Release notes: with ON, the flat tee leaves the drain open.
- Resolution: compat — with `magic-compat` ON flat `resistor tee` output writes only X<n>A, as Magic does; with it OFF it also writes X<n>B as hierarchical mode does, zeroing the body node's cap when a substrate pin is written. Approved 2026-11-13.

### Q-NETLIST-6: Flat merge multipliers desynchronize on 1-terminal devices
- Kind: bug
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the merge pre-pass skips devices with fewer than 2 terminals without reserving a multiplier slot. The output pass consumes a slot for every device with at least one terminal. Later devices then read the wrong multiplier, so a device can be dropped or receive a wrong `M=`.
- Evidence: ext2spice/ext2spice.c:4730-4734, ext2spice/ext2spice.c:2725-2727
- Verified 2026-11-13: Confirmed, and it is worse than the entry says. devMergeVisit (ext2spice/ext2spice.c:4726-4730) returns before addDevMult (:4534) for dev_nterm < 2. spcdevVisit (:2731) does devIsKilled(esFMIndex++) for every device with nterm ≥ 1. devIsKilled (:2583-2587) and getCurDevMult (:2626-2628) do not check bounds. Every 1-terminal device moves later devices one slot off. Reads past the last written slot are uninitialised, or out of bounds once the index passes esFMSize: undefined behaviour. This only happens with `ext2spice merge` on (default off, :96-97).
- Options: replicate | fix (index by device identity)
- Recommendation: fix. Both modes: key each device's merge multiplier and killed flag to the device itself, so devices with exactly one terminal take part in no merge, are never killed and are written with M = 1 (devices with no terminals are never written, ext2spice.c:2727-2728). Magic's misindexing drops devices or assigns the wrong M, and can read uninitialised or out-of-bounds memory, so it is X-2 tier 1 and cannot be reproduced reliably. Netlists with no 1-terminal devices are identical to Magic's.
- Resolution: fix — in both modes each device's merge multiplier and killed flag are keyed to the device, so devices with exactly one terminal take part in no merge and are written with M = 1 (X-2 tier 1; Magic's misindexing is undefined behaviour). Netlists without 1-terminal devices match Magic. Approved 2026-11-13.

### Q-NETLIST-7: Terminal area/perimeter divided by M only in scale mode
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: with `.option scale`, `ad/as/pd/ps` are divided by the merge multiplier. Without it they are not.
- Evidence: ext2spice/ext2spice.c:3760-3788, ext2spice/ext2spice.c:3870-3883
- Verified 2026-11-13: Confirmed. In ext2spice/ext2spice.c:3762-3786 (spcnAP) and :3849-3862 (spcnAPHier), when esScale < 0 (the `.option scale` mode, :1055-1062, default on) the code writes 1e-12·A·s²/m and 1e-6·P·s/m. Otherwise it writes the values times esScale with no /m. m differs from 1 only when merging is on (default off).
- Options: replicate | fix (always divide) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. ON: divide by m only in scale mode, as Magic does. OFF: divide by m in both modes, so that M·ad equals the merged junction area in either output style. The missing division is a bug that changes simulation and LVS numbers. The compat rule settles it, so no PDK consultation is needed: the default ON keeps Magic's numbers. It only matters with device merging on and scale off. (corrected 2026-11-13, was replicate, decided with PDK users)
- Resolution: compat — with `magic-compat` ON terminal area and perimeter are divided by m only in scale mode, as Magic does; with it OFF in both output styles, so M·ad equals the merged junction area. Approved 2026-11-13.

### Q-NETLIST-8: Parameter scale and offset handling
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the `+N`/`-N` offset is applied only in the SI (scale-off, no `*k`) branch. It is ignored in scale mode and when `*k` is present. When `*k` is present, the offset is never initialized; it is unused in that case.
- Evidence: extflat/EFbuild.c:808-834, ext2spice/ext2spice.c:2222-2236
- Verified 2026-11-13: Confirmed at extflat/EFbuild.c:809-835. With `*`, parm_offset is never set; mallocMagic does not zero it. In ext2spice.c (:2225-2233, :2356-2363, :2401-2408, :2457-2474), and the same in ext2hier.c, the offset is applied only when esScale ≥ 0 (scale off) and parm_scale == 1.0. This is worse than the entry says: a declaration with an explicit `*1` has parm_scale == 1.0, so the uninitialised offset is read. That is undefined behaviour, not 'unused'.
- Options: replicate | fix (apply the offset in all branches) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. Both modes (tier 1): a parameter declared with `*S` has offset 0, so `*1` never reads garbage. ON: otherwise apply the offset only in the scale-off, scale==1 branch, as Magic does. OFF: add the offset to the raw value before scaling in every branch (scale mode and `*S` included). Ignoring a declared offset changes output values, so the compat rule applies; the uninitialised read is fixed in both modes. (corrected 2026-11-13, was replicate)
- Resolution: compat — in both modes a `*S` parameter has offset 0 (tier 1); otherwise with `magic-compat` ON the offset is applied only in the scale-off, scale-1 branch, as Magic does, and with it OFF it is added before scaling in every branch. Approved 2026-11-13.

### Q-NETLIST-9: Declared parameter order is reversed on output
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: `parameters` tokens are prepended to a list, so output order is the reverse of declaration order. Verbatim device parameters are also reversed.
- Evidence: extflat/EFbuild.c:858-866, extflat/EFbuild.c:955-962 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved. `parameters` tokens are prepended at extflat/EFbuild.c:849 (efBuildDeviceParams, :777-852), not :858-866. Verbatim device parameters are prepended at :982-985 (also :1042 and :1067), not :955-962. Context the entry leaves out: the extractor keeps the tech-file order in the .ext `parameters` line, because extract/ExtTech.c:2458-2524 parses right to left and prepends, and extract/ExtBasic.c:1784-1810 writes the list in order. The only reversal is therefore the reader's, so SPICE output lists parameters in the reverse of the tech-file order. The `:`-prefixed cell instance parameters are reversed too.)
- Options: replicate | fix
- Recommendation: replicate. Both modes keep the declared list and the verbatim list in reverse order of their tokens, as Magic does. SPICE reads these as name=value pairs, so their order has no meaning to a simulator or to netgen. The choice only matters for byte identity, and Magic defines no other order: this is the 'internal order choice that byte identity needs' case from the M5 table. The PDK goldens (sky130, gf180mcuD, ihp-sg13g2) capture the reversed order.
- Resolution: replicate — in both modes declared and verbatim parameter lists are written in reverse token order, as Magic does; the PDK goldens capture the reversed order. Approved 2026-11-13.

### Q-NETLIST-10: Name preference favors the lexically greater name
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: on a full tie (same component count and length), the name with the greater `strcmp` wins. For example `b` beats `a`.
- Evidence: extflat/EFname.c:575-592 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved. The full tie is decided at extflat/EFname.c:568 (`return efHNLexOrder(h1,h2) > 0`) in EFHNBest (:510-568). efHNLexOrder (:590-607) compares the root component first. The block that would prefer global (`!`) names is disabled with `#if 0` at :531-541, which matches the spec's 'Global names receive no extra preference'.)
- Options: replicate | fix
- Recommendation: replicate. On a full tie (same number of components, same length) both modes prefer the name with the greater root-first strcmp, as Magic does. The tie-break is arbitrary rather than wrong, and Magic gives no other intended order. The canonical node names in every SPICE, .sim and LVS netlist depend on it, so any other rule would rename nets against the goldens.
- Resolution: replicate — in both modes, on a full tie (same component count and length) the name with the greater root-first strcmp wins, as Magic does. Approved 2026-11-13.

### Q-NETLIST-11: Global names in the Tcl build use the `globals` Tcl array
- Kind: platform
- Magic behavior: the Tcl build decides whether a name is global by looking up `$globals(<leaf>)`, not by a trailing `!`. Global merging, implicit substrate ports and alias filtering all change with it.
- Evidence: extflat/EFname.c:101-118
- Options: replicate (configuration map of global names) | platform alternative (trailing-`!` rule)
- Recommendation: use the trailing-`!` rule by default, and offer an optional configured global-name set that emulates the Tcl array.
- Resolution: platform — decided by D-14 (2026-11-07). A name is global if its leaf is in `globalNets` of the project setting "global nets and power names" (`hefesto-settings`), seeded from the PDK's `globals` array; this follows Magic's Tcl build, and a trailing `!` alone does not make a name global in flattening.

### Q-NETLIST-12: `resist` values are offset by +0.5 mΩ
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: on reading, `resist` values become `(float)(0.5 + rscale·R)`. The intended rounding is never truncated, so SPICE shows `2.0005` for 2000 mΩ.
- Evidence: extflat/EFread.c:600-603 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved: the RESISTOR case is at extflat/EFread.c:626-635 (value at :634), not :600-603. History confirms it is a bug. Commit fc62a63d (2023) changed `(int)(0.5 + rscale*atof(R))` to `(float)(0.5 + ...)` and kept the term that used to round to an integer. The SPICE writer prints `%g` of R/1000 (ext2spice/ext2spice.c:4050-4051), so 2000 mΩ prints as 2.0005. The 0-Ω orphan-node patch resistors (resis/ResPrint.c:321) come out as 0.0005.)
- Options: replicate | fix (round to integer) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, a `resist` record becomes `(float)(0.5 + rscale × atof(R))`, as Magic does. This is the `.res.ext` +0.5 mΩ offset that X-2 names as a tier-2 example. With it OFF, the value is `(float)(rscale × atof(R))`. It is not rounded to an integer: values have been floating-point since 2019, and the entry's 'round to integer' option would undo that. Resolve together with Q-NETLIST-44. (corrected 2026-11-13, was replicate)
- Resolution: compat — with `magic-compat` ON a `resist` record becomes `(float)(0.5 + rscale × R)`, as Magic does; with it OFF `(float)(rscale × R)`, still a float, not rounded. Resolved together with Q-NETLIST-44. Approved 2026-11-13.

### Q-NETLIST-13: `ext2spice run` and unknown option words become the cell name
- Kind: doc-mismatch
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the option table's first entry is `[run]`, which cannot match `run`. Any unmatched or ambiguous first word (for example `re`) is passed to the run as a cell name.
- Evidence: ext2spice/ext2spice.c:290-292, ext2spice/ext2spice.c:375-380, utils/lookup.c:86-120
- Verified 2026-11-13: Confirmed. The first entry of the option table is the help string `[run] [options]` (ext2spice/ext2spice.c:290), and Lookup (utils/lookup.c:86-120) compares characters up to the first space, so `run` never matches `[run]`. Any value below 0 (-1 ambiguous, -2 unknown) selects RUN without consuming the word (ext2spice.c:376-380), and EFArgs (extflat/EFargs.c) then takes the first non-dash word as the cell name. So `ext2spice run` netlists a cell named `run`, and `ext2spice re` (ambiguous between resistor and renumber) netlists a cell named `re`. The Tcl build is the same: the Tcl Lookup only strips the `::magic::` prefix. The documentation (doc/html/ext2spice.html:32, :206) lists `run` as a keyword.
- Options: replicate | fix (accept `run`, and reject ambiguous words) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, Hefesto copies Magic: `run` and any ambiguous or unknown first word are run arguments, so the word becomes the cell name. With it OFF, `run` is accepted as the documented keyword and the remaining words are run arguments, so `ext2spice run foo` netlists foo. An ambiguous prefix prints `Ambiguous option: <w>` and does nothing, and `run <cell>` is the way to netlist a cell whose name is an option prefix. In both modes, an unknown word that is not an option prefix is still taken as the cell name: that is Magic's documented `ext2spice <cell>` form. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON `run` and any ambiguous first word are run arguments, so the word becomes the cell name, as Magic does; with it OFF `run` is a keyword and an ambiguous prefix prints `Ambiguous option: <w>` and does nothing. In both modes a word that is not an option prefix is the cell name. Approved 2026-11-13.

### Q-NETLIST-14: ext2sim merge-type table lacks a terminator
- Kind: bug
- Magic behavior: the `merge` value table has no NULL sentinel, so lookup reads past the array.
- Evidence: ext2sim/ext2sim.c:325-329
- Options: fix
- Recommendation: fix. Accept `none`, `conservative` and `aggressive`.
- Resolution: fix — the merge value table is terminated, so lookup accepts `none`, `conservative` and `aggressive` without reading past the array (X-2 tier 1, 2026-11-07).

### Q-NETLIST-15: ext2sim node-capacitance line lost its GND field
- Kind: bug
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: since commit a3f5f4db, node capacitance is written as `C <name>0 <cap>` instead of `C <name> GND <cap>`.
- Evidence: ext2sim/ext2sim.c:1660-1666, git show a3f5f4db (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved: simnodeVisit writes `C `, the name, then `esSpiceCapNode` immediately followed by a space and `%.1f`, at ext2sim/ext2sim.c:1644-1652, not :1660-1666. esSpiceCapNode is set to esSpiceDefaultGnd = "0" (ext2sim.c:698, ext2spice/ext2spice.c:62). `git show a3f5f4db` confirms that the old format was ` GND %.<acc>lf`. The current line `C out0 5.0` has only two fields, so irsim reads it as a malformed capacitor.)
- Options: replicate | fix (`C <name> GND <cap>`) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, the line is `C <name>0 <%.1f>`, byte-identical to Magic 8.3.694. With it OFF, it is `C <name> GND <%.1f>`, the pre-a3f5f4db format that irsim parses. Coupling (`C n1 n2`) and resistor lines are the same in both modes. (corrected 2026-11-13, was fix with a compatibility flag)
- Resolution: compat — with `magic-compat` ON ext2sim writes node capacitance as `C <name>0 <cap>`, byte-identical to Magic 8.3.694; with it OFF as `C <name> GND <cap>`, which irsim parses. Coupling and resistor lines are the same in both modes. Approved 2026-11-13.

### Q-NETLIST-16: Name-conversion flags leak between commands
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: `ext2spice` permanently ORs trim-global, convert-equal and convert-comma into the global flags. A later `ext2sim` in the same session inherits them, while a fresh `ext2sim` does not trim.
- Evidence: ext2spice/ext2spice.c:1081-1084, ext2sim/ext2sim.c:430-445 (corrected 2026-11-13: The behaviour is correct, but the cited lines are wrong. ext2spice ORs EF_TRIMGLOB|EF_CONVERTEQUAL|EF_CONVERTCOMMA into the global EFOutputFlags at ext2spice/ext2spice.c:1071 (not :1081-1084), plus EF_TRIMLOCAL for HSPICE at :1073-1074. ext2sim.c:430-445 is the `format` option. The real point is that ext2sim never clears EFOutputFlags at run start: only `ext2sim default` does, at ext2sim/ext2sim.c:495. EFHNOut (extflat/EFvisit.c:878-920) then applies the leftover flags. The `-t` characters also accumulate across runs of either tool (extflat/EFargs.c:215-220), and `ext2spice default` resets to COMMA|EQUAL (ext2spice.c:794-796).)
- Options: replicate | fix (per-command flags) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, Hefesto keeps one session-wide flag set with Magic's OR-only updates, so `ext2sim` after `ext2spice` trims `!` while a fresh `ext2sim` does not. With it OFF, each run starts from its command's own base flags: ext2spice forces the set from :1071-1075, and ext2sim starts with none. The run's `-t` characters are added on top, and nothing carries over to later runs or to the other command. Golden captures run each tool in a fresh session, where both modes agree. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON name-conversion flags are one session-wide set with Magic's OR-only updates; with it OFF each run starts from its own command's base flags plus its `-t` characters, and nothing carries over. Goldens run each tool in a fresh session. Approved 2026-11-13.

### Q-NETLIST-17: ext2sim merges devices of different class or type
- Kind: bug
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: ext2sim's parallel test checks only nodes and L/W, so an nfet and a pfet with the same nodes can merge.
- Evidence: ext2sim/ext2sim.c:1786-1795 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved. The parallelDevs macro is at ext2sim/ext2sim.c:1770-1778 and is used by simmergeVisit (:1794-1858). It compares only g, b, truncated l (and w in conservative mode), and s/d or swapped s/d. ext2spice's parallelDevs does check dev_class and dev_type (ext2spice/ext2spice.c:4558-4570). Merging also covers 2-terminal devices such as resistors, so devices of different types on the same nodes and with the same L/W can fold into one line, and a device disappears from the .sim.)
- Options: replicate | fix | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, ext2sim merging ignores class and type, as Magic does. With it OFF, two devices merge only when they also have the same dev_class and dev_type, which is the test ext2spice already applies. Merging is off by default (`ext2sim merge none`), so default .sim output is the same in both modes. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON ext2sim merging ignores device class and type, as Magic does; with it OFF devices also need equal class and type, as in ext2spice. Merging is off by default. Approved 2026-11-13.

### Q-NETLIST-18: ext2sim `-c` does not enable coupling output
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: whether couplings are flattened depends on the option-level threshold, not on a `-c` given for the run.
- Evidence: ext2sim/ext2sim.c:672-674 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved. EF_FLATCAPS depends on LocCapThreshold, the option-level `cthresh`, at ext2sim/ext2sim.c:676, and EF_FLATRESISTS likewise depends on LocResistThreshold at :677. `-c` and `-r` set only EFCapThreshold and EFResistThreshold (extflat/EFargs.c `case 'c'`/`'r'`). ext2spice tests the run-level EFCapThreshold instead (ext2spice/ext2spice.c:1072). So `ext2sim cthresh inf` followed by `ext2sim -c 5` writes no coupling lines, while node lines do use 5.)
- Options: replicate | fix | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, coupling and resistor flattening follow the option-level thresholds, as Magic does. With it OFF, they follow the thresholds in force for the run (after `-c` and `-r`), as ext2spice does. The default thresholds are finite, so the defaults give the same output in both modes. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON ext2sim flattens coupling caps and resistors by the option-level thresholds, as Magic does; with it OFF by the run's thresholds after `-c` and `-r`. The defaults give the same output in both modes. Approved 2026-11-13.

### Q-NETLIST-19: Hierarchical and flat SPICE formatting disagree
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the two modes differ in these ways:
  - Flat mode uses signed comparisons for capacitance thresholds; hierarchical mode uses |C|.
  - The flat perimeter parameter in SI mode uses 1e-12 instead of 1e-6.
  - The hierarchical modeled resistor in scale mode prints integer `w=%d l=%d`.
  - The "connected" test differs between the modes.
- Evidence: ext2spice/ext2spice.c:2283-2285, ext2spice/ext2hier.c:575-578, ext2spice/ext2hier.c:1497-1499, ext2spice/ext2hier.c:1655-1660 (corrected 2026-11-13: All four differences are confirmed, but most of the lines are wrong. (1) Flat perimeter `p`/`p0` in SI mode uses `1.0E-12` at ext2spice/ext2spice.c:2297-2299 (case 'p' :2286); the hierarchical writer uses 1.0E-6 (ext2hier.c:305-307). Area correctly uses 1e-12 in both. (2) The flat cap thresholds are signed: `cap <= thr` at ext2spice.c:4002 and `cap > thr` at :4180; the hierarchical ones use fabs (ext2hier.c:1494, :1673). (3) The hierarchical modeled resistor in scale mode prints `w=%d l=%d` at ext2hier.c:567-570 (the entry cites :575-578); flat prints `%g` at ext2spice.c:2566. (4) Connected test: flat checks the visitMask bit efNumResistClasses (ext2spice.c:4157-4161), while hierarchical checks for a non-zero mask (ext2hier.c:1655-1660).)
- Options: replicate | fix (unify) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat for the two output bugs, replicate for the two per-mode design choices. (a) Flat SI perimeter factor: with magic-compat ON, 1e-12 as Magic; with it OFF, 1e-6, as the hierarchical writer and the unit (µm) require. (b) Hierarchical scale-mode modeled resistor w/l: with ON, truncated `%d`; with OFF, `%g` as in flat mode, so fractional lambda values are not lost. (c) Signed vs |C| thresholds: replicate per mode in both settings. In hierarchical output, negative caps are legitimate parent-level corrections; after full flattening they are round-off. (d) The 'connected' test: replicate per mode. It only drives the `**FLOATING` comment and `-F`, and Magic defines no single intended rule. (corrected 2026-11-13, was replicate per mode, perimeter factor fixed behind a flag)
- Resolution: compat for the flat SI perimeter factor (ON 1e-12, OFF 1e-6) and the hierarchical scale-mode modeled resistor w/l (ON truncated `%d`, OFF `%g`); replicate per output mode, in both settings, for the signed vs |C| thresholds and the 'connected' test. Approved 2026-11-13.
- As implemented (note, round R7, branch `m7-round7-netlist`): (b) was not implemented until R7; the hierarchical scale-mode resistor now truncates w and l with ON and writes `%g` with OFF (`netlist/spice/device_params.cpp` resistor_geometry). Tests: `tests/unit/netlist/spice/hier_values_test.cpp` "A hierarchical scale-mode resistor truncates w and l with magic-compat ON" / "A hierarchical scale-mode resistor writes %g w and l with magic-compat OFF". In both modes the hierarchical resistor rounds w to a float before scaling, as ext2hier.c:574-576 (Magic's arithmetic, seventh significant digit only).

### Q-NETLIST-20: Hierarchical output omits node capacitances without a `substrate` record
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: in compatibility mode (old `.ext` files with no `substrate` line), hierarchical output writes no node capacitance lines at all.
- Evidence: ext2spice/ext2hier.c:2425-2437
- Verified 2026-11-13: Confirmed at ext2spice/ext2hier.c:2431-2441: the whole substrate-node search and spcnodeHierVisit are inside `if (EFCompat == FALSE)`. EFCompat is cleared only when a `substrate` record or global substrate node is read (extflat/EFbuild.c:237, :315). Flat mode writes node caps in both cases (ext2spice/ext2spice.c:1180-1186), to the substrate it finds or else to esSpiceDefaultGnd "0". Hierarchical output of an old-style .ext therefore loses every node-to-ground capacitance and lumped node resistance.
- Options: replicate | fix | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, hierarchical output writes no node lines when no `substrate` record was read, as Magic does. With it OFF, node lines are written as in flat mode, to the found substrate node or else to `0`. Only legacy .ext files (no `substrate` record) are affected. Current extractions, and every reference PDK, produce the same output in both modes. (corrected 2026-11-13, was replicate)
- Resolution: compat — with `magic-compat` ON hierarchical output writes no node capacitance lines when no `substrate` record was read, as Magic does; with it OFF they are written as in flat mode, to the substrate node or `0`. Only legacy .ext files are affected. Approved 2026-11-13.

### Q-NETLIST-21: extresist FastHenry frequency is never initialized
- Kind: bug
- Magic behavior: an unterminated comment swallows `frequency = 10e6`. `.freq` prints garbage unless the user supplies a frequency.
- Evidence: resis/ResRex.c:240-241
- Options: fix (default 10 MHz)
- Recommendation: fix.
- Resolution: fix — the FastHenry frequency defaults to 10 MHz instead of being uninitialised (X-2 tier 1, 2026-11-07).

### Q-NETLIST-22: Drive/sink renaming stubs
- Kind: doc-mismatch
- Magic behavior: comments promise `.uX` and `.dX` names for drivers and sinks, but the routines are empty. The sink loop also passes the wrong variable.
- Evidence: resis/ResRex.c:1469-1514, resis/ResRex.c:2196-2203
- Options: replicate (no renaming) | fix
- Recommendation: replicate (no-op).
- Resolution: n/a — spec follows Magic's code; documentation is wrong (D-5, 2026-11-07).

### Q-NETLIST-23: `extresist skip` takes a single type
- Kind: doc-mismatch
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the documentation says it takes a comma-separated mask. The code accepts a single type name, and with no argument resets the masks.
- Evidence: resis/ResRex.c:497-516, doc/html/extresist.html (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved: RES_SKIP is at resis/ResRex.c:572-588, not :497-516. The documentation (doc/html/extresist.html:71-72) describes a comma-separated mask. The entry misses a tier-1 defect: when DBTechNoisyNameType fails (-1 ambiguous, -2 unknown, which includes any comma list), the code still runs `TTMaskZero(&ResCopyMask[j])` with j < 0 (:578). That is an out-of-bounds write. Only the clearing loop is guarded by `j >= 0`.)
- Options: replicate | fix (accept a list)
- Recommendation: fix (both modes). `skip` accepts a comma-separated list of types, as documented. A single type keeps working exactly as in Magic: it is removed from every net-copy connectivity mask and its own mask is cleared. An ambiguous or unknown name reports the error and changes nothing. With no argument, the masks are reset to technology connectivity, as in Magic. Any input Magic handles without undefined behaviour gives the same result. The inputs that differ (lists and bad names) are an out-of-bounds write in Magic (X-2 tier 1), so there is no Magic output to match.
- Resolution: fix — in both modes `extresist skip` takes a comma-separated list of types; a single type behaves as in Magic, an ambiguous or unknown name reports an error and changes no mask, and no argument resets the masks (Magic writes out of bounds for lists and bad names, X-2 tier 1). Approved 2026-11-13.

### Q-NETLIST-24: Gate load uses (W+W) for source/drain capacitance
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the downstream capacitance adds `(W+W)·sdCap`, probably intended as `(L+W)` or `2W`.
- Evidence: resis/ResSimple.c:790-796 (corrected 2026-11-13: The lines have moved and the entry's premise is wrong. The term is at resis/ResSimple.c:798-802, not :790-796. exts_deviceSDCap is the tech file's `gscap`, documented as 'capacitance between the transistor's gate and its diffusion terminals, in attofarads per lambda' (doc/latexfiles/maint2.tex:3044-3045). A gate has two diffusion edges of length W, so (W+W)·gscap = 2W·gscap is the intended formula, not a typo for (L+W). (A separate oddity, not in scope: ExtTech.c:3884 and :4051 scale gscap quadratically, as if it were per area; that is Q-EXTRACT-3.))
- Options: replicate | fix
- Recommendation: replicate. Both modes compute Cdown with `L·W·gateCap + 2W·sdCap`, as Magic does. This is not a bug: gscap is per unit length of gate–diffusion edge and a MOSFET has two such edges. The value only feeds the Elmore-delay cutoff.
- Resolution: replicate — in both modes the gate load is `L·W·gateCap + 2·W·sdCap`, as Magic does: gscap is per edge length and a MOSFET has two gate–diffusion edges. Approved 2026-11-13.

### Q-NETLIST-25: Path-resistance heap uses integer keys
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: Dijkstra keys are truncated to int mΩ, so fractional ties and their order depend on the heap.
- Evidence: resis/ResSimple.c:1160-1165 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved. The key is `node->rn_noderes + res->rr_value` passed to HeapAddInt at resis/ResSimple.c:1156-1157 (resPathNode). rn_noderes is an int (resis/resis.h:191) and rr_value a float (:38), so the key is truncated. Node path resistances are truncated as well (ResSimple.c:1200, :1208). The heap is utils/heap.c with HeapInit(&ResistorHeap,128,FALSE,FALSE) (min-heap, ResSimple.c:1092), and its tie order is deterministic given the insertion order. The spec already gives the exact algorithm (extresist-network:505-516).)
- Options: replicate | fix | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. Resolve together with Q-NETLIST-46. With magic-compat ON, path resistances and heap keys are truncated to int mΩ and ties follow Magic's heap exactly, as the spec now describes. With it OFF, path resistances and keys are floats (double), and equal keys are broken by insertion order (a stable priority queue). Only the choice of upstream end and which loop resistor is marked delay-ignored can change, and only on fractional or equal path resistances. (corrected 2026-11-13, was replicate)
- Resolution: compat — with `magic-compat` ON path resistances and heap keys are int mΩ and ties follow Magic's heap; with it OFF they are doubles and ties break by insertion order. Resolved together with Q-NETLIST-46. Approved 2026-11-13.

### Q-NETLIST-26: Unstable sort in final simplification
- Kind: platform
- Magic behavior: with 10 or more resistors, `qsort` is used, so equal values may be reordered differently by different C libraries.
- Evidence: resis/ResSimple.c:470-500
- Options: replicate (glibc order) | fix (stable sort)
- Recommendation: fix (stable sort). Golden networks may then differ only in equal-value cases.
- Resolution: fix — stable sort, one order on every platform (X-1 platform-dependent sorts, as amended by D-1, 2026-11-07).

### Q-NETLIST-27: FastHenry z for contact-only nodes is uninitialized
- Kind: bug
- Magic behavior: if a node touches only contact resistors, `height` is never assigned before it is used.
- Evidence: resis/ResPrint.c:445-460
- Options: fix (use the contact's upper-layer height)
- Recommendation: fix.
- Resolution: fix — a contact-only node takes the height of the contact's upper layer instead of an uninitialised value (X-2 tier 1, 2026-11-07).

### Q-NETLIST-28: `mindelay` query reports raw zeptoseconds in the standalone build
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the text says picoseconds, but the stored zs value is printed. The Tcl result converts correctly.
- Evidence: resis/ResRex.c:335-345 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved: RES_MINDELAY is at resis/ResRex.c:371-390, not :335-345. The value is stored as `MagAtof(v) * P_TO_Z`. The Tcl build returns `mindelay * Z_TO_P` as a double (correct ps), and only the non-Tcl TxPrintf prints the raw zs value with 'picoseconds'. Under D-7 the Tcl build is normative and non-Tcl behaviour is informative.)
- Options: replicate (the normative Tcl build reports ps) | fix
- Recommendation: replicate (the Tcl build, D-7). The query returns the delay in ps, as Magic's normative Tcl build does. Wherever Hefesto also prints the value as text, it prints ps. The raw-zs print in the non-Tcl build is not reproduced in either mode. No magic-compat switch is needed, because the normative Magic behaviour is already correct. (corrected 2026-11-13, was fix)
- Resolution: replicate — the `extresist mindelay` query returns ps in both modes, as Magic's normative Tcl build (D-7) does; the non-Tcl build's raw-zs print is not reproduced. Approved 2026-11-13.

### Q-NETLIST-29: `attr` records apply to the previous node in extresist
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: `res:` attributes attach to the last `node` record read, not to the node named by the `attr` line.
- Evidence: resis/ResReadExt.c:209-212 (corrected 2026-11-13: Confirmed but incomplete. ATTR passes `curnode`, the last NODE/SUBSTRATE record, at resis/ResReadExt.c:204-210, not :209-212. ResReadAttribute (:1000-1060) never looks at the name. The extractor writes `attr` lines directly after their node (extract/ExtBasic.c:757-771), so extractor output gives the same result either way. Two tier-1 defects the entry misses: `curnode` is an uninitialised local (:139), so an `attr` before any `node` record dereferences garbage; and `res:min=<v>` copies into `char digit[MAXDIGIT=20]` (:105, :1033-1037) with no bound, a stack overflow for long values.)
- Options: replicate | fix (look up by name) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat, with two tier-1 fixes in both modes. With magic-compat ON, an `attr` applies to the most recent node record, as in Magic. With it OFF, it applies to the node named in the record, and an unknown name prints a warning and is ignored. In both modes an `attr` with no preceding node is ignored with a warning, and the `res:min=` value is parsed without a fixed buffer. For extractor-written .ext files, ON and OFF are identical. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON an `attr` record applies to the most recent node record, as Magic does; with it OFF to the named node (unknown names warn and are ignored). In both modes an `attr` before any node is ignored with a warning and `res:min=` has no length limit (tier 1). Approved 2026-11-13.

### Q-NETLIST-30: Leaf-name conversion deletes characters anywhere
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: SPICE leaf conversion deletes every `!` (trim-global) and every `#` (trim-local), not only a trailing one. `=` and `,` are deleted when their conversions are off. `.`→`@` (HSPICE) applies to the leaf only. In non-leaf components a comma is deleted, but `=` is kept.
- Evidence: ext2spice/ext2spice.c:4325-4390 (corrected 2026-11-13: The behaviour is confirmed, but the lines are slightly off: the leaf is in EFHNSprintf at ext2spice/ext2spice.c:4307-4343 and the prefix in efHNSprintfPrefix at :4345-4375. extflat/EFtypes.h:41-42 defines EF_TRIMGLOB and EF_TRIMLOCAL as 'Delete trailing !/#', and the .sim writer EFHNOut trims only the trailing character (extflat/EFvisit.c:895-917). The SPICE leaf conversion therefore departs from the flags' definition. `=` is never deleted in practice, because ext2spice always sets CONVERTEQUAL (:1071). Edge-case UB the entry misses: a root prefix component that starts with `,` (comma conversion off) runs `str--` before the output buffer and can write `/` there (:4362-4369).)
- Options: replicate | fix | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat for trim position, replicate for the rest. With magic-compat ON, every `!` (trim-global) and every `#` (trim-local) in the SPICE leaf is deleted, as Magic does. With it OFF, only a trailing `!`/`#` is deleted, matching the flag definitions and the .sim writer, so that `a!b` and `ab` stay distinct nets. These stay the same in both modes: `=` and `,` deletion when their conversion is off; `.`→`@` on the leaf only in HSPICE; comma deletion in prefixes. In both modes, a leading comma in a root prefix component is simply dropped, with no write before the buffer (tier 1). (corrected 2026-11-13, was replicate)
- Resolution: compat — with `magic-compat` ON every `!` and `#` in the SPICE leaf is deleted, as Magic does; with it OFF only a trailing one. The other conversions are the same in both modes, and a leading comma in a root prefix component is dropped without writing before the buffer (tier 1). Approved 2026-11-13.

### Q-NETLIST-31: Shorted-port devices create a `dummy` node
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the 0 Ω or 0 V device inserted for shorted ports has a first terminal named `dummy`. This creates a real node `dummy` in the cell, which receives pi capacitance redistribution.
- Evidence: extflat/EFbuild.c:640-660, extflat/EFbuild.c:1825-1840 (corrected 2026-11-13: The device is built at extflat/EFbuild.c:638-648 (equiv) and :1817-1836 (merge). argv[1]="dummy" is terminal 0 of a 3-terminal `None` resistor or voltage source, and efBuildDevNode creates or reuses one node named `dummy` per def, so every short device in a cell shares it. The node does reach the netlist: with `ext2spice resistor tee on`, ext2spice/ext2spice.c:3105-3125 writes a shorted-port resistor as two halves, gate→source and gate→drain, so `dummy` is the middle node of each. Two separate shorted-port pairs A/B and C/D in one cell are then all joined through `<path>/dummy`, shorting two distinct nets, and a user net named `dummy` is merged in as well. In the default pi mode, spcdevResPi (ext2spice.c:3887-3913) moves the `dummy` node's capacitance onto the two ports and zeroes it, so the entry's "receives pi capacitance redistribution" is right; a user net named `dummy` loses its capacitance this way. A 0 V short (`short voltage`) writes only terminals 1 and 2.)
- Options: replicate | fix | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, every short device in a cell takes the shared terminal-0 node `dummy`, as Magic does, including the tee-mode joining and the pi-mode capacitance move. With it OFF, each short device gets its own anonymous terminal-0 node, which can never collide with a user net or another short device; the device keeps three terminals and its visit order, so only tee-mode midpoints and a user `dummy` net differ. Golden: `short resistor`, `resistor tee on`, one cell with two shorted-port pairs, in both modes. (corrected 2026-11-13, was replicate)
- Resolution: compat — with `magic-compat` ON every short device in a cell takes the shared terminal-0 node `dummy`, as Magic does; with it OFF each gets its own anonymous terminal-0 node. Golden: `short resistor`, `resistor tee`, one cell with two shorted-port pairs, in both modes. Approved 2026-11-13.

### Q-NETLIST-32: Consumed `l<n>`/`w<n>` parameters leave a stray space
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: after an `l1=`/`w1=` verbatim entry is used by a declared parameter, it is blanked, but still printed as ` ` (a single space).
- Evidence: ext2spice/ext2spice.c:2393-2398, ext2spice/ext2spice.c:2510-2512 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved. Blanking is `dparam->parm_name[0] = '\0'` at ext2spice/ext2spice.c:2388 and :2433 (hierarchical: ext2hier.c:379, :424), not :2393-2398. The verbatim loop `fprintf(" %s")` is at ext2spice.c:2495-2497, not :2510-2512. The blanking changes dev_params in place, so a device written twice in one run, such as the two halves of a hierarchical tee, finds no `l<n>`/`w<n>` the second time.)
- Options: replicate | fix | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, each consumed verbatim entry still prints a single space, as Magic does (byte identity). With it OFF, consumed entries are skipped, so lines have no doubled space. SPICE parsers ignore the extra whitespace, so simulation and LVS results are the same in both modes. Consumption is per write in both modes, matching Magic's in-place blanking within a run. (corrected 2026-11-13, was replicate)
- Resolution: compat — with `magic-compat` ON each consumed `l<n>`/`w<n>` verbatim entry still writes a single space, as Magic does; with it OFF it is skipped. Approved 2026-11-13.

### Q-NETLIST-33: Tcl-variable substitutions
- Kind: platform
- Magic behavior: the following values come from Tcl variables:
  - default substrate names of the form `$var`
  - CDL globals from `$SUB`, `$VDD` and `$GND` when they end in `!`
  - the compatibility ground name from `$GND`
  - extresist substrate names
- Evidence: ext2spice/ext2spice.c:943-956, ext2spice/ext2spice.c:1005-1050, resis/ResPrint.c:126-133
- Options: platform alternative (project variables map)
- Recommendation: provide a per-project variable map with the same names. iPadOS has no Tcl.
- Resolution: platform — decided by D-14 (2026-11-07). `$SUB`, `$VDD` and `$GND` come from the `sub`, `vdd` and `gnd` fields of the project setting "global nets and power names" (`hefesto-settings`), seeded from the startup scripts; the Tcl variables mirror the setting.

### Q-NETLIST-34: Flat device names from gate attributes lack a separator
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: a device named by its gate attribute prints the raw instance path immediately followed by the attribute, for example `Mu1foo` for path `u1`.
- Evidence: ext2spice/ext2spice.c:2850-2853 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved: the code is at ext2spice/ext2spice.c:2876-2881 (`fprintf("%s%s", EFHNToStr(hierName), gate->dterm_attrs)`), not :2850-2853. The hierarchical writer prints the attribute alone (ext2hier.c:815-816). The missing separator can make names collide: path `u1` with attribute `1foo` and path `u11` with attribute `foo` both give `Mu11foo`, a duplicate SPICE instance name.)
- Options: replicate | fix (insert `/`) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, flat mode writes the instance path immediately followed by the attribute (`Mu1foo`), as Magic does. With it OFF, it inserts `/` between them (`Mu1/foo`), as in flat node names, so names cannot collide. Top-level devices have an empty path and are the same in both modes, and hierarchical mode is unchanged. (corrected 2026-11-13, was replicate)
- Resolution: compat — with `magic-compat` ON flat device names from gate attributes join path and attribute with no separator (`Mu1foo`), as Magic does; with it OFF with `/` (`Mu1/foo`). Hierarchical mode and top-level devices are the same in both modes. Approved 2026-11-13.

### Q-NETLIST-35: Hierarchical voltage-source counter not reset per cell
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: all other counters restart per subcircuit, but `V` numbering continues across cells and across runs.
- Evidence: ext2spice/ext2hier.c:2455-2462, ext2spice/ext2spice.c:826-835 (corrected 2026-11-13: Partly wrong. The per-cell reset at ext2spice/ext2hier.c:2453-2459 indeed omits esVoltNum. However, `esVoltNum = 0` is reset at the start of every run (ext2spice/ext2spice.c:828), so the entry's 'and across runs' is incorrect: numbering continues across subcircuits within one run only. V devices come only from `short voltage` (extflat/EFbuild.c).)
- Options: replicate | fix | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. In both modes, numbering restarts at 0 for each run. With magic-compat ON, `V` numbering continues across subcircuits within a run, as Magic does. With it OFF, it restarts per subcircuit, like the C, R, D, X and device counters. Instance names stay unique within each subcircuit either way, so simulation and LVS are the same in both modes. Only the names differ, and only with `short voltage`. (corrected 2026-11-13, was replicate)
- Resolution: compat — numbering restarts per run in both modes; with `magic-compat` ON the voltage-source counter continues across subcircuits within a run, as Magic does; with it OFF it restarts per subcircuit like the other counters. Approved 2026-11-13.

### Q-NETLIST-36: extcheck default capacitance threshold
- Kind: doc-mismatch
- Magic behavior: the man page says the default is 10 fF. The code uses 2 fF.
- Evidence: doc/man/extcheck.1, extflat/EFargs.c:47
- Options: replicate code | follow doc
- Recommendation: replicate the code (2 fF), and fix the doc.
- Resolution: n/a — spec follows Magic's code; documentation is wrong (D-5, 2026-11-07).

### Q-NETLIST-37: Flat SPICE ignores ports for subcircuit marking
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: with `hierarchy off`, files are read without subcircuit marking. `subcircuits top auto` therefore never wraps the top cell, and `subcircuits descend on` never emits subcircuit calls in flat mode. Only `top on` writes a wrapper.
- Evidence: ext2spice/ext2spice.c:880-886, extflat/EFread.c:466-472 (corrected 2026-11-13: Confirmed, but the lines have moved: the read is `EFReadFile(inName, esDoHierarchy, ...)` at ext2spice/ext2spice.c:888, not :880-886, and port marking is at extflat/EFread.c:469-472. Commit 9800d98d (2024-04) introduced this on purpose, to stop flat mode emitting subcircuit calls for child cells with ports. Its message admits that `subcircuit descend off` no longer works. As a side effect, the default `subcircuits top auto` never wraps the top cell in flat mode (ext2spice.c:1133-1137), although the documentation (doc/html/ext2spice.html:101-112) says auto wraps when ports exist. EFVisitSubcircuits needs DEF_SUBCIRCUIT (extflat/EFvisit.c:104), so `descend` has no effect in flat mode.)
- Options: replicate | fix (mark subcircuits in flat mode as documented) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, flat mode reads without subcircuit marking, as in Magic 8.3.694: `top auto` never wraps, only `top on` does, and `descend` is inert. With it OFF, `top auto` wraps the top cell when the root .ext has `port` records, as documented. Child cells are still fully flattened (the intent of 9800d98d), and `descend` remains inert in flat mode, since Magic defines no working flat `descend off`. With OFF this changes default flat netlists of cells with ports, which gain a .subckt wrapper. (corrected 2026-11-13, was replicate)
- Resolution: compat — with `magic-compat` ON flat `top auto` never wraps, only `top on` does, as Magic 8.3.694 does; with it OFF `top auto` wraps the top cell when the root .ext has `port` records. `descend` is inert in flat mode in both. User choice (a) of the closest calls. Approved 2026-11-13.

### Q-NETLIST-38: Tile fracture and near-device resistor rules not fully specified
- Kind: ambiguity
- Magic behavior: the concave-corner fracture (ResFracture/ResCheckConcavity) and the near-device cutting (ResCalcNearDevice) define the exact resistor topology. They are only summarized in the spec.
- Evidence: resis/ResFract.c:64-490, resis/ResMakeRes.c:547-855
- Options: specify from golden captures | port the algorithm literally
- Recommendation: capture golden networks (NL-RESNET cases), then refine `extresist-network` with exact pseudo-code before implementation.
- Status: resolved. The fracture walk, concavity test, near-device cutting and the rest of the network construction are now specified as exact pseudo-code in `extresist-network` (requirements "Tile fracturing" and "Near-device cutting"). Golden captures NL-RESNET-07..14 confirm them.

### Q-NETLIST-39: `.res.ext` device records omit value and L/W for non-MOS classes
- Kind: bug
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: re-emitted `devres`, `devcap` and similar records have no value or L/W fields. On reading back, the reader expects them, so terminals are misparsed or rejected.
- Evidence: resis/ResPrint.c:136-160, extflat/EFbuild.c:930-948 (corrected 2026-11-13: Partly wrong. ResPrintExtDev is at resis/ResPrint.c:109-185, with the class switch at :150-163, which writes area/perimeter for fet and L W for mosfet/asymmetric/bjt only. The reader needs a value or L W only for resistor, capacitor and caprev records (extflat/EFbuild.c:939-948, :1082-1110, :1207-1260). Diodes and the subcircuit classes have none and parse correctly, so 'non-MOS classes' overstates the problem. For a resistor, the substrate token is taken as the value. Three terminals are then read (gate, source, drain) against the original's two, so the record is rejected with 'incompatible number of terminals' (:1160-1167), or with 'Incomplete terminal description' with a model. The overlay's terminal rewiring for that device is lost, while its original nodes have been killed.)
- Options: replicate | fix (emit the same fields as the extractor) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, Hefesto writes Magic's record (byte-identical .res.ext) and reads it back with Magic's reader, as Magic does. With it OFF, resistor, capacitor and caprev records carry the same leading fields the extractor writes: the value, or L W when the device has a model. The terminals of the 2-terminal classes are written as in extOutputDevices, so the overlay replaces the original device's terminals. The reader is the same in both modes. Other classes are unchanged. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON the .res.ext device record is Magic's; with it OFF resistor, capacitor and caprev records carry the value (or L W when modelled) and the extractor's terminal layout. The reader is the same in both modes. Approved 2026-11-13.

### Q-NETLIST-40: FastHenry unnamed-node ids restart for every net
- Kind: bug
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the counters for unnamed nodes (`N<id>`) and segments (`E<k>`) restart at 1 for each net, so several nets in one `.fh` file reuse the same names.
- Evidence: resis/ResRex.c:1076-1078
- Verified 2026-11-13: Confirmed. `int nidx = 1, eidx = 1` are locals of ResProcessNode (resis/ResRex.c:1077), called once per net (:1396). There is a single .fh file per run (:1360). Unnamed nodes print as `N<id>` (resis/ResPrint.c:393-394, ids assigned at :430-434) and segments as `E<k>` (:630, :647), so nets in one file reuse `N1`, `E1` and so on, which FastHenry treats as the same node or segment.
- Options: replicate | fix (per-file counters) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, the counters restart at 1 for each net, as Magic does. With it OFF, `N` and `E` counters run across the whole .fh file, so every node and segment name is unique and multi-net files are valid FastHenry input. Single-net files (the usual `extresist fasthenry` on one net) are the same in both modes. The geometry output (ResCreateCenterlines, :2219) uses the same counters. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON FastHenry unnamed-node and segment counters restart at 1 per net, as Magic does; with it OFF they run across the whole .fh file. Approved 2026-11-13.

### Q-NETLIST-41: `subcircuits descend auto` changes the top setting
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the value `auto` under `descend` sets the *top* wrapper mode to auto.
- Evidence: ext2spice/ext2spice.c:604-606 (corrected 2026-11-13: The behaviour is described correctly, but the lines have moved: the second-word switch is at ext2spice/ext2spice.c:629-646, and `case IDX_AUTO: esDoSubckt = AUTO` (:641-643) does not check whether the first word was `descend`. The entry cites :604-606.)
- Options: replicate | fix (reject) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. This is a parse-argument quirk that changes results (X-2 tier 2). With magic-compat ON, `subcircuits descend auto` sets the top wrapper mode to auto, as Magic does. With it OFF, it prints the usage message and changes nothing, since `descend` accepts only on/off. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON `subcircuits descend auto` sets the top wrapper mode to auto, as Magic does; with it OFF it prints the usage message and changes nothing. Approved 2026-11-13.

### Q-NETLIST-42: `-o` output name persists across runs
- Kind: bug
- Magic behavior: the output name pointer keeps the `-o` argument after the run, which may also be a dangling pointer. Later runs without `-o` write to the old file name.
- Evidence: ext2spice/ext2spice.c:1452-1455, ext2spice/ext2spice.c:872-878
- Options: fix (per-run)
- Recommendation: fix.
- Resolution: fix — the `-o` output name applies to one run only (dangling pointer) (X-2 tier 1, 2026-11-07).

### Q-NETLIST-43: Near-device tile with a single breakpoint loses its area
- Kind: bug
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: a tile whose breakpoints include a device terminal, and which has only that one breakpoint, is dropped without adding its area to the node. Tiles cut east-west or north-south add the whole tile area in the same situation. The node's share of the net capacitance is therefore too small.
- Evidence: resis/ResMakeRes.c:565-570, resis/ResMakeRes.c:148-154
- Verified 2026-11-13: Confirmed at resis/ResMakeRes.c:565-570: ResCalcNearDevice frees the only breakpoint without adding area. The east-west and north-south cases add `height × width` to the breakpoint's node at :148-154. Capacitance is distributed in proportion to node areas (`area × C/Σarea`), so the net total is kept but shifts away from the node next to the device.
- Options: replicate | fix (add `width × height` to the node) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, a near-device tile with one breakpoint adds no area, as Magic does. With it OFF, it adds `width × height` to that breakpoint's node, as the other cutting routines do. Only how the net capacitance is shared between nodes changes; the topology and resistor values stay the same. NL-RESNET goldens are captured in ON mode. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON a near-device tile with a single breakpoint adds no area, as Magic does; with it OFF it adds width × height to that breakpoint's node. NL-RESNET goldens are captured with ON. Approved 2026-11-13.

### Q-NETLIST-44: Delta-to-star conversion adds 0.5 mΩ instead of rounding
- Kind: bug
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the star resistor values are computed as `Ra·Rb/S + 0.5` and stored in a float. The `+ 0.5` was meant to round to an integer, but it adds half a milliohm to every arm.
- Evidence: resis/ResMerge.c:630-641, resis/ResMerge.c:765-776
- Verified 2026-11-13: Confirmed at resis/ResMerge.c:638-640 and :773-775: `rr_value = r + 0.5`, with rr_value a float. This is the same leftover integer-rounding term as Q-NETLIST-12, which persisted after resistor values became float. Each star arm gains 0.5 mΩ. The spec text already shows the +0.5 (extresist-network:459-461).
- Options: replicate | fix (drop the + 0.5) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat. With magic-compat ON, each star arm is `Ra·Rb/S + 0.5`, as Magic does. With it OFF, it is `Ra·Rb/S` with no offset. This is the same kind of quirk as X-2's `.res.ext` +0.5 mΩ example. Resolve together with Q-NETLIST-12. (corrected 2026-11-13, was replicate)
- Resolution: compat — with `magic-compat` ON each delta-to-star arm is `Ra·Rb/S + 0.5`, as Magic does; with it OFF `Ra·Rb/S`. Resolved together with Q-NETLIST-12. Approved 2026-11-13.

### Q-NETLIST-45: Triangle search order depends on hash-table iteration for high-degree nodes
- Kind: quirk
- Magic behavior: for a node with 10 or more resistors, neighbours are visited in hash-table iteration order. The table is keyed by node addresses, so when several triangles exist, the one that is reduced first can differ between runs and platforms.
- Evidence: resis/ResMerge.c:560-585
- Options: replicate (impossible to reproduce exactly) | fix (iterate neighbours in resistor-list order, as for small nodes)
- Recommendation: fix with list order. Golden networks with high-fanout triangles may differ.
- Resolution: fix — address-keyed order: neighbours of high-degree nodes are visited in resistor-list order, as for small nodes (X-1 memory-address order, as amended by D-1, 2026-11-07).

### Q-NETLIST-46: Path-resistance heap behaves differently for the first net of a session
- Kind: quirk
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: the heap is created once per session, and its "built" state is never reset. For the first net, the origin's resistors are appended unbuilt and heapified on the first removal. For later nets, every insert sifts up. Ties between equal integer keys can therefore be broken differently for the same net, depending on whether it is the first net extracted.
- Evidence: resis/ResSimple.c:1088-1125, utils/heap.c:242-260, utils/heap.c:386-452
- Verified 2026-11-13: Confirmed. A static `init` creates the heap once (resis/ResSimple.c:1086-1093) and it is never killed. HeapRemoveTop sets `he_built = he_used` before decrementing (utils/heap.c:251-258), so after the first removal he_built is never 0 again. Every later insert then sifts up (heap.c:414-452), while the first net's initial inserts are appended unbuilt and heapified on the first removal. With equal integer keys (Q-NETLIST-25), the same net can therefore come out differently depending on whether it is the first net of the session.
- Options: replicate | fix (deterministic tie-break, e.g. insertion order) | compat (replicate with `magic-compat` ON, corrected behavior with it OFF)
- Recommendation: compat, resolved with Q-NETLIST-25. With magic-compat ON, Hefesto keeps Magic's session-wide heap state, unbuilt for the first net of the session and built afterwards. The golden harness pins this with one extresist run per fresh session, as for M5's Q-MASK-204. With it OFF, each net uses a fresh priority queue that breaks ties by insertion order, so results do not depend on session history. (corrected 2026-11-13, was fix)
- Resolution: compat — with `magic-compat` ON the path-resistance heap keeps Magic's session-wide state (golden captures run in a fresh session); with it OFF each net uses a fresh queue with insertion-order ties. Resolved together with Q-NETLIST-25. Approved 2026-11-13.

### Q-NETLIST-47: Final-pass sort and neighbour search edge cases
- Kind: bug
- Magic behavior:
  - With fewer than 10 resistors, the final pass sorts by repeated insertion before the first value that is greater or equal. Equal values come out in reverse order, so this is not a stable sort.
  - When the smallest adjacent resistor `work` is the head of the resistor list, which can happen after protected resistors are skipped, the code dereferences a null predecessor while unlinking it.
  - If neither end of the current resistor has another resistor, `work` stays null.
- Evidence: resis/ResSimple.c:512-527, resis/ResSimple.c:612-620
- Options: replicate the order and guard the crashes | fix (stable sort)
- Recommendation: replicate the order (it decides which equal resistor is folded first). Guard both null cases by skipping the resistor.
- Resolution: fix — both null cases are guarded by skipping the resistor (NULL dereference); the final-pass insertion order stays Magic's, as the entry recommends (X-2 tier 1, 2026-11-07).

### Q-NETLIST-48: sim2simp is shipped as source only and is not built
- Kind: platform
- Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)
- Magic behavior: `ext2sim/sim2simp.c` is a standalone stdin/stdout filter that merges parallel MOSFETs in a `.sim` file. The makefile no longer builds or installs it ("deprecated/removed"). It also has quirks:
  - every non-device line is echoed with an extra blank line;
  - the last field keeps its newline;
  - attribute parsing assumes the `A_<n>,P_<n>` form.
- Evidence: ext2sim/Makefile.in:18-20, ext2sim/sim2simp.c:125-170
- Verified 2026-11-13: Confirmed. ext2sim/Makefile.in:20 reads `main: finds # sim2simp and ext2sim_main are deprecated/removed`. In ext2sim/sim2simp.c, non-device lines are echoed with puts() after fgets(), which doubles the newline (:152), and device lines are rebuilt with `%g` and `A_%d,P_%d` fields (:158-166).
- Options: omit | reimplement as an optional tool (`merge` option of the `.sim` writer covers the use case)
- Recommendation: other: omit. Hefesto does not provide sim2simp in either mode. Magic itself neither builds nor installs it, so there is no Magic-provided tool to match. Its function, merging parallel MOSFETs in .sim output, is covered by `ext2sim merge conservative|aggressive`. The informative description in netlist-sim may stay as a record.
- Resolution: other — Hefesto does not provide sim2simp in either mode; Magic does not build it, and `ext2sim merge` covers its function. Approved 2026-11-13.

### Q-NETLIST-49: `ext2sim run` becomes the cell name
- Kind: bug
- Status: approved 2026-11-22 (proposed in M7 round R1, 2026-11-21; approved with the recommended option)
- Magic behavior: ext2sim's option table has a `[run] [options]` entry, but the command never matches `run` against it: the first word that is not an option is taken as the cell name, so `ext2sim run` looks for a cell called `run`. Same table shape as `ext2spice` (Q-NETLIST-13).
- Evidence: ext2sim/ext2sim.c (CmdExtToSim option table and argument loop); Q-NETLIST-13; netlist-sim
- As implemented (round R1, scaffold): the standing compat rule: magic-compat ON copies Magic; OFF makes `run` a keyword, prints `Ambiguous option: <w>` for an ambiguous prefix and still treats an unknown word as the cell name.
- Options: compat (as implemented, mirrors Q-NETLIST-13) | replicate | fix
- Recommendation: compat.
- Resolution: compat — mirrors Q-NETLIST-13: with `magic-compat` ON `run` and any ambiguous first word are run arguments, so `ext2sim run` netlists a cell named `run`, as Magic does; with it OFF `run` is a keyword whose following words are the run arguments, and an ambiguous prefix prints `Ambiguous option: <w>` and does nothing. In both modes a word that is not an option prefix is the cell name. Spec: `netlist-sim` "Command options and defaults". Approved 2026-11-22.

### Q-NETLIST-50: Standalone extcheck dereferences an unset extraction style on a `scale` line
- Kind: bug
- Status: approved 2026-11-22 (proposed in M7 round R1, 2026-11-21; approved with the recommended option)
- Magic behavior: the standalone `extcheck` never loads a technology, so `ExtCurStyle` is NULL; EFReadFile's `scale` record compares against `ExtCurStyle->exts_unitsPerLambda` and crashes on any `.ext` file that has a `scale` line (every file Magic writes). At fc5daa9e the standalone program also does not link (golden image manifest, m7-extraction design R7).
- Evidence: extflat/EFread.c:255-262; extcheck/extcheck.c; tools/golden/container/build_extcheck.sh
- Options: fix (both modes: `hefesto-extcheck` reads the scale with the reader's own unit, never crashes) | replicate (not allowed: crash)
- Recommendation: fix, with a regression test in SIM's extcheck tests.
- Resolution: fix — in both modes `hefesto-extcheck` never crashes on a `scale` record: with no technology loaded it reads the record with the reader's own unit (the file's lscale is taken as the style's, so coordinates are not rescaled), as `extflat::ReadOptions::units_per_lambda` unset does. Spec: `netlist-extcheck` "Invocation". Regression test in `tests/unit/netlist/extcheck/`. Approved 2026-11-22.

### Q-NETLIST-51: A `device vsource` record reads an uninitialised token count
- Kind: bug
- Status: approved 2026-11-22 (proposed in M7 round R1, 2026-11-21; approved with the recommended option)
- Magic behavior: EFReadFile sets the expected token count `ac` for every device class except `vsource`, so a `device vsource ...` record reads `ac` uninitialised (left from an earlier record or garbage): undefined behaviour.
- Evidence: extflat/EFread.c:305-345
- Options: fix (both modes: parse `vsource` with the subcircuit-like token rule, `ac = 7`) | reject the record with "Unknown device class"
- Recommendation: fix with `ac = 7`, regression test in EXTFLAT. Golden inputs avoid the record (the V line is covered through `short voltage`, NL-FLAT-06, NL-HIER-06).
- Resolution: fix — in both modes a `device vsource` record is parsed with the subcircuit-like token rule, `ac = 7`, instead of Magic's uninitialised token count (X-2 tier 1). EXTFLAT implements it with a regression test. Golden inputs avoid the record. Spec: `ext-flattening-read` "Device records". Approved 2026-11-22.

### Q-NETLIST-52: ext2sim writes to and closes a freed `.al`/`.nodes` stream after `alias off` or `labels off`
- Kind: bug
- Status: approved 2026-11-22 (proposed in M7 round R1, 2026-11-21; approved with the recommended option)
- Magic behavior: CmdExtToSim closes `esAliasF` and `esLabF` at the end of a run without setting them to NULL (ext2sim/ext2sim.c:704-706). The next run opens them only when the option is on (:591, :604), so after `ext2sim alias off` (or `labels off`) the stale pointer survives: simnodeVisit writes alias/label lines through it (:1681-1702, use after free) and the run fcloses it again. glibc aborts with `free(): double free detected in tcache 2` (golden-capture run 44961645329, NL-SIM-01: an `alias on` run, then `alias off`, `labels on` and another run; Magic exited 139). The standalone path (:834-835) has the same pattern.
- Evidence: ext2sim/ext2sim.c:591-606, :704-706, :834-835, :1681-1702; netlist-sim
- Options: fix (both modes: a run writes `.al`/`.nodes` only when its option is on and never touches a previous run's stream) | replicate (not allowed: crash)
- Recommendation: fix, with a SIM regression test running `alias on`, a run, `alias off`, a run. NL-SIM-01 keeps `alias on` for its labels run so Magic can be captured.
- Resolution: fix — in both modes an `ext2sim` run writes `<cell>.al` only when alias is on and `<cell>.nodes` only when labels is on (aliases go to the `.sim` file otherwise), and never writes to or closes a file opened by an earlier run (Magic keeps the closed `FILE *` and double-frees it, X-2 tier 1). Spec: `netlist-sim` "Command options and defaults". Regression test in `tests/unit/netlist/sim/` running `alias on`, a run, `alias off`, a run, and the same for `labels`. NL-SIM-01 keeps `alias on` for its labels run so Magic can be captured. Approved 2026-11-22.

### Q-NETLIST-53: ResFracture on a split (diagonal) tile
- Kind: quirk
- Status: approved 2026-11-22 (raised in M7 round R2, 2026-11-22; approved with the recommended option)
- Magic behavior: ResFracture walks the fracture plane and cuts tiles at concave corners through ResSplitX (resis/ResFract.c:60-140, 424-490). A split tile on that plane is cut by TiSplitX like any other tile, and ResSplitX gives the new tile the left type only, so the result has no diagonal and its area differs from the net's geometry (Q-EXTRACT-29).
- Evidence: resis/ResFract.c:60-140, 424-490, tiles/tile.c:250-300; extresist-network "Tile fracturing"; m7-extraction design D6, D16
- Options: compat (ON: make the tile Manhattan through `set_type` with its left type, then split; OFF: keep split tiles whole and never cut them) | replicate
- Recommendation: compat. With `magic-compat` ON RESNET first makes a split tile Manhattan with `set_type` (the left type, as ResSplitX assigns), then splits it, which gives Magic's tiles; with it OFF a split tile is never cut, so the network keeps the net's geometry. Implemented when RESNET lands (task 13.1).
- Resolution: compat — with `magic-compat` ON ResFracture makes a split tile Manhattan via `set_type` with its left type and then splits it, as Magic's result is; with it OFF a split tile is kept whole. Implemented when RESNET lands (task 13.1). Spec: `extresist-network` "Tile fracturing". Approved 2026-11-22.
- Correction (2026-11-25, review of PR #119; needs the user's acknowledgement): the "Magic behavior" text and the ON branch above are wrong about Magic. ResSplitX (resis/ResFract.c:436-446) calls TiSplitX, which only rewires the stitches: the left part keeps its whole body, diagonal included, over the narrower rectangle, and only the new right tile gets `TiGetType` (the left type); TiJoinY1 then joins split tiles like any other (the kept tile's body spans the result). The R4 code made the tile Manhattan first, so the ON branch of Q-EXTRACT-29 was never reached. The fix pass makes ON copy Magic (no `set_type` before the cut; `StitchEditor::join_y(keep, gone, magic_compat)` joins split tiles with ON); OFF is unchanged. Test: `tests/unit/extresist/network/fracture_test.cpp` "a split tile at a cut is cut as ResSplitX cuts it with magic-compat ON" (`[0,30]×[0,100]` split plus `[30,40]×[0,10]` metal1), `tests/unit/db/plane_stitch_test.cpp` "join_y of a split tile copies TiJoinY with magic-compat ON". Spec: `extresist-network` "Tile fracturing" (corrected).
- Correction acknowledged 2026-12-04 (user delegated the pending sign-offs; the recommended option, as the PR #119 fix pass implemented it): with `magic-compat` ON the split tile is cut as ResSplitX cuts it (no `set_type` first) and split tiles are joined as TiJoinY1 joins them; OFF is unchanged. `docs/decisions/m9-decision-table.md` SO-3.

### Q-NETLIST-54: Netlister run flags persist across runs (ext2spice and ext2sim)
- Kind: quirk
- Status: approved 2026-11-23 (user decision M7-14, raised in M7 round R2, 2026-11-22; approved with the recommended option)
- Magic behavior: spcParseArgs and simParseArgs store their switches in globals, so a flag given to one run holds for every later run of the session: `-M -m -f -B -d -J` for `ext2spice` (esMergeDevsA/C, esFormat, esNoAttrs, esDistrJunct, esHierAP) and `-A -B -F -L -M -m -f -J` for `ext2sim` (esNoAlias, esNoAttrs, esDevNodesOnly, esNoLabels, esMergeDevsA/C, esFormat, esHierAP). Only `-F` of `ext2spice`, and `-o -a -l`, apply to one run (Q-NETLIST-42, Q-NETLIST-52).
- Evidence: ext2spice/ext2spice.c:1416-1508 (spcParseArgs), :824-880; ext2sim/ext2sim.c:870-970 (simParseArgs); Q-NETLIST-16, Q-NETLIST-42; netlist-spice-options "Run arguments and output file", netlist-sim "Command options and defaults"
- As implemented (round R2): `ext2sim` already split per mode; `ext2spice` kept its flags in the session in both modes.
- Options: compat (one rule for both tools: ON keeps the flags for later runs, OFF applies them to one run) | replicate (both modes keep them) | fix (one run in both modes)
- Recommendation: compat.
- Resolution: compat — one rule for `ext2spice` and `ext2sim`: with `magic-compat` ON the flags `-M -m -f -B -d -J` (`ext2spice`) and `-A -B -F -L -M -m -f -J` (`ext2sim`) change the session's settings and hold for later runs, as Magic's globals do; with it OFF they apply to the run that names them and leave the session's settings unchanged, as Q-NETLIST-16 and Q-NETLIST-42 do for the name flags and `-o`. `ext2spice -F` and `-o`, and `ext2sim -o -a -l`, apply to one run in both modes. Spec: `netlist-spice-options` "Run arguments and output file", `netlist-sim` "Command options and defaults". Tests: `tests/unit/netlist/spice/run_test.cpp` "Run flags persist for later runs with magic-compat ON", "Run flags apply to one run with magic-compat OFF"; `tests/unit/netlist/sim/sim_command_test.cpp` "ext2sim run flags persist for later runs with magic-compat ON", "ext2sim run flags apply to one run with magic-compat OFF". Approved 2026-11-23.

### Q-NETLIST-55: `-h` runs the tool's own flag parser before the common usage text
- Kind: compat-neutral
- Status: approved 2026-11-23 (user decision M7-16: a Magic behaviour implemented in round R2 with no Q-row, recorded as the same in both modes)
- Magic behavior: EFArgs' `-h` first calls the tool's argument procedure with the `-h` word, then prints the common usage text and fails. spcParseArgs answers `-h` with its own usage text; simParseArgs has no `-h` and prints `Unrecognized flag: -h` and its usage text first.
- Evidence: extflat/EFargs.c:278-282; ext2spice/ext2spice.c:1492-1494 (spcParseArgs `case 'h'`); ext2sim/ext2sim.c:870-970 (simParseArgs' default branch); ext-flattening-hierarchy "Common netlister arguments"
- Options: compat-neutral (as Magic in both modes) | fix (only the common usage text)
- Recommendation: compat-neutral: the output is help text, harmless and documented.
- Resolution: compat-neutral — in both modes `-h` is passed to the tool's own flag parser first (`ext2spice` prints its usage text; `ext2sim` prints `Unrecognized flag: -h` and its usage text), then the common usage text is printed and the command fails, as in Magic. Spec: `ext-flattening-hierarchy` "Common netlister arguments" (scenario "-h runs the tool's parser first"). Tests: `tests/unit/extflat/args_names_test.cpp` "EFArgs -h calls the tool's flag parser before failing"; `tests/unit/netlist/spice/run_test.cpp` "ext2spice -h prints both usage texts; -T is unrecognized"; `tests/unit/netlist/sim/sim_command_test.cpp` "ext2sim -h and -T go to simParseArgs". Approved 2026-11-23.

### Q-NETLIST-56: Which tools accept `-o` and `-T`
- Kind: compat-neutral
- Status: approved 2026-11-23 (user decision M7-16: a Magic behaviour implemented in round R2 with no Q-row, recorded as the same in both modes)
- Magic behavior: `-o` is a flag of spcParseArgs and simParseArgs, not of EFArgs, so the standalone extcheck (EFArgs alone) answers it with the usage text. `-T` is an EFArgs flag only in builds without Tcl (`#ifndef MAGIC_WRAPPER`): the standalone programs accept it, and the embedded `ext2spice`/`ext2sim` pass it to their own parser, which answers `Unrecognized flag: -T`.
- Evidence: extflat/EFargs.c:234-239; ext2spice/ext2spice.c:1451-1455; ext2sim/ext2sim.c:906-910; extcheck/extcheck.c; ext-flattening-hierarchy "Common netlister arguments"
- Options: compat-neutral (as Magic in both modes) | fix (accept both everywhere)
- Recommendation: compat-neutral.
- Resolution: compat-neutral — in both modes `-o` is accepted by `ext2spice` and `ext2sim` only (`hefesto-extcheck` prints its usage text and exits with status 1), and `-T` by `hefesto-extcheck` only (`ext2spice` and `ext2sim` answer `Unrecognized flag: -T`), as in Magic. Spec: `ext-flattening-hierarchy` "Common netlister arguments" (scenario "-o and -T per tool"). Tests: `tests/unit/extflat/args_names_test.cpp` "EFArgs -o and -T only for the tools that take them"; `tests/unit/netlist/extcheck/extcheck_test.cpp` "extcheck rejects -o and accepts -T"; the `-T` checks of the `-h` tests (Q-NETLIST-55). Approved 2026-11-23.

### Q-NETLIST-57: EFArgs prints its own messages
- Kind: compat-neutral
- Status: approved 2026-11-23 (user decision M7-16: a Magic behaviour implemented in round R2 with no Q-row, recorded as the same in both modes)
- Magic behavior: EFArgs prints its messages while it parses, before the run: `Warning: multiple input files specified; ignoring "<name>"` for a second root cell, `-<c> requires a following <what>` for a flag without its value, `Watching node '<name>'` for `-n`/`-N`, the symbol messages of efSymAdd and efSymAddFile (`Error at line <n> of <file>` after a rejected line), and the error text of a `-N` or `-S` file that cannot be opened.
- Evidence: extflat/EFargs.c:179-183, :240-262, :329-338 (ArgStr and usage); extflat/EFsym.c:80-170; ext-flattening-hierarchy "Common netlister arguments"
- Options: compat-neutral (printed as Magic prints them, in both modes) | fix (collected into one error)
- Recommendation: compat-neutral.
- Resolution: compat-neutral — in both modes the netlisters print EFArgs' messages as Magic does, before the run's own output, through the console's warning and error streams (`hefesto-extcheck` on its error stream). The text for an unreadable `-S` file is Q-NETLIST-58. Spec: `ext-flattening-hierarchy` "Common netlister arguments". Tests: `tests/unit/extflat/args_names_test.cpp` "a later root cell replaces an earlier one with a warning; .ext is removed", "an unknown flag prints the usage text and fails; a tool flag is accepted"; `tests/unit/netlist/sim/sim_command_test.cpp` "ext2sim passes the run's threshold and symbols to the flattening". Approved 2026-11-23.

### Q-NETLIST-58: The message for a `-S` symbol file that cannot be read
- Kind: compat-neutral
- Status: approved 2026-11-23 (user decision M7-17; accepted difference, kept for now)
- Magic behavior: efSymAddFile calls `perror(name)` when `fopen` fails, so the message is `<file>: <the OS error text>` (`No such file or directory`, `Permission denied`, `Not a directory`, ...), and the parse goes on. On a directory `fopen(name, "r")` succeeds (Linux/glibc and macOS) and `fgets` returns NULL at once, so Magic prints nothing and adds no symbol (EFsym.c:104-118).
- Evidence: extflat/EFsym.c:104-108; Hefesto `src/core/src/extflat/args.cpp` (`ArgParser::add_symbol_file`), `platform::FileSystem::read`
- As implemented (round R2): Hefesto prints `<file>: No such file or directory` for any file it cannot read, because the read goes through `platform::FileSystem::read`, whose failure does not carry the OS error text.
- Options: accept the difference now and pass the real error text through `FileSystem::read` later | change `FileSystem` now
- Recommendation: accept now; the missing-file case, the only one the golden cases use, matches Magic.
- Resolution: compat-neutral, accepted difference — in both modes an unreadable `-S` file is reported as `<file>: No such file or directory` and the parse goes on; Magic prints the OS error text, which differs for a file that exists but cannot be read (permissions, a directory). Passing the real error text through `FileSystem::read` is a later improvement (`openspec/changes/archive/2026-11-30-m7-extraction/tasks.md` 10.6). Spec: `ext-flattening-hierarchy` "Common netlister arguments". Test: `tests/unit/extflat/args_names_test.cpp` "EFArgs -S reads a symbol file in argument order" (`nope: No such file or directory`). Approved 2026-11-23.
- Note (round R6, 2026-11-27): task 10.6 (workstream CORE, M7 round R6) passes the OS error text through `platform::FileSystem`, so an unreadable `-S` file is reported as `<file>: <the OS perror text>` as in Magic, replacing the fixed `No such file or directory`. The row keeps its kind (compat-neutral): the text is then Magic's in both modes, and the accepted difference closes when 10.6 lands. Landed in round R6 (merged in `m7-round6`): `platform::LocalFileSystem` passes errno to the I/O error and `platform::os_error_text` gives the perror text; tests `tests/unit/extflat/symbol_file_error_test.cpp` (ENOENT, EACCES, EISDIR) and `tests/unit/platform/file_system_test.cpp`; spec `ext-flattening-hierarchy` scenario "An unreadable -S file is reported with the OS error text". The difference is closed in both modes.
- Correction (round R6 fix pass, 2026-11-27, review of PR #141): the first landing printed `<dir>: Is a directory` for a directory, which Magic never prints (fopen opens a directory; fgets reads nothing), and read the reason back out of the diagnostic text. Now `platform::FileSystem::read_stream` returns the failed fopen's errno as a `std::error_code` and reads a directory (or any other existing non-regular file) as empty; `-S` prints `<file>: <errno text>` only when the open fails (ENOENT, EACCES, ENOTDIR), and nothing for a directory, in both modes. `platform::os_error_text` is removed. Tests: `tests/unit/extflat/symbol_file_error_test.cpp` ("a -S directory read through the local file system adds nothing and says nothing", "a -S path through a plain file is reported as not a directory"), `tests/unit/platform/file_system_test.cpp` (stream reads). A FIFO or device reads as empty instead of blocking in fopen (Magic waits for a FIFO's writer): this is a hang fix, applied in both modes per the crash/UB/hang rule, and is not a magic-compat difference.
- Note (2026-11-28): the user kept the `-S` FIFO/device read-as-empty hang fix in both modes (decision of 2026-11-28, recommended option). The row stays compat-neutral and approved; Magic's own behaviour (blocking until a FIFO writer appears) is not replicated in either mode.

### Q-NETLIST-59: A missing `.ext` file in ext2spice and ext2sim
- Kind: quirk
- Status: approved 2026-11-25 (proposed in M7 round R3 by NETLIST, 2026-11-24; implemented for both tools per the standing rule: ext2spice in R3, ext2sim in the R3 fix pass; approved with the recommended option)
- Magic behavior: EFReadFile sets `Cannot read extract file <cell>.ext` (with a newline) as the Tcl result and the command returns OK.
- Evidence: extflat/EFread.c:207-216; NL-SPICE-01
- As implemented (round R3 and its fix pass): with magic-compat ON both tools return the text as the command's result and succeed (NL-SPICE-01 replays); with it OFF they fail with EXTFLAT-READ-001. Tests: `tests/unit/core/m7_scaffold_test.cpp` (the three magic-compat ON ext2spice reads); `tests/unit/netlist/sim/sim_command_test.cpp` "ext2sim with a missing .ext file and magic-compat ON returns the message", "ext2sim with a missing .ext file and magic-compat OFF fails".
- Options: compat (ON: the text is the result and the command succeeds; OFF: EXTFLAT-READ-001) | replicate
- Recommendation: compat, for both tools.
- Resolution: compat, for both tools — with `magic-compat` ON a missing root `.ext` gives the result `Cannot read extract file <cell>.ext` and the command succeeds, as Magic (NL-SPICE-01 replays); with it OFF the run fails with EXTFLAT-READ-001. Spec: `netlist-spice-options` "Run arguments and output file" and `netlist-sim` "Command options and defaults" (a scenario per mode each). Tests: `tests/unit/core/m7_scaffold_test.cpp`, `tests/unit/netlist/sim/sim_command_test.cpp` (one per mode). Approved 2026-11-25.

### Q-NETLIST-60: The name of a shorted-port device's anonymous terminal-0 node (Q-NETLIST-31 with magic-compat OFF)
- Kind: compat-neutral
- Status: approved 2026-11-25 (raised in M7 round R3 by NETLIST, 2026-11-24; approved with the recommended option)
- Magic behavior: n/a. With magic-compat ON Magic's `dummy` path is used (implemented; NL-FLAT-06 and NL-HIER-06 replay). Q-NETLIST-31's OFF branch gives each shorted-port device its own anonymous terminal-0 node, and the spec does not say what name a resistor-tee midpoint prints for it.
- Evidence: Q-NETLIST-31; `netlist-spice-devices`; `openspec/changes/archive/2026-11-30-m7-extraction/tasks.md` 11.5
- Options: a generated name the reader can never produce, `dummy#<n>` numbered per cell | another scheme
- Recommendation: `dummy#<n>` numbered per cell, with one spec sentence. Q-NETLIST-31's OFF branch stays unimplemented until this is decided.
- Resolution: `dummy#<n>` numbered per cell — with `magic-compat` OFF a shorted-port device's anonymous terminal-0 node is named `dummy#<n>`, numbered from 0 per cell in the order the cell's shorted-port devices are read (a flat netlist prefixes the instance path); with it ON Magic's shared `dummy` is kept. This specifies Q-NETLIST-31's OFF branch, which m7-round5-netlist implements with a test per mode. Spec: `netlist-spice-devices` "Resistor lines" (one sentence and a scenario per mode). Approved 2026-11-25.

### Q-NETLIST-61: The `-p` search path holds for one run (ext2spice and ext2sim)
- Kind: compat-neutral, with one compat edge
- Status: approved 2026-11-25 (raised in the M7 R3 fix pass, 2026-11-24, from the review of PR #100; implemented per the standing rule; approved with the recommended option)
- Magic behavior: EFArgs stores `-p` in the global EFSearchPath (EFargs.c:200), and EFDone frees it at the end of every run ("EFSearchPath does not persist beyond the command that set it", EFdef.c:179-184), so the path holds for the run that names it, in both tools. One exception: when `ext2spice` names no cell and no window is open it prints `Point to a window or specify a cell name.` and returns without EFDone (ext2spice.c:861-865), so that run's path stays set for the next run of either tool; `ext2sim` calls EFDone on the same path (ext2sim.c:548-552). `ext2spice default` and `ext2sim default` free it (ext2spice.c:803-807, ext2sim.c:502-506).
- Evidence: as cited; Hefesto `src/core/src/netlist/spice/run.cpp`, `src/core/src/netlist/sim/run.cpp`, `netlist::take_search_path` (`hefesto/netlist/session.hpp`)
- As implemented (R3 fix pass): in both modes and both tools `-p` holds for its run only (before, `ext2spice` kept it for later runs in both modes and `ext2sim` used it once). With magic-compat ON an `ext2spice` run that names no cell leaves its path in `NetlistSession::search_path` for the next run of either tool, which consumes it; with it OFF that path is dropped. Both `default` options clear it. Tests: `tests/unit/netlist/spice/run_test.cpp` "ext2spice -p holds for one run", "ext2spice -p of a run without a cell is left for the next run with magic-compat ON", "ext2spice -p of a run without a cell is dropped with magic-compat OFF", "ext2sim reads with the -p left by ext2spice without a cell (magic-compat ON)"; `tests/unit/netlist/sim/sim_command_test.cpp` "ext2sim -p holds for one run", "ext2sim -p of a run without a cell is dropped", "ext2sim reads with the -p an ext2spice run without a cell left".
- Options: compat (as implemented) | compat-neutral without the edge (the no-cell path drops `-p` in both modes) | keep `-p` for later runs in both tools (a session setting, as `ext2spice` did)
- Recommendation: compat. The rule matches Magic in both modes; only the no-cell leftover differs by mode.
- Resolution: compat — in both tools `-p` holds for the run that names it, as Magic's EFDone frees it; with `magic-compat` ON the path of an `ext2spice` run that names no cell (no window) is left for the next run of either tool, with it OFF it is dropped; both `default` options clear it. Spec: `netlist-spice-options` "Run arguments and output file" and `netlist-sim` "Command options and defaults" (scenarios per mode). Tests: as listed under As implemented. Approved 2026-11-25.

### Q-NETLIST-62: A cap on `.ext` port numbers
- Kind: bug (hardening)
- Status: approved 2026-11-25 (raised in the M7 R3 fix pass, 2026-11-24, from the review of PR #100; implemented per the standing rule: crashes and undefined behaviour are fixed in both modes; approved with the recommended option)
- Magic behavior: efBuildPortNode stores a `port` record's number as given, and ext2spice's topVisit sizes its port array by the highest one (`portmax + 1`) and numbers the implicit ports past it (`++portmax`), so `port a 1000000000 ...` allocates gigabytes and `port a 2147483647 ...` overflows a signed int (undefined behaviour).
- Evidence: extflat/EFbuild.c (efBuildPortNode); ext2spice/ext2spice.c:1649-1685 (topVisit: EFGetPortMax, `portmax++`, the `portmax + 1` array); Hefesto `src/core/src/extflat/reader.cpp` (`FileReader::port`), `src/core/src/netlist/spice/flat_writer.cpp` (`PortSorter`), `hier_writer.cpp` (`call_ports`)
- As implemented (R3 fix pass), both modes: a `port` record whose number is above `ReadLimits::max_port_index` (2^20) fails the read with EXTFLAT-READ-009 `<file>, line <n>: port number <n> is larger than 1048576`; negative numbers are kept (they mean "no index"). The SPICE writers keep their port slots in a map, so the list is as long as the ports, not as the highest number. Tests: `tests/unit/extflat/hardening_test.cpp` "a port number past the cap fails the read with EXTFLAT-READ-009"; `tests/unit/netlist/spice/run_test.cpp` "Sparse port numbers keep their order; a number past the cap fails the read"; fuzz seeds `hostile-port-number-m00`, `-m04`.
- Options: fix (the cap, as implemented) | no cap, sparse lists only (the implicit numbering then needs 64-bit indices)
- Recommendation: fix. Real `.ext` files number ports from 0 up to the port count; 2^20 is far above any cell.
- Resolution: fix — in both modes a `port` record whose number is above `ReadLimits::max_port_index` (2^20 = 1048576) fails the read with EXTFLAT-READ-009; negative numbers are kept, and the SPICE writers keep sparse port lists. A crafted-input resource limit, approved under the standing rule of 2026-11-25. Spec: `ext-flattening-read` "Use, port, cap, resist, attr and connect records". Tests: `tests/unit/extflat/hardening_test.cpp`, `tests/unit/netlist/spice/run_test.cpp`; fuzz seeds `hostile-port-number-m00`, `-m04` (`fuzz_ext_reader`) and `hostile-port-number` (`fuzz_ext_netlist`). Approved 2026-11-25.

### Q-NETLIST-63: Magic's `extresist` crashes on nets with nfets
- Kind: bug
- Status: approved 2026-11-25 (proposed in M7 round R4 by RESNET, 2026-11-25; approved with the recommended option; located in round R5 by m7-round5-res)
- Magic behavior: `extresist all` on exttest.tech with `device mosfet nfet nfet ndiff,ndc pwell,space GND! 2 5` exits with a segmentation fault (exit 139) when a net touches an nfet (NL-RESNET-05, 10 and 13).
- Evidence: golden-capture runs 45555921742 and 45555935130. Likely places: resis/ResRex.c ResFixUpConnections, resis/ResSimple.c ResCalculateChildCapacitance (`exts_device[t]`).
- As implemented (round R4): Hefesto builds and reduces these nets (no crash); the three cases are authored without expected/.
- Located (round R5, m7-round5-res): ResReadDevice (resis/ResReadExt.c:819-820, :725) adds the device to the device list of its substrate terminal's node without checking that the node exists. The device lines of NL-RESNET-05, 10 and 13 name the global `GND!`, which has no `node` record in those layouts, so `extresist` dereferences NULL. Hefesto creates the net (no node record) in both modes. NL-RESNET-05, 10 and 13 are re-authored with a labelled metal1 square named `GND!` (a node record that is never extracted) and captured twice (runs 45816834270, 45816842269).
- Options: fix (both modes, the standing rule) | re-author the cases so Magic does not crash
- Recommendation: once the crash is located, fix it in both modes and re-capture after re-authoring if needed. Spec on approval: `extresist-network` or `extresist-command`, depending on where it is.
- Resolution: fix — in both modes a `device` record whose substrate terminal names a net with no node record creates that net (it has no node record), and the run continues; Magic dereferences a null node (resis/ResReadExt.c:819-820). Spec: `extresist-command` "Input model" (sentence and scenario "Substrate terminal on a net with no node record"). Test: `tests/unit/extresist/command/run_test.cpp` "a substrate terminal on a net with no node record does not stop the run" (both modes; m7-round5-res). NL-RESNET-05, 10 and 13 are re-authored so that Magic does not crash and are replayed. Approved 2026-11-25; located 2026-11-26.

### Q-NETLIST-64: Undefined behaviour in Magic's resistance network construction
- Kind: bug
- Status: approved 2026-11-25 (fixed in both modes in M7 round R4 by RESNET under the standing rule; approved with the recommended option)
- Magic behavior: (a) ResDoContacts reads CIFGetContactSize's unset `viawidth` when the output style has no cut for the type, and dereferences a null CIFCurStyle when there is none; (b) ResFindNewContactTiles writes past `cp_tile[4]`; (c) ResPreProcessDevices uses an uninitialised `pNum` for a contact device type with no device residue; (d) the int conversion of NaN from `sqrt(perimeter^2 - area)`; (e) ResNewTermDevice writes `rd_terminals[2+n]` past `rd_nterms`; (f) `exts_deviceSDTypes[i]` is read past the array.
- Evidence: resis/ResMakeRes.c:856-900, cif/CIFtech.c:2327-2382 (a); resis/ResMain.c:589-700 (b); resis/ResUtils.c:887-940 (c), 1060-1075 (d); resis/ResJunct.c:51-110 (e); resis/ResBasic.c, ResUtils.c (f)
- As implemented (round R4), both modes: (a) such a contact has no resistance; (b) capped at 4; (c) the type's home plane; (d) 0; (e) ignored; (f) an empty mask. Tests: (a) in `tests/unit/extresist/network/` (one per mode; stated in `extresist-network`); (b), (c), (d) and (f) added in the R4 fix pass in `tests/unit/extresist/network/build_test.cpp` ("a contact is recorded on at most four tiles", "a contact device type with no device residue uses its home plane", "a device whose area exceeds its quarter perimeter squared has width 0", "an S/D class past the device's list has no types"). (e) has no test: it is reached only when a tile type has two device records with different S/D class counts, which the test technology does not have.
- Options: fix (as implemented) | replicate (not possible for undefined behaviour)
- Recommendation: fix.
- Resolution: fix — in both modes, (a) to (f) as implemented in round R4. Spec: `extresist-network` "Contact resistors" ((a), and a paragraph for (b) to (f)). Tests: as listed; (e) has none (no input reaches it with the test technology). Approved 2026-11-25.

### Q-NETLIST-65: A negative `extresist threshold|minresist|mindelay` is stored
- Kind: compat
- Status: approved 2026-11-25 (proposed in M7 round R4 by RESCMD, 2026-11-25; implemented per the standing rule; approved with the recommended option)
- Magic behavior: a negative value prints the usage line, and the value is stored anyway.
- Evidence: resis/ResRex.c:357-405
- As implemented (round R4): magic-compat ON stores it; OFF keeps the previous value. Tests: `tests/unit/extresist/command/options_test.cpp`.
- Options: compat (as implemented) | replicate | fix
- Recommendation: compat.
- Resolution: compat — a negative `threshold`, `minresist` or `mindelay` prints the usage line; with `magic-compat` ON the value is stored, as Magic, and with it OFF the previous value is kept. Spec: `extresist-command` "Command options" (cited; scenario "Negative threshold" per mode). Tests: `tests/unit/extresist/command/options_test.cpp`. Approved 2026-11-25.

### Q-NETLIST-66: `extresist debug` and `stats` take any word
- Kind: compat
- Status: approved 2026-11-25 (proposed in M7 round R4 by RESCMD, 2026-11-25; implemented per the standing rule; approved with the recommended option)
- Magic behavior: no value is checked for `debug` and `stats`, so any word turns them on.
- Evidence: resis/ResRex.c:330-346, 438-470
- As implemented (round R4): magic-compat ON copies this; OFF rejects the word with `Value must be either "on" or "off".` Tests: `tests/unit/extresist/command/options_test.cpp`.
- Options: compat (as implemented) | replicate
- Recommendation: compat.
- Resolution: compat — with `magic-compat` ON any word turns `extresist debug` and `stats` on, as Magic; with it OFF a word other than `on`/`off` prints `Value must be either "on" or "off".` and changes nothing. Spec: `extresist-command` "Command options" (a scenario per mode). Tests: `tests/unit/extresist/command/options_test.cpp`. Approved 2026-11-25.

### Q-NETLIST-67: `extresist cell` runs on the box cell
- Kind: compat
- Status: approved 2026-11-25 (proposed in M7 round R4 by RESCMD, 2026-11-25; implemented per the standing rule; approved with the recommended option)
- Magic behavior: ToolGetBox replaces the selected cell with the cell under the box, so `extresist cell <name>` extracts the box cell.
- Evidence: resis/ResRex.c:686-694, 731
- As implemented (round R4): magic-compat ON runs on the box cell; OFF on the named cell. Tests: `tests/unit/extresist/command/run_test.cpp`.
- Options: compat (as implemented) | replicate
- Recommendation: compat.
- Resolution: compat — with `magic-compat` ON `extresist cell` runs on the cell under the box, as Magic; with it OFF on the selected cell. Spec: `extresist-command` "Run flow" (a scenario per mode). Tests: `tests/unit/extresist/command/run_test.cpp`. Approved 2026-11-25.

### Q-NETLIST-68: Crashes and undefined behaviour in the `.ext` read of `extresist`
- Kind: bug
- Status: approved 2026-11-25 (fixed in both modes in M7 round R4 by RESCMD under the standing rule; approved with the recommended option)
- Magic behavior: a negative node R converts INFINITY to int; a device terminal on a net with no record dereferences NULL; a device whose model has no device line dereferences NULL.
- Evidence: resis/ResReadExt.c:528-529, 790-792, 799-815, 832
- As implemented (round R4), both modes: R is infinity; the net is created with no node record; the device has no type. Tests: `tests/unit/extresist/output/input_test.cpp` ((a) "node resistance and capacitance scaling", (b) "device records: terminals and W/L", (c) "a device whose model has no device line has no type", added in the R4 fix pass).
- Options: fix (as implemented)
- Recommendation: fix.
- Resolution: fix — in both modes a negative node R is infinite, a device terminal on a net with no record creates the net with no node record, and a device whose model has no device line has no type. Spec: `extresist-command` "Input model" (cited; `extresist-output` reads the same model). Tests: `tests/unit/extresist/output/input_test.cpp`. Approved 2026-11-25.

### Q-NETLIST-69: ResSortByGate orders by node address
- Kind: bug (determinism)
- Status: approved 2026-11-25 (proposed in M7 round R4 by RESCMD, 2026-11-25; implemented per the standing rule; approved with the recommended option)
- Magic behavior: ResSortByGate's qsort compares node addresses, so the order of a node's devices can differ between runs and platforms.
- Evidence: resis/ResRex.c:1891-1940
- As implemented (round R4), both modes: the order in which the nets are first mentioned, with a stable sort. Tests: `tests/unit/extresist/command/cutoff_test.cpp` (added in the R4 fix pass: ties keep their order, gate entries last).
- Options: fix (as implemented) | replicate (not reproducible)
- Recommendation: fix.
- Resolution: fix — in both modes ResSortByGate's order compares the order in which the nets were first mentioned, with a stable sort, so it is the same on every platform. Spec: `extresist-command` "Net selection and first cutoff". Tests: `tests/unit/extresist/command/cutoff_test.cpp`. Approved 2026-11-25.
- As implemented (round R5, m7-round5-res; amendment approved 2026-11-27 with the recommended option, decision stays fix in both modes): the comparison uses the reverse of the first-mention order (a net mentioned later compares lower), and the sort is glibc's merge sort with Magic's devSortFunc. The comparator part is not address dependent and copies Magic: it puts a gate entry after every entry, another gate entry included, so runs of gate entries come out reversed, which NL-RES-01's `out.t2`/`out.t3` need. The reverse order matches Magic's captures of NL-RES-01, 05 and 06, where the forward order matched only 03. Magic's real order follows heap addresses and no deterministic rule reproduces every capture, so NL-RES-02 and 03 carry a DECIDED deviation under this row (`deviations.toml`). Spec amended: `extresist-command` "Net selection and first cutoff" (the sentence and scenario "Gate entries in reverse list order"). Test: `cutoff_test.cpp` sort_by_gate (expects {0,3,1,4,2,5}; the old stable sort gives {1,4,3,0,5,2}).
- Resolution (amendment, approved 2026-11-27): fix, both modes — ResSortByGate's order compares the reverse of the order in which the nets were first mentioned (a net mentioned later compares lower) and sorts with glibc's merge sort and Magic's devSortFunc, so runs of gate entries come out reversed as in Magic; the order is the same on every platform. NL-RES-02 and NL-RES-03 keep their DECIDED deviation under this row. Spec: `extresist-command` "Net selection and first cutoff" (sentence and scenario "Gate entries in reverse list order"). Test: `tests/unit/extresist/command/cutoff_test.cpp` "sort_by_gate groups by gate net, then the other S/D net, gate entries last". Approved 2026-11-27.

### Q-NETLIST-70: `ext2sim` follows the short mode set by `ext2spice short`
- Kind: compat-neutral
- Status: approved 2026-11-27 (proposed in M7 round R5 by NETLIST as "Q-NETLIST-63", renumbered at the R5 merge, where Q-NETLIST-63 was taken; implemented per the standing rule; approved with the recommended option)
- Magic behavior: the short mode lives in EFOutputFlags, which both netlisters share, so `ext2sim` reads with the mode `ext2spice short` set, and `ext2sim default` clears it. A resistor short writes `r A B 0.000000`, a voltage short `N dummy A B 0 0 0 0`.
- Evidence: extflat/EFbuild.c (efBuildEquiv); ext2sim/ext2sim.c:495; capture-only probe NL-P02 (`tests/data/extflat/visit_probe`, golden-capture run 45861111906)
- As implemented (round R5), both modes: as Magic; with magic-compat OFF the voltage short's node is `dummy#<n>` (Q-NETLIST-60). Hefesto's ext2sim merged shorted ports before. Tests: `tests/unit/netlist/sim/short_ports_test.cpp`.
- Options: replicate in both modes (as implemented) | compat (OFF: ext2sim keeps its own short mode)
- Recommendation: replicate. It is the documented shared option state, and the probe pins Magic's text.
- Resolution: replicate (both modes; proposed as compat-neutral, recorded as replicate) — `ext2sim` reads with the short mode that `ext2spice short` set in the session, as Magic's shared EFOutputFlags do, and `ext2sim default` clears it; a resistor short writes `r A B 0.000000`, a voltage short `N dummy A B 0 0 0 0` (with `magic-compat` OFF the node is `dummy#<n>`, Q-NETLIST-60). Spec: `netlist-sim` "Command options and defaults" (sentence citing the row; scenarios "ext2sim honours the ext2spice short mode" and "ext2sim default clears the shared short mode"). Tests: `tests/unit/netlist/sim/short_ports_test.cpp` "ext2sim builds the short devices ext2spice short asks for; ext2sim default clears it" (both modes), "ext2sim writes the shared short node dummy with magic-compat ON", "ext2sim writes each short device's own node dummy#<n> with magic-compat OFF". Approved 2026-11-27.

### Q-NETLIST-71: The `extresist` driver of a parallel device group
- Kind: compat
- Status: approved 2026-11-27 (proposed in M7 round R5 by RESCMD, 2026-11-26; implemented per the standing rule; approved with the recommended option)
- Magic behavior: the driver choice sums the W/L of parallel devices in an `int` (totWL), so devices below W/L 1 drive nothing, and a group that runs to the end of the device list drives from its last-but-one device.
- Evidence: resis/ResRex.c (ResCheckSimpleNode/ResSortByGate's driver loop)
- As implemented (round R5): magic-compat ON as Magic; OFF sums in float and uses the last device. Tests: `tests/unit/extresist/command/run_test.cpp` "narrow devices drive nothing with magic-compat ON" / "... drive their net with magic-compat OFF", "a parallel group at the end of the list drives from its last-but-one device with magic-compat ON".
- R5 fix pass (review), both modes: Magic's float-to-int conversion of a W/L at or beyond 2^31 is undefined behaviour; the int sum saturates (`cutoff_test.cpp` "a W/L sum beyond the int range saturates"). The driver is chosen from the list as ResProcessNode sorted it once; Hefesto sorted it a second time, which with devSortFunc (not a strict weak order) can move substrate entries and change the driver (`cutoff_test.cpp` "the driver is chosen from the list as sorted once").
- Options: compat (as implemented) | replicate
- Recommendation: compat.
- Spec: `extresist-command` "Net selection and first cutoff" (rule and a scenario per mode, R5 fix pass).
- Resolution: compat — with `magic-compat` ON the W/L of a parallel group is summed as Magic's `int totWL` (so devices below W/L 1 drive nothing) and a group that runs to the end of the device list drives from its last-but-one device; with it OFF the sum is in floating point and the group's last device drives. The int sum saturates in both modes, and the driver is chosen from the list as ResSortByGate sorted it once. Spec: `extresist-command` "Net selection and first cutoff" (rule and a scenario per mode, citing the row). Tests: `tests/unit/extresist/command/run_test.cpp` "narrow devices drive nothing with magic-compat ON" / "narrow devices drive their net with magic-compat OFF", "a parallel group at the end of the list drives from its last-but-one device with magic-compat ON" (checks both modes); `cutoff_test.cpp` "a W/L sum beyond the int range saturates", "the driver is chosen from the list as sorted once". Approved 2026-11-27.

### Q-NETLIST-72: The second cutoff reads the previous net's delay
- Kind: compat
- Status: approved 2026-11-27 (proposed in M7 round R5 by RESCMD, 2026-11-26; implemented per the standing rule; approved with the recommended option)
- Magic behavior: with simplification and the lump file both off, no delay is computed, and the second cutoff reads `rg_Tdi` as it stands. ResInit (called by CmdExtResis for every option, ResRex.c:236, :323) resets it to 0 at the start of every `extresist` command, and nothing sets it during such a run, so the delay test reads 0 and withholds every net with C > 0 when mindelay > 0.
- Evidence: resis/ResRex.c (ResInit, CmdExtResis, ResExtractNet's second cutoff), resis/ResSimple.c:965-1020
- As implemented (round R5, corrected in the R5 fix pass): magic-compat ON reads the delay the run's last simplified net left, 0 at the start of every run (it was kept for the session, so a later run read an earlier run's delay); OFF applies no delay cutoff to such a net. Tests: `tests/unit/extresist/output/geometry_run_test.cpp` "the second cutoff reads ResInit's zero delay with magic-compat ON" / "... applies no delay test without a delay with magic-compat OFF" (a simplified run, then a run with simplification off).
- Spec: `extresist-command` "Second cutoff after extraction" (sentence and a scenario per mode, R5 fix pass).
- Options: compat (as implemented) | replicate
- Recommendation: compat.
- Resolution: compat — with `magic-compat` ON a net whose run neither simplifies nor writes the lump file is tested against the delay the run's last simplified net left, 0 (ResInit) at the start of every `extresist` command; with it OFF no delay cutoff applies to such a net. Spec: `extresist-command` "Second cutoff after extraction" (sentence and a scenario per mode, citing the row). Tests: `tests/unit/extresist/output/geometry_run_test.cpp` "the second cutoff reads ResInit's zero delay with magic-compat ON" / "the second cutoff applies no delay test without a delay with magic-compat OFF". Approved 2026-11-27.

### Q-NETLIST-73: The FastHenry height of a node
- Kind: compat
- Status: approved 2026-11-27 (proposed in M7 round R5 by RESCMD, 2026-11-26; implemented per the standing rule; approved with the recommended option)
- Magic behavior: the node's height is taken from its last non-contact resistor, although the comment says the first.
- Evidence: resis/ResPrint.c (ResPrintFHNodes)
- As implemented (round R5): magic-compat ON takes the last; OFF the first. Tests: `tests/unit/extresist/output/geometry_run_test.cpp` (height per mode).
- Options: compat (as implemented) | replicate
- Recommendation: compat.
- Spec: `extresist-output` "FastHenry geometry file" (sentence and a scenario per mode, R5 fix pass).
- Resolution: compat — with `magic-compat` ON a FastHenry node's height is taken from its last non-contact resistor, as Magic; with it OFF from the first, as Magic's comment says. Spec: `extresist-output` "FastHenry geometry file" (sentence and a scenario per mode, citing the row). Tests: `tests/unit/extresist/output/geometry_run_test.cpp` "a FastHenry node's height per mode". Approved 2026-11-27.

### Q-NETLIST-74: ResAlignNodes skips the last resistor
- Kind: compat
- Status: approved 2026-11-27 (proposed in M7 round R5 by RESCMD, 2026-11-26; implemented per the standing rule; approved with the recommended option)
- Magic behavior: ResAlignNodes' loop stops before the last resistor, so that resistor is never aligned.
- Evidence: resis/ResPrint.c (ResAlignNodes)
- As implemented (round R5): magic-compat ON as Magic; OFF aligns every resistor. Tests: `tests/unit/extresist/output/fasthenry_test.cpp` (node alignment per mode).
- Options: compat (as implemented) | replicate
- Recommendation: compat.
- Spec: `extresist-output` "Geometry centerlines" (sentence and a scenario per mode, R5 fix pass; "FastHenry geometry file" refers to it).
- Resolution: compat — with `magic-compat` ON ResAlignNodes skips the last resistor, as Magic; with it OFF every resistor is aligned. Spec: `extresist-output` "Geometry centerlines" (sentence and a scenario per mode, citing the row). Tests: `tests/unit/extresist/output/fasthenry_test.cpp` "node alignment skips the last resistor with magic-compat ON" / "node alignment moves the ends of every resistor with magic-compat OFF". Approved 2026-11-27.

### Q-NETLIST-75: A failed `extresist box` leaves every option off
- Kind: compat
- Status: approved 2026-11-27 (proposed in M7 round R5 by RESCMD, 2026-11-26; implemented per the standing rule; approved with the recommended option)
- Magic behavior: RES_BOX returns on a failure without restoring ResOptionsFlags, so every on/off setting reads off afterwards.
- Evidence: resis/ResRex.c (CmdExtResis, RES_BOX)
- As implemented (round R5): magic-compat ON as Magic; OFF keeps the settings. Tests: `tests/unit/extresist/output/geometry_run_test.cpp` (box failure per mode).
- Options: compat (as implemented) | replicate
- Recommendation: compat.
- Spec: `extresist-command` "Command options" (sentence and a scenario per mode, R5 fix pass).
- Resolution: compat — with `magic-compat` ON an `extresist box` that finds no net leaves every on/off setting off, as Magic's RES_BOX; with it OFF the settings are restored. Spec: `extresist-command` "Command options" (sentence and a scenario per mode, citing the row). Tests: `tests/unit/extresist/output/geometry_run_test.cpp` "a failed extresist box clears the settings with magic-compat ON" / "a failed extresist box keeps the settings with magic-compat OFF". Approved 2026-11-27.

### Q-NETLIST-76: Devices in subcells are painted in the subcell's own coordinates
- Kind: compat
- Status: approved 2026-11-27 (proposed in M7 round R5 by RESNET, 2026-11-26; implemented per the standing rule; approved with the recommended option)
- Magic behavior: resMakeDevFunc paints the devices found by DBTreeSrTiles without the search's transform, so a device in a moved or rotated subcell lands at the wrong place.
- Evidence: resis/ResMain.c (DBTreeSrTiles, resMakeDevFunc)
- As implemented (round R5): magic-compat ON paints untransformed; OFF transforms to the root. The descent stops past 64 hierarchy levels in both modes (a crafted-input limit under the standing rule of 2026-11-25, approved). Tests: `tests/unit/extresist/network/build_test.cpp` "a device in a subcell is painted in its own coordinates with magic-compat ON" / "... at its place with magic-compat OFF", "the subcell device search stops 64 uses down" (both modes).
- R5 fix pass (review), both modes: the search visited every element of an array use, and an index range ending at INT32_MAX overflowed the loop (undefined behaviour, then a hang); it now visits only the elements DBArrayOverlap gives for the search area, y outer, as dbCellSrFunc does. Test: `build_test.cpp` "the subcell device search visits only the array elements under the device".
- Options: compat (as implemented) | replicate
- Recommendation: compat.
- Spec: `extresist-network` "Net geometry collection" (the stale "not painted" sentence replaced; a scenario per mode and one for the array search, R5 fix pass).
- Resolution: compat — with `magic-compat` ON devices found in subcells are painted in the subcell's own coordinates, as Magic's resMakeDevFunc; with it OFF they are transformed to the root. In both modes the subcell device search stops 64 hierarchy levels down (a crafted-input limit, approved under the standing rule of 2026-11-25) and visits only the array elements DBArrayOverlap gives for the search area. Spec: `extresist-network` "Net geometry collection" (a scenario per mode and one for the array search, citing the row). Tests: `tests/unit/extresist/network/build_test.cpp` "a device in a subcell is painted in its own coordinates with magic-compat ON" / "a device in a subcell is painted at its place with magic-compat OFF", "the subcell device search stops 64 uses down", "the subcell device search visits only the array elements under the device". Approved 2026-11-27.

### Q-NETLIST-77: An empty line before the common usage text when the tool's parser rejects a flag
- Kind: compat-neutral
- Status: approved 2026-11-28 (found by golden case NL-FLAT-20 in M7 round R6, 2026-11-27; implemented in both modes in the R6 integration per the standing rule; approved with the recommended option)
- Magic behavior: when a netlister's own flag parser rejects a flag (`ext2spice -T`), EFArgs prints `\n` with TxError and then the common usage text (`Standard arguments: ...`); for a tool without a parser it goes to the usage text directly. The command still returns TCL_OK.
- Evidence: extflat/EFargs.c:284-291; golden case NL-FLAT-20 (`expected/stderr.txt`)
- As implemented (round R6 integration): in both modes the usage diagnostic starts with an empty line when the tool's parser rejected the flag (`src/core/src/extflat/args.cpp` `ArgParser::extra_flag`). Test: `tests/unit/extflat/args_names_test.cpp` "Q-NETLIST-77: a flag the tool's parser rejects is followed by an empty line, then the usage text" (the parse takes no compat setting).
- Options: compat-neutral (as implemented: Magic's text in both modes) | omit the empty line with magic-compat OFF
- Recommendation: compat-neutral. It is message text only; NL-FLAT-20 replays byte-exact.
- Spec: `ext-flattening-hierarchy` "Common netlister arguments" (sentence and scenario "A flag the tool rejects is followed by an empty line").
- Resolution: compat-neutral — in both modes, when a netlister's own flag parser rejects a flag, the usage diagnostic starts with an empty line before the common usage text (`Standard arguments: ...`), as Magic's EFArgs; for a tool without a parser the usage text comes directly; the command still succeeds. Spec: `ext-flattening-hierarchy` "Common netlister arguments". Test: `tests/unit/extflat/args_names_test.cpp` (the parse takes no compat setting); golden case NL-FLAT-20 replays byte-exact. Approved 2026-11-28.

### Q-NETLIST-78: Truncated terminal attributes are shared by every instance of a cell
- Kind: compat
- Status: approved 2026-11-29 (found by golden case NETLIST-PDK-sky130_fd_sc_hd, macro_sparecell, in M7 round R7 by NETLIST, 2026-11-28; implemented per the standing rule; approved with the recommended option)
- Magic behavior: spcnAP and spcnAPHier write `'\0'` into the device terminal's `dterm_attrs` at the `area,perimeter` pair they read. In a flat run every instance of a definition visits the same Dev, so only the first instance written uses its terminal values; later instances find no pair and take the node's area and perimeter (once per node and resistance class, 0 after that). sky130 macro_sparecell: the second nor2_2 writes `ad=3.16` (the merged VPWR) where its own terminal says 0.26.
- Evidence: ext2spice/ext2spice.c:3736-3760 (spcnAP), ext2spice/ext2spice.c:3820-3833 (spcnAPHier); golden case NETLIST-PDK-sky130_fd_sc_hd (`flat/sky130_fd_sc_hd__macro_sparecell.spice`)
- As implemented (round R7, branch `m7-round7-netlist`): magic-compat ON shares the cut attribute text by Dev id, as Magic; OFF lets every instance write its own terminal values. Tests: `tests/unit/netlist/spice/shared_attrs_test.cpp` "Only the first instance of a cell writes its terminal attribute area and perimeter with magic-compat ON" / "Every instance of a cell writes its terminal attribute area and perimeter with magic-compat OFF".
- Options: replicate | fix | compat (as implemented)
- Recommendation: compat. ON is needed for the NETLIST-PDK replay; OFF gives each device the junction its own terminal declares.
- Spec: `netlist-spice-devices` "Terminal area and perimeter" (step 1 and the scenario "Terminal attributes of a cell used twice").
- Resolution: compat — with magic-compat ON a flat SPICE run shares each definition device's truncated terminal attribute text across every instance of the definition, as Magic's spcnAP/spcnAPHier, so only the first instance written takes its terminal `area,perimeter` and later instances take the node's area and perimeter (once per node and resistance class); with it OFF every instance writes the values its own terminal declares. Spec: `netlist-spice-devices` "Terminal area and perimeter". Tests: `tests/unit/netlist/spice/shared_attrs_test.cpp` (one per mode); golden case NETLIST-PDK-sky130_fd_sc_hd (macro_sparecell) replays with magic-compat ON. Approved 2026-11-29.
