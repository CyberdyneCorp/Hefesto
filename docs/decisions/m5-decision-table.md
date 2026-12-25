# M5 decision table: the 105 open questions blocking mask generation, GDS and CIF

M5 ("Mask generation, GDS and CIF", docs/roadmap.md) cannot start until every open question its specs cite has a `Resolution:` line. `python3 scripts/check_milestone_readiness.py --milestone M5` lists 105: 104 in `docs/decisions/open-questions/MASK.md` and Q-DRC-13 in `DRC.md`. Each entry was checked against Magic 8.3.694 (fc5daa9e, `/Users/leonardo/trabalho/magic`, read-only) and, where a PDK is named, against the sky130A, gf180mcuD and ihp-sg13g2 tech files. Each entry carries a rewritten `Recommendation:` line with the full reasoning; corrected evidence is marked `(corrected 2026-11-13: ...)`. **All 105 were approved on 2026-11-13** as drafted, with no option changed. Each entry now carries `Status: approved (recommendation drafted 2026-11-13, approved 2026-11-13)` and a `Resolution:` line, and `python3 scripts/check_milestone_readiness.py --milestone M5` reports `M5: ready`.

The standing rule for Magic bugs and quirks is compat: `magic-compat` ON copies Magic, OFF does the intended thing. Most rows follow it. Where they do not, the row says why: replicate when Magic defines no corrected behaviour or the quirk is an internal unit or order choice that byte identity needs, fix when the quirk loses data, is undefined behaviour, or has no Magic output to match.

Recommendation kinds (X-2, docs/decisions/cross-cutting.md):

- **replicate**: do what Magic does, in both modes.
- **compat**: replicate with `magic-compat` ON and use the corrected behavior with it OFF (tier 2).
- **fix**: corrected behavior in both modes (tier 1, or tier 3 when there is no Magic output to match).
- **platform**: a Hefesto platform decision (X-3/X-4).
- **other**: none of the above.

## Judgement items

None remain of the 105 drafted on 2026-11-13 (all approved as drafted). The four rows drafted in round 7 (Q-MASK-418, Q-MASK-419, Q-MASK-420 and Q-MODEL-37) were approved by the user on 2026-11-17 (see "User decisions of 2026-11-17 (round 7)"). Q-MASK-204 and Q-MASK-318 were judgement items in the first draft; review against Magic's source showed that the standing rules decide both (Q-MASK-204 by the compat rule and the byte-identical exit criterion, Q-MASK-318 by X-2 tier 1 because it loses data). What is left is cost and scope, in the next section.

## Effort and scope notes

- **Q-MASK-204 (compat): bplane emulation.** With magic-compat ON, Hefesto's cell-use index must reproduce Magic's enumeration order exactly: LIFO inBox, the re-placement of uses by DBReComputeBbox (database/DBcellbox.c:728-764), the bin rebuild at 10 or more uses on a non-surrounding search (bplane/bpBins.c:651), bin geometry and the bin walk. Each writer must make Magic's searches and enumerate where Magic does. Both writers first load the subtree with `DBCellReadArea` over the root's bounding box (calma/CalmaWrite.c:316, cif/CIFwrite.c:137), a recursive `BPE_OVERLAP` search that shrinks the area by 1 (bplane/bpEnum.c:104-106) and so rebuilds the bins of the root, and of any cell whose transformed area does not surround its uses, once it has 10 or more uses (corrected after the plan review, see "Corrections after the M5 plan review"). GDS SREFs are then taken before CIFGenSubcells (calma/CalmaWrite.c:1486, :1510-1514), so the first `gds write` of a fresh session is unbinned only for cells under 10 uses or whose loading search surrounded them; CIF numbering before it (cif/CIFwrite.c:333) and CIF `C` calls after it (:467), so CIF calls are binned for any cell with 10 or more uses that has an interaction (cif/CIFhier.c:885-902) or is larger than one step square (drc/DRCsubcell.c:451). Replicating only the unbinned order would fail those CIF goldens and any GDS golden of a second write; a canonical order in both modes would give up the byte-identical criterion. `.mag` writes uses alphabetically (database/DBio.c:4775-4791), so the OFF order is stable. The golden harness must pin Magic's session state: one write per fresh session, no DRC or extraction before it, unless a case tests history on purpose.
- **Q-MASK-318 (fix): CIF read symbol table.** Within one read, symbol n (in `C n` and in `DS n`) always maps to a cell created by that read, collisions become `n_k`, and no in-memory cell is cleared. The forward-call path (`C n` before `DS n`, cif/CIFrdcl.c:1355) needs the same rule as `DS` (:484-486). `DD n` is compat (ON: one symbol; OFF: every symbol >= n, as CIF 2.0).

## Decision table

Every row is approved (2026-11-13, or on the date the row gives for later entries); the Recommendation column is the decision recorded in the entry's `Resolution:` line. Each row's full text is the entry's `Recommendation:` line. Where the draft changes the entry's original recommendation, that line ends with `(corrected 2026-11-13, was ...)`.

### Output styles and operators

| ID | Question | Kind | Recommendation |
|---|---|---|---|
| Q-MASK-1 | grow-grid rounds by \|c\| mod g on both sides | **compat** | ON: move edges by \|c\| mod g; OFF: round outward to the g-grid (floor/ceil) |
| Q-MASK-2 | close threshold is an area but normalised as a length | **compat** | ON: linear threshold scaling; OFF: quadratic, exact 64-bit comparison; units unchanged |
| Q-MASK-3 | bridge/bridge-lim test the wrong bottom neighbour for the SE corner | **compat** | ON: bottom-left neighbour for the pass-1 SE corner; OFF: bottom neighbour at the right end, as pass 2 |
| Q-MASK-5 | bridge-lim searches database planes with mask-unit coordinates | **compat** | ON: mask-unit search and unscaled erase on database planes; OFF: convert units; warn when scaleFactor ≠ 1 |
| Q-MASK-6 | tagged uses internal-unit label coordinates against mask planes | **compat** | ON: Magic's unit mix on output and input (IHP reads depend on it); OFF: convert the label rect to the plane's units |
| Q-MASK-7 | not-square drops all non-Manhattan geometry | **compat** | ON: drop split tiles, bottom type for all neighbours; OFF: copy triangles, side-correct neighbour types |
| Q-MASK-8 | gridlimit is never rescaled and has two interpretations | **replicate** | store and apply gridlimit as written; warn when the expander ≠ 10 in a style with bloat-all (amended 2026-11-14) |
| Q-MASK-10 | style name prefix shadowing | **fix** | exact-name (and base+variant) style matching, with a warning; only styles Magic drops change |
| Q-MASK-11 | `labels ... text` has no effect | **replicate** | `labels ... text` in cifoutput is the same as `labels ...` |
| Q-MASK-13 | bloat-all prevents unit reduction | **replicate** | bloat-all counts as 1 in both GCDs (keeps expander 10 and GDS UNITS for every PDK) |
| Q-MASK-15 | grow-min geometric formula is incomplete | **replicate** | port the grow-min algorithm exactly (int product, double sqrt, truncation); lint non-rect_only use |
| Q-MASK-18 | interaction radius not recomputed when no reduction occurs | **compat** | ON: keep the stale radius after a non-reducing rescale; OFF: always recompute the halo |
| Q-MASK-20 | bloat-or on split tiles ignores corner extensions | **replicate** | two leg rectangles plus the shifted triangle (or Euclidean grow), as Magic |
| Q-MASK-21 | interacting tests against database types use truncating division | **compat** | ON: truncating division for database-type tests; OFF: outward rounding |
| Q-MASK-22 | net with no layer list adds nothing | **replicate** | `net` without layers adds nothing; lint warnings for empty and CIF/temp layer lists |
| Q-MASK-23 | bbox operator uses the database cell bounding box | **replicate** | bbox of the cell being generated (paint, subcells, label anchors; no text extents) |
| Q-MASK-26 | hierarchical truncation returns partial layer geometry | **replicate** | replicate the hierarchical truncation; the residual question is Q-MASK-402 |
| Q-MASK-27 | squares grid-limit fix diverges for negative coordinates | **compat** | ON: sign-blind grid-limit shrink; OFF: sign-aware correction, as slots |
| Q-MASK-29 | unit normalisation can truncate the scale factor (2026-11-14) | **replicate** | reduce by min(lexpand, gcd(scale, expander)) in both modes; OFF also warns that the scale was rounded |
| Q-MASK-30 | operator distances past the usable plane (2026-11-14) | **fix** | refuse grow/shrink/bridge/bloat distances above db::kPlaneMax, clamp bloat pairs and rescaled values, in both modes (fixed deviation) |
| Q-MASK-35 | contact-cut values and cifoutput scale factor past the usable plane (2026-11-17) | **fix** | refuse `squares`/`squares-grid`/`slots` values and a `scalefactor` above db::kPlaneMax, clamp rescaled values, 64-bit cut kernels, in both modes (fixed deviation) |
| Q-MASK-417 | the interaction filters never paint (2026-11-17) | **compat** | ON: `overlapping`, `nonoverlapping`, `interacting`, `noninteracting` give an empty layer, as Magic; OFF: the region filter as specified |
| Q-MASK-418 | squares and slots regions leave earlier regions marked processed (2026-11-17, round 7) | **compat** | ON: the squares, squares-grid and slots region pass clears only a region's start tile, as Magic; OFF: clears each whole region |
| Q-MASK-420 | `maxrect` leaves earlier regions marked processed (2026-11-17, round 7) | **compat** | ON: `maxrect` clears only a region's start tile, so a later non-simple region's largest rectangle can lie on earlier regions' tiles, as Magic; OFF: clears each whole region |

### DRC mask-layer rules

| ID | Question | Kind | Recommendation |
|---|---|---|---|
| Q-DRC-13 | Mask error coordinate mapping truncates toward zero | **compat** | ON: truncation, widening, and dropping collapsed area/maxwidth errors; OFF: outward rounding; diagnostic counts drops in both |
| Q-DRC-27 | mask-layer Euclidean corner radius limited to 4095 mask units (2026-11-14) | **compat** | ON: corner distance modulo 4096 (dCD_radial packing); OFF: the full corner distance |

### GDS read

| ID | Question | Kind | Recommendation |
|---|---|---|---|
| Q-MASK-110 | Structure with trailing garbage leaves input planes uncleared | **compat** | ON: uncleared planes leak into the next structure; OFF: clear them and drop the malformed structure |
| Q-MASK-111 | "Rewound" flag is session-global and never reset | **compat** | ON: session-global rewound flag; OFF: reset per read (diagnostics only) |
| Q-MASK-113 | Round path ends (PATHTYPE 1) read as flush | **compat** | ON: PATHTYPE 1 read as flush; OFF: as type 2 with a warning |
| Q-MASK-114 | Path end extensions applied per axis | **compat** | ON: per-axis end extension, negatives ignored; OFF: along the segment, negatives shorten |
| Q-MASK-115 | Negative (absolute) path widths dropped | **compat** | ON: W ≤ 0 dropped; OFF: W < 0 used as an absolute (unmagnified) width with a warning |
| Q-MASK-116 | Duplicate-point removal skips the head pair | **compat** | ON: head duplicate point kept; OFF: removed |
| Q-MASK-118 | Path outline uses H = 1.5708 and savetheta = 0 for the first segment | **compat** | ON: H = 1.5708 and savetheta = 0 for the first joint; OFF: π/2 and the first segment's angle |
| Q-MASK-119 | savepaths stores input units in a dimension property | **compat** | ON: savepaths values in CIF input units; OFF: internal units |
| Q-MASK-120 | TEXT WIDTH honored only right after PRESENTATION | **compat** | ON: TEXT WIDTH only right after PRESENTATION; OFF: anywhere before STRANS |
| Q-MASK-121 | Label positions truncated toward zero | **compat** | ON: label positions truncated toward zero; OFF: floor division |
| Q-MASK-122 | Inconsistent font-size units between DRC default, 1 µm cap and MAG | **replicate** | port the three font-size formulas exactly (DRC default, MAG with +0.5, WIDTH) |
| Q-MASK-123 | Pin placeholder converts text-kind labels to ports | **compat** | ON: placeholder turns text labels into ports; OFF: port data only from port-kind layers |
| Q-MASK-124 | AREF row spacing rounding discarded | **compat** | ON: truncated AREF ysep; OFF: rounded, as for columns |
| Q-MASK-125 | Unknown instance property stops property parsing | **compat** | ON: unknown PROPATTR stops property parsing; OFF: skip the pair and continue |
| Q-MASK-126 | Look-ahead seek assumes minimal STRNAME padding | **fix** | seek back using the real STRNAME record length |
| Q-MASK-128 | Home-directory substitution in GDS_FILE uses the wrong string | **fix** | apply the `~` substitution to the GDS path itself (Magic stores a .mag path: data loss) |
| Q-MASK-129 | GDS_FILE stores the path as found on the search path | **compat** | ON: GDS_FILE as found on the search path; OFF: absolute canonical path |
| Q-MASK-130 | `gds rescale no` also forces warning level "limit" | **compat** | ON: `gds rescale no` also sets warning level `limit`; OFF: leaves it |
| Q-MASK-132 | Host dependencies (time zone, PDK variables, gzip) | **platform** | host local zone with a pinned-zone override for tests; PDK variables from Tcl globals (settings on iPadOS); bundled zlib |
| Q-MASK-134 | BGNSTR year interpreted as years since 1900 | **compat** | ON: year as tm_year with 32-bit truncation; OFF: full years accepted, no overflow |
| Q-MASK-135 | `gds warning redirect` file holds only message prefixes (2026-11-14) | **fix** | whole messages, prefix and body, go to the redirect file and nothing to the console, in both modes (Magic's Tcl build splits each message) |
| Q-MASK-136 | `promptload gds` reads the root name of the picked file (2026-11-16) | **compat** | ON: `gds read <root>`, as wrapper.tcl; OFF: the picked path when the root name does not find the picked file |

### GDS write

| ID | Question | Kind | Recommendation |
|---|---|---|---|
| Q-MASK-200 | Permissive GDS character table swaps '%' and '&' | **compat** | ON: permissive table swaps `%`/`&` (IHP output byte-identical); OFF: identity mapping |
| Q-MASK-201 | UNITS values stick after an angstrom write | **fix** | UNITS derived from the current style on every write (Magic's sticky value writes 10× too small) |
| Q-MASK-202 | Modification date is current time, documentation says zero | **compat** | ON: modification date is the current time; OFF: t = 0, as gds.html documents |
| Q-MASK-203 | Dates depend on the host time zone | **replicate** | host local time zone; goldens and CI run with TZ=UTC |
| Q-MASK-204 | Order of SREFs and structures depends on the cell-use index's binning state | **compat** | ON: exact bplane enumeration order, sampled where Magic samples it; OFF: canonical reverse-insertion order |
| Q-MASK-205 | Order of port labels with equal port index | **replicate** | stable sort of the reversed label list (glibc order on the Linux reference image), independent of the host libc |
| Q-MASK-206 | Port labels dropped when the type has no `labels ... port` declaration | **compat** | ON: port label without a port layer omitted; OFF: written on the port-text layer; warn in both |
| Q-MASK-207 | string-limit truncation of odd-length strings keeps 31 characters | **compat** | ON: odd strings keep 31 characters under string-limit; OFF: the last 32 |
| Q-MASK-209 | Sanitized structure names are not checked for uniqueness | **fix** | uniquify colliding sanitized STRNAMEs as `XXXXX<calmanum>` (itself checked, `_k` if taken) with a warning |
| Q-MASK-210 | Default extension test looks for '.' anywhere in the path | **compat** | ON: no extension if the path has any `.`; OFF: test the basename only |
| Q-MASK-211 | Vendor full-dump prefix uses random() | **compat** | ON: own glibc TYPE_3 random() shared with `random`/`random seed`; OFF: prefix from a file-name hash |
| Q-MASK-212 | Full-dump unit check depends on the `gds readonly` setting at write time | **fix** | always check the vendor library's units; abort the dump once per library |
| Q-MASK-214 | Forward-reference renaming in full dumps | **compat** | ON: Magic's dangling forward-reference names, with a warning; OFF: appended structures take the recorded name |
| Q-MASK-215 | All structures of a full dump get the triggering cell's creation date | **compat** | ON: `datestamp` or the triggering cell's date, as Magic; OFF: the source file's creation date unless `datestamp` is set |
| Q-MASK-216 | Copied SNAME records are not updated for renamed cells | **compat** | ON: copy SNAMEs verbatim and warn; OFF: rewrite SNAMEs to current names |
| Q-MASK-217 | Merged polygons may contain slits and may be split arbitrarily | **replicate** | port Magic's merge and collinear passes exactly |
| Q-MASK-219 | Write with no output style leaves an empty file | **fix** | check the output style before the file is opened (no truncation of an existing file) |
| Q-MASK-221 | Text magnification scale is read-only | **compat** | ON: MAG ignores magscale; OFF: MAG divided by magscale |
| Q-MASK-222 | 32-bit overflow in coordinate scaling | **fix** | 64-bit coordinate arithmetic; a value outside I4 fails the write |
| Q-MASK-223 | gzip byte stream depends on the zlib build | **platform** | any conforming gzip writer; compare decompressed bytes |
| Q-MASK-225 | Incompatible expander writes mis-scaled output | **compat** | ON: write mis-scaled with Magic's errors; OFF: refuse before opening the file |
| Q-MASK-226 | Abstract-view failure leaves a partial but terminated file | **compat** | ON: partial, terminated library; OFF: validate abstract views before opening the file |
| Q-MASK-228 | bridge-lim passes 1 and 2 modify the plane they are enumerating | **compat** | ON: passes 1 and 2 enumerate the plane they paint; OFF: enumerate a snapshot |
| Q-MASK-229 | bridge-lim erases whole limiting tiles, not only their part inside the bridge | **compat** | ON: erase whole limiting tiles, unscaled; OFF: erase only the clipped part, in mask units |
| Q-MASK-230 | bloat-all leaves contact-image trigger tiles marked | **compat** | ON: stale trigger marks within the generation pass; OFF: reset every searched plane |
| Q-MASK-231 | bloat-all seeding depends on trigger order when d = 0 | **compat** | ON: seed only the first unprocessed tile; OFF: seed every overlapping region |
| Q-MASK-232 | bloat-all converts mask-layer triggers to internal units with truncation toward zero | **compat** | ON: truncating trigger conversion; OFF: outward rounding |
| Q-MASK-233 | hierarchy depth limit of the GDS and CIF writers (2026-11-14) | **fix** | a hierarchy deeper than 1024 levels fails the write (GDS-WRITE-014 / CIF-WRITE-008, empty file), in both modes (Magic overflows the stack) |
| Q-MASK-234 | `writeall` of an unavailable cell whose `.mag` exists loses its paint (2026-11-16) | **fix** | read the existing file before writing, in both modes |
| Q-MASK-235 | `writeall` of an undefined cell reads its own empty file (2026-11-16) | **compat** | ON: as Magic (format error, timestamp 0); OFF: an empty `.mag` carrying the new timestamp |

### Mask input styles and CIF I/O

| ID | Question | Kind | Recommendation |
|---|---|---|---|
| Q-MASK-31 | input scale normalisation can truncate the scale factor (2026-11-14) | **replicate** | reduce by min(gcd(M, distances), gcd(S, M)) in both modes; OFF also warns that a value was truncated (MASK-INPUT-009) |
| Q-MASK-34 | input scale factor and layout rescaling past the usable plane (2026-11-17) | **fix** | refuse a `cifinput` `scalefactor` above db::kPlaneMax (the style uses 1), clamp rescaled layout coordinates to the plane, in both modes (fixed deviation) |
| Q-MASK-36 | input grow distances and grow arithmetic past the usable plane (2026-11-19) | **fix** | refuse a `cifinput` `grow`/`grow-grid`/`shrink` distance above db::kPlaneMax, clamp rescaled input distances, 64-bit grow, shrink and grow-min kernels, in both modes (fixed deviation) |
| Q-MASK-32 | cifinput statement before the first style line (2026-11-14) | **compat** | ON: the section and the tech load fail, as CIFReadTechLine returning FALSE; OFF: statement ignored with a warning (MASK-INPUT-018) |
| Q-MASK-300 | cifinput "nanometers"/"angstroms" overwrites the decimal multiplier | **compat** | ON: unit keyword sets M; OFF: multiplies M, as on output; warn for decimal + unit |
| Q-MASK-301 | labels kind "sticky" identical to "text" | **replicate** | `sticky` is the same as `text` |
| Q-MASK-302 | style statement prefix-matches existing style names | **compat** | ON: prefix match merges styles; OFF: exact match; warn in both |
| Q-MASK-303 | istyle selection ambiguous even with an exact match | **fix** | an exact istyle name wins over prefix matches |
| Q-MASK-306 | input grow/shrink algorithm depends on the output style | **compat** | ON: input grow follows the output style's grow-euclidean; OFF: always square |
| Q-MASK-307 | boundary/mask-hints operators on regular input layers use output semantics | **compat** | ON: output-semantics OR in layer rules; OFF: no-op there; warn in both |
| Q-MASK-309 | copyup ignored by the CIF reader | **compat** | ON: CIF calls ignore copyup; OFF: apply the child's copyup planes on `C` (backward calls) |
| Q-MASK-310 | tagged on input mixes internal and read units | **compat** | ON: unscaled label search on read planes (IHP depends on it); OFF: scale by S |
| Q-MASK-311 | labels statement under a templayer stores a CIF index as a Magic type | **compat** | ON: CIF index used as a Magic type (sky130 FILLOBSPOLY); OFF: ignore with a warning; invalid index guarded in both |
| Q-MASK-314 | 95 rescale does not update the symbol scale | **fix** | after a 95 rescale, double the symbol numerator (Magic corrupts later geometry) |
| Q-MASK-315 | odd box lengths are truncated asymmetrically | **compat** | ON: truncate odd box lengths; OFF: subdivide read units so the box is exact |
| Q-MASK-316 | round flash read as a square | **replicate** | round flash painted as its bounding square |
| Q-MASK-317 | "9 name" outside a definition renames the edit cell | **compat** | ON: top-level `9` renames the edit cell; OFF: ignored with a warning |
| Q-MASK-318 | DD/DS reuse and redefinition of renamed symbols | **fix** | symbol n always maps to a cell created by this read (`n_k` on collision); no existing cell is cleared; DD compat (OFF: all symbols >= n) |
| Q-MASK-320 | .cif always appended to file names | **compat** | ON: always append `.cif`; OFF: only when missing; pickers pass the root name in both |
| Q-MASK-321 | flat CIF named __CIF2__ and without labels | **compat** | ON: `__CIF2__` without labels; OFF: root name and flattened labels |
| Q-MASK-322 | label text not escaped in CIF output | **compat** | ON: verbatim label text with a warning; OFF: whitespace and `;` → `_` |
| Q-MASK-323 | CIF symbol numbering depends on instance enumeration order | **compat (follows Q-MASK-204)** | numbering and `C` call order use the current mode's use enumeration order; ON: numbering at CIFwrite.c:333 (after the subtree-loading search, which can bin the cell), calls at :467, as Magic |
| Q-MASK-324 | CIF header contains host/time fields | **platform** | same preamble lines; @@tool is Hefesto; six host/build lines masked in goldens |
| Q-MASK-325 | cif coverage counts triangles as rectangles | **compat** | ON: split tiles count as full rectangles; OFF: half area, exact |
| Q-MASK-326 | calma number list of exactly 255 entries rejected | **compat** | ON: 255+ list entries rejected; OFF: no entry limit |
| Q-MASK-327 | default 94 label sticky flag uses a mismatched layer search | **compat** | ON: Magic's mismatched sticky search; OFF: the current `L` layer's kind |
| Q-MASK-330 | not-square drops non-manhattan geometry | **compat** | same as Q-MASK-7 for input styles |
| Q-MASK-331 | warning redirect not honored for CIF input | **compat** | ON: CIF read ignores the redirect file; OFF: CIF messages go to it |
| Q-MASK-332 | flat CIF write lacks reducer check (confirmed 2026-11-14) | **fix** | `cif flat` refuses reducer 0 like `cif write` (CIF-WRITE-003, empty file), in both modes (Magic divides by zero) |
| Q-MASK-333 | CIF wires use square end extensions | **replicate** | square half-width wire ends |
| Q-MASK-334 | grow-grid does not snap upper edges to the grid (duplicate of Q-MASK-1) | **compat** | same as Q-MASK-1 for input styles |
| Q-MASK-335 | malformed CIF call transformation is used unscaled | **compat** | ON: place the call with the partial unscaled transform; OFF: skip the call |
| Q-MASK-338 | CIF label-layer tiles are scaled twice (2026-11-14) | **compat** | ON: label-layer tiles multiplied by S, then divided by R, as Magic; OFF: divided by R only |
| Q-MASK-339 | CIF header of a technology without a version section (2026-11-14) | **compat** | ON: the start-up technology's `0.0` / `Minimum technology file structure`; OFF: `unknown` and no `@@techdesc` line |
| Q-MODEL-37 | the 512-piece limit changes the tiling of real GDS reads (2026-11-17, round 7; `open-questions/MODEL.md`) | **fix** | read-plane triangles: at most 1024 pieces per paint from a read pool of 65536 + 1024 per triangle, at most 65536 per polygon; database paints keep 512; both modes |

### Hierarchical generation

| ID | Question | Kind | Recommendation |
|---|---|---|---|
| Q-MASK-33 | array replication windows of later layers (2026-11-14) | **compat** | ON: layers after the first copy their low-phase edges from the core windows Magic left in A and B; OFF: every layer from the named windows |
| Q-MASK-400 | Phantom interaction area around the origin | **compat** | ON: the (0,0) seed adds a phantom area; OFF: skip it; shared with hierarchical DRC |
| Q-MASK-401 | Vendor-cell exclusion during flattening never applies | **replicate** | vendor paint always copied; `see-no-vendor` parsed and stored, no effect |
| Q-MASK-402 | Hierarchy-stopping operators leave a partial layer result | **compat** | ON: the partial plane joins the residual; OFF: a stopped layer has no residual; warn in both |
| Q-MASK-403 | Layers that depend on bbox/boundary layers stay hierarchical | **compat** | ON: dependents of bbox/boundary layers stay hierarchical; OFF: removed transitively |
| Q-MASK-404 | Halo radius ignores several operators | **compat** | ON: Magic's radius; OFF: also count bloat-max/min and bridge widths |
| Q-MASK-405 | Non-distributive operators do not force hierarchical processing | **compat** | ON: Magic's force set; OFF: grow-min, not-square, orthogonal, maxrect also force |
| Q-MASK-406 | Array element filter with reversed index ranges | **compat** | ON: signed index filter; OFF: absolute distance from the corner |
| Q-MASK-407 | Zero-separation arrays (amended 2026-11-14) | **fix** | an array use with pitch 0 along a repeated axis gets no array correction, in both modes, no warning (Magic divides by zero) |
| Q-MASK-409 | Grow-slivers details | **compat** | ON: Magic's sliver geometry; OFF: rescaled min-width, full growth, both axes; no stdout prints |
| Q-MASK-410 | CIFhier property ignored by CIF writer | **compat** | ON: CIF writer ignores CIFhier; OFF: honours it like GDS |
| Q-MASK-411 | Flat CIF output loses labels and mask hints, names cell __CIF2__ | **compat** | ON: flat CIF loses labels and hints; OFF: copies them, root name |
| Q-MASK-412 | `net` operator in own-paint generation uses a stale dummy cell | **fix** | search the cell being generated, in both modes (Magic crashes in a fresh session, else searches the previous cell) |
| Q-MASK-413 | `cif unfracture` needs a dummy argument (= D-20) | **compat** | ON: third word only queries, with a warning; OFF: third word sets the switch |
| Q-MASK-414 | Progress reporting and event blocking during interaction processing | **platform** | progress callback, cancellation without partial output, snapshot isolation |
| Q-MASK-415 | `cif unfracture` merge area (2026-11-14) | **compat** | ON: CIFGen's internal-unit search area on the mask-unit plane, as Magic; OFF: the whole generated layer |
| Q-MASK-416 | GDS and CIF input bounds Magic does not have (2026-11-16) | **fix** | read-polygon work budget 2^24 + 16 n^2 (fixed part 2^22 since the 2026-12-24 amendment, M5-S11), 64-level use-index sub-binning cap (Magic segfaults), gzip inflate cap; both modes |
| Q-MASK-419 | `expand` and `unexpand` act below unexpanded instances and use dbExpandFunc's surround test (2026-11-17, round 7) | **compat** | ON: Magic's DBExpandAll/dbExpandFunc; OFF: the documented `cmd-hierarchy` rules, every array element under the box considered |

### Technology file

| ID | Question | Kind | Recommendation |
|---|---|---|---|
| Q-TECH-33 | repeat blocks with a huge count (2026-11-17; `open-questions/TECH.md`) | **fix** | one tech read spends at most 100000 lines in `repeat` passes, then TECH-REPEAT-003 and the rest is read once, in both modes |

## Counts

| Kind | Count | IDs |
|---|---|---|
| compat | 86 | Q-DRC-13, Q-DRC-27, 1, 2, 3, 5, 6, 7, 18, 21, 27, 32, 33, 110, 111, 113, 114, 115, 116, 118, 119, 120, 121, 123, 124, 125, 129, 130, 134, 136, 200, 202, 204, 206, 207, 210, 211, 214, 215, 216, 221, 225, 226, 228, 229, 230, 231, 232, 235, 300, 302, 306, 307, 309, 310, 311, 315, 317, 320, 321, 322, 323, 325, 326, 327, 330, 331, 334, 335, 338, 339, 400, 402, 403, 404, 405, 406, 409, 410, 411, 413, 415, 417, 418, 419, 420 |
| replicate | 18 | 8, 11, 13, 15, 20, 22, 23, 26, 29, 31, 122, 203, 205, 217, 301, 316, 333, 401 |
| fix | 24 | Q-TECH-33, Q-MODEL-37, 10, 30, 34, 35, 36, 126, 128, 135, 201, 209, 212, 219, 222, 233, 234, 303, 314, 318, 332, 407, 412, 416 |
| platform | 4 | 132, 223, 324, 414 |

Bare numbers are Q-MASK IDs. Q-MASK-323 is counted as compat (it follows Q-MASK-204). Q-MASK-318 is counted as fix; its DD sub-rule is compat. Total 131: the 105 of 2026-11-13, Q-MASK-29 and Q-MASK-30 of the round 2 review, Q-MASK-412 (completed after the round 2 captures), Q-MASK-31, Q-MASK-32, Q-MASK-33, Q-MASK-407 (amended) and Q-DRC-27 of the round 3 review, and Q-MASK-135, Q-MASK-233, Q-MASK-332 (resolved 2026-11-07, first tabled here), Q-MASK-338, Q-MASK-339 and Q-MASK-415 of the round 4 review, all of 2026-11-14, and Q-MASK-136, Q-MASK-234, Q-MASK-235 and Q-MASK-416 of the round 5 review (2026-11-16), and Q-MASK-34, Q-MASK-35, Q-TECH-33 and Q-MASK-417 of 2026-11-17, and Q-MASK-418, Q-MASK-419, Q-MASK-420 and Q-MODEL-37 of round 7 (2026-11-17), and Q-MASK-36 of 2026-11-19: 132 in all. Q-MASK-216, Q-MASK-320 and Q-MASK-414 were amended in the round 5 review, Q-MASK-21 on 2026-11-17 (its ON truncation is no longer observable).

Pending (proposed, not in the table): none.

## User decisions of 2026-11-14 (round 2 review)

Taken on the round 2 review of PR #53; each entry's `Resolution:` line is in `open-questions/MASK.md`.

1. **Q-MASK-30** (new, **fix**): grow, shrink, bridge and bloat distances above `db::kPlaneMax` (1073741818) stay rejected in both `magic-compat` settings, bloat pair distances and rescaled values are clamped to it. Magic overflows (undefined behaviour), so this is a fixed deviation with no Magic output to match; no golden case uses such a distance, so `tests/golden/deviations.toml` has no entry. `mask-output-styles` "Operator statement arguments" states it.
2. **Q-MASK-29** (new, **replicate**, with a magic-compat OFF warning): the unit normalisation reduces by min(lexpand, gcd(scale, expander)), as CIFTechOutputScale does, so a 10/10 style with bloat-all under `scalegrid 1 3` becomes 10/3 and then 3. Both modes copy the arithmetic; with `magic-compat` OFF Hefesto warns that the style's scale was rounded (MASK-STYLE-007), at load and after every rescale. `mask-output-styles` "Unit normalisation" has the scenario "Scale factor truncated by the reduction".
3. **Q-MASK-8** (amended): the expander ≠ 10 warning (MASK-STYLE-004, native only) fires only for styles that use bloat-all, after the load and after every rescale. `cif ostyle density` (sky130A, ihp-sg13g2) and `cif ostyle metfill` (gf180mcuD) no longer warn (`tests/unit/mask/style/pdk_test.cpp`, both modes).
4. **Q-MASK-412** (completed, **fix**): the entry had no Status or Resolution line, and MASK-HG-020 cited it. The round 2 captures settled the open point: Magic crashes (SIGSEGV in CmdFindNetProc, NULL CIFDummyUse) on the first `net` generation of a fresh session, and otherwise searches the previously processed cell. In both `magic-compat` settings the `net` operator searches the cell being generated; `mask-output-operators` "net" states it. MASK-HG-020's `b.gds` gets a fix deviation in `tests/golden/deviations.toml` once GEN replays the case (it is still `deferred = "M5"`); MASK-OP-022 and MASK-OS-012 need none.
5. **CIF read spec gaps of task 11.1** (no new entries): `cif-format-io` now states the 95 rescale cap at 2^30 (fix, both modes), the Q-MASK-315 OFF outward rounding when the read units cannot be subdivided, the Q-MASK-317 and Q-MASK-309 OFF warning texts, the "used but not defined" report in Magic's cell-table order (replicate, both modes) and the translation before a mid-command subdivision (compat: ON as Magic, OFF scaled).

## User decisions of 2026-11-14 (round 3 review)

Taken on the round 3 integration report (PR #55); each entry's `Resolution:` line is in `open-questions/MASK.md` or `open-questions/DRC.md`.

1. **Q-MASK-31** (new, **replicate**, with a magic-compat OFF warning): the cifinput twin of Q-MASK-29. CIFTechInputScale divides by min(gcd(M, distances), gcd(S, M)), which can truncate S and the distances; Hefesto copies it in both modes and warns with `magic-compat` OFF (MASK-INPUT-009). Code unchanged; `mask-input-styles` "Scale normalization" step 2 and the scenario "Scale factor truncated by the reduction" state it.
2. **Q-MASK-32** (new, **compat**): a `cifinput` statement before the first `style` line fails the section and the tech load with `magic-compat` ON, as Magic's CIFReadTechLine returning FALSE does (TECH-SECTION-007 now lists `cifinput`); with it OFF the statement is ignored with a native warning (MASK-INPUT-018). Behaviour change: before, the load continued in both modes and only `InputStyleSet::section_failed` recorded it. Q-MASK-17, the cifoutput twin, fails in both modes and is unchanged. Tests: `tests/unit/mask/input/grammar_test.cpp`, `tests/unit/tech/commands_test.cpp`.
3. **Q-MASK-33** (new, **compat**): Magic's low-phase array replication leaves the core windows in its A and B rectangles, so later layers copy their edges from the core windows; `magic-compat` ON replicates it, OFF uses the windows of "Array correction replication" for every layer. Code unchanged (round 3); `mask-hierarchical-generation` "Array correction replication" states both modes.
4. **Q-MASK-407** (amended, **fix**): an array use whose pitch is 0 along a repeated axis gets no array correction, in both modes and without a warning (the 2026-11-07 resolution said one element and a warning). Code unchanged (round 3); the regression test now runs both modes and both axes, and `mask-hierarchical-generation` has the scenario "Zero pitch along a repeated axis".
5. **Q-DRC-27** (new, **compat**): the mask-layer Euclidean corner radius is `cdist & 0xfff` with `magic-compat` ON and the full corner distance with it OFF, as Q-DRC-20 decided for the layout rules. Behaviour change: before, both modes wrapped. Test: `tests/unit/drc/check/mask_check_test.cpp` (corner distance 4096, both modes).
6. **gds-read scenarios** (no new entries): "Odd width rounds outward" holds with `magic-compat` OFF; ON gives y∈[-2,2] (Magic's H = 1.5708, Q-MASK-118). "Text-kind pin shape" gives port index 0 with ON. Read-only cells are queued for DRC by the end-of-read cleanup (CIFReadCellCleanup), only the per-structure mark skips them. Magic's `gds warning redirect` file holds only the message prefixes (its Tcl build sends the message body to the console); Hefesto writes whole messages to the file.

## User decisions of 2026-11-14 (round 4 review)

Taken on the round 4 review of the GDS and CIF writers (PR #56); each entry's `Resolution:` line is in `open-questions/MASK.md`.

1. **Q-MASK-338** (drafted in the round 4 review, now approved, **compat**): with `magic-compat` ON a `labellayer` tile is multiplied by the scale factor S before the division by the reducer, as Magic's cifWriteLabelFunc does although the tile is already in output units; with it OFF it is only divided by R. Code as landed in round 4; `cif-format-io` "CIF output labels" now says "resolution: compat". Tests: `tests/unit/cif/write/format_test.cpp` (both modes), golden MASK-CF-028 (ON).
2. **Q-MASK-415** (new, **compat**, split from Q-MASK-413): `cif unfracture` merges each generated layer over CIFGen's internal-unit search area with `magic-compat` ON, as Magic does on its mask-unit plane (cif/CIFgen.c:5784-5786), and over the whole generated layer with it OFF. Behaviour change: round 4 merged over the search area times the scale factor with OFF; `mask::unfracture_layer` now merges the whole plane. `mask-hierarchical-generation` "Non-manhattan merge option" has the scenario "Merge area with a scale factor"; regression test in `tests/unit/mask/gen/unfracture_test.cpp`.
3. **Q-MASK-318 fix deviation for MASK-CF-004** (no new entry): `tests/golden/deviations.toml` lists `stdout.txt`, `stderr.txt` and `cells.txt` under Q-MASK-318, and the case replays (reported as a deviation) instead of being deferred.
4. **Q-MASK-332** (resolved 2026-11-07, confirmed, **fix**, crash class): `cif flat` refuses a style with reducer 0 like `cif write` (CIF-WRITE-003, empty file), in both modes; Magic's CIFWriteFlat divides by zero. Code as landed in round 4; `cif-format-io` "CIF output preconditions and flat output" no longer says "no reducer check" and has the scenario "Reducer 0 refused for flat output"; the regression test now runs both forms in both modes.
5. **Q-MASK-339** (new, **compat**): the CIF `@@version` / `@@techdesc` lines of a technology without a version section show the start-up technology's `0.0` / `Minimum technology file structure` with `magic-compat` ON (Magic never clears DBTechVersion and DBTechDescription), each value on its own; with it OFF `unknown` and no `@@techdesc` line, as implemented. Code as landed; `cif-format-io` "CIF output header" states both modes, with the scenario "Header for a technology without a version section".
6. **Q-MASK-233** (new, **fix**, crash class): the GDS and CIF writers' hierarchy depth limit `gds::kMaxSubtreeDepth` is 1024 levels, the mask generators' limit (lowered from 4096 in the round 4 review); a deeper hierarchy fails the write with GDS-WRITE-014 or CIF-WRITE-008 and an empty file, in both modes, where Magic overflows the stack. Code as landed; `gds-write` "Write preconditions and subtree loading" and `cif-format-io` "CIF output symbol numbering and order" state the limit and the message, each with the scenario "Hierarchy deeper than the limit". Tests: `tests/unit/gds/write/depth_test.cpp`, `tests/unit/cif/write/write_test.cpp`.
7. **Q-MASK-135** (new, **fix**): `gds warning redirect FILE` writes each whole read message, prefix and body, to the file and nothing to the console, in both modes; Magic's Tcl build writes only the prefixes to the file and the bodies to the console (Vfprintf is Tcl_printf). Code unchanged; `gds-read` "Read diagnostics" states it as the decision instead of describing both behaviours, with the scenario "Redirect file"; regression test in `tests/unit/gds/read/read_test.cpp` (both modes).

## User decisions of 2026-11-16 (round 5 review)

Taken on the round 5 review (PR #61). Round 5 shipped the changes of items 6 and 7 in both modes before approval, marked "proposed"; those markers are gone from the specs, `docs/contributing/security.md` and the design. Each entry's `Resolution:` or `Amended` line is in `open-questions/MASK.md`.

1. **Q-MASK-414** (amended, **platform**): the background DRC pauses while a GDS or CIF write runs. On the desktop the write holds the database lock exclusively for the whole command; its emit phase runs on a deep-stack worker covered by that hold while the command thread draws frames and takes Interrupt; console lines and edits wait, and the background DRC resumes when the write ends. Design D8 and D16 and `mask-hierarchical-generation` "Progress reporting and interruptibility" state it. Code as landed in round 5 (`shell::MaskJobHost`, `DrcPump::set_hold`/`resume`); tests in `tests/unit/shell/m5_mask_job_test.cpp`, including the TSan case `[req:Concurrency model]`.
2. **Q-MASK-320** (amended, **compat** unchanged): `promptsave gds` passes the chosen file, as Magic's wrapper.tcl, in both modes; the root-name rule stays for CIF. Design D16 and `ui-gui-managers` "File prompts" state it. Code as landed in round 5 (test "promptsave gds writes the chosen file", both modes).
3. **Q-MASK-136** (new, **compat**): `promptload gds` reads wrapper.tcl's root name with `magic-compat` ON; with it OFF it reads the root name when that finds the picked file and otherwise the picked path (`chip.gds.gz`, `chip.cal`, or a `chip.strm` beside a `chip.gds`). Behaviour change with OFF; `gui/prompts.cpp`, test "promptload gds of a file the root name does not find: ON as Magic, OFF the picked path" (`tests/unit/gui/prompts_test.cpp`).
4. **Q-MASK-216** (amended, **compat** unchanged): with `magic-compat` OFF the writer reads a vendor child's original structure name from its GDS_FILE (the STRNAME ending at GDS_START, or after GDS_BEGIN's BGNSTR), so a child renamed after the read (`gds unique`, `cellname rename`) still has its copied SNAMEs rewritten; no new `.mag` property. `gds/write/vendor.cpp`, test "copied SNAMEs of a renamed vendor child: its GDS_FILE name is rewritten OFF (Q-MASK-216)" (`tests/unit/gds/write/vendor_test.cpp`); `gds-write` "Verbatim copy of read-only cells" states it.
5. **Q-MASK-235** (new, **compat**): `writeall` of an undefined cell (used, never defined by a GDS or CIF read) with `magic-compat` OFF writes an empty `.mag` carrying the new timestamp, which the cell and its parents' use lines keep, with no format error; ON is unchanged (Magic reads its own empty file: format error, timestamp 0). Behaviour change: round 5 did not visit such cells with OFF. `cell/commands.cpp` `writeall_visits`, `cell/cell_io.cpp` `read_during_write`; test "writeall force writes an undefined cell empty and stamped with magic-compat OFF" (`tests/unit/cell/writeall_test.cpp`).
6. **Q-MASK-234** (new, **fix**, data loss): when an unavailable cell's `.mag` exists, its write reads the file before writing, so the file keeps its paint, in both modes; Magic writes the still empty paint section first (database/DBio.c:4771-4780). Hefesto's round 5 behaviour, now also for `magic-compat` OFF, which visits the cell since item 5. Test "writeall force reads an unavailable cell's existing file before writing it, in both modes"; `cmd-hierarchy` "Writeall command" states it.
7. **Q-MASK-416** (new, **fix**, input bounds; security.md M5-S1, M5-S7, M5-S8): in both modes the read-polygon work budget of 2^24 + 16 n^2 edge visits for n vertices (then the path stays non-Manhattan and is reported as `non-manhattan polygon.`), the 64-level sub-binning cap of the use index (Magic exits with SIGSEGV on the fuzz input, golden-capture run 43789239840), and the gzip inflate cap of 256 times the compressed size, at least 1 GiB (GDS-STREAM-006). Code and regression tests as landed in round 5.
8. **P-24** (`docs/decisions/product.md`, confirmed): the GDS read and write performance gate is callgrind instructions per workload on the x86_64 runner, at or below Magic's count and then the recorded baseline + 2 %; wall time is reported, not gated (design D20, `perf.yml` `gds-bench`).

## User decisions of 2026-11-17

Taken on the fuzz fixes (PRs #63 and #64) and on the round 6 report; each entry's `Resolution:` line is in `open-questions/MASK.md` or `open-questions/TECH.md`.

1. **Q-MASK-34** (new, **fix**, crash class; approved 2026-11-17, PR #63): a `cifinput` `scalefactor` above 1073741818 is refused (`Scalefactor must be at most 1073741818.`, MASK-INPUT-001; the style uses 1) and rescaled layout coordinates are clamped to ±1073741818, in both modes; Magic reads the scale factor with atoi and DBScaleValue wraps past INT_MAX (database/DBcellsrch.c:1457-1480). `mask/input/reader.cpp` `scalefactor_line`, `tech/scale_layout.cpp` `scale_coord`; `mask-input-styles` "Scalefactor statement" and `tech-loading-and-scaling` "scalegrid command" state it. Found by fuzz_cifinput_section; regression seed `tests/fuzz/corpus/fuzz_cifinput_section/regression-ubsan-scalefactor-overflow`.
2. **Q-MASK-35** (new, **fix**, crash class; approved 2026-11-17, PR #64): in both modes a `squares`, `squares-grid` or `slots` value above 1073741818 rejects the statement (`<name> must be at most 1073741818.`), rescaling clamps those values to the plane, the cut kernels compute in 64 bits, and a cifoutput `scalefactor` above 1073741818 is refused (`Scalefactor must be at most 1073741818.`, the style uses 1); Magic computes them in int and overflows (cif/CIFgen.c, cif/CIFtech.c). `mask-output-styles` and `mask-output-operators` state it. Found by fuzz_cifoutput_section; seed `tests/fuzz/corpus/fuzz_cifoutput_section/regression-ubsan-squares-border-overflow`.
3. **Q-TECH-33** (new, **fix**, hang; approved 2026-11-17, PR #64): in both modes one tech read spends at most 100000 lines in `repeat` passes; past it TECH-REPEAT-003 is reported and the rest of the file is read once; Magic replays without bound (utils/tech.c:607-632). `tech-file-format` "repeat directive" states it. Found by fuzz_tech_file; seed `tests/fuzz/corpus/fuzz_tech_file/regression-timeout-repeat-count`.
4. **Q-MASK-417** (new, **compat**; drafted in round 6, approved 2026-11-17): Magic's cifInteractingRegions never paints (its second walk marks the seed CIF_IGNORE before PUSHTILEONLY, which pushes only unprocessed tiles, cif/CIFgen.c:4928-4929), so `overlapping`, `nonoverlapping`, `interacting` and `noninteracting` give an empty layer. With `magic-compat` ON Hefesto gives the same empty layer; with it OFF it keeps the region filter as specified. Behaviour change with ON: rounds 1-6 filtered in both modes. `mask/ops/topology.cpp` `op_interacting`; tests in `tests/unit/mask/ops/topology_test.cpp` (both modes); `mask-output-operators` "overlapping, nonoverlapping, interacting, noninteracting" states it, with the scenario "Every form is empty with magic-compat ON". Golden MASK-OP-021 replays and is no longer an M5 exit blocker. Q-MASK-21's ON truncation is no longer observable (amended). No reference PDK cifoutput uses the four forms.

## User decisions of 2026-11-17 (round 7)

Taken on the round 7 report (PR #65); each entry's `Resolution:` line is in `open-questions/MASK.md` or `open-questions/MODEL.md`. With them no M5 capability cites a decision without a `Resolution:` line, and `m5_cases.py --exit-check` exits 0.

1. **Q-MASK-418** (new, **compat**; drafted in round 7 from MASK-RT-sky130_fd_io-f01/-f09): Magic's cifSquaresFillArea and cifSlotsFillArea clear a region by marking its start tile CIF_IGNORE and pushing it with PUSHTILEONLY, which pushes only unprocessed tiles (cif/CIFgen.c:1252-1256, :3004-3045, :3369-3373), so the region's other tiles keep CIF_PROCESSED and a later region lays its own cut grid over them. With `magic-compat` ON the squares, squares-grid and slots region pass copies those leftover marks; with it OFF each region is cleared. Code as landed in round 7 (`mask/ops/squares.cpp` `fill_area`); test in `tests/unit/mask/ops/squares_test.cpp` (both modes); `mask-output-operators` "squares" states it. The sky130_fd_io round trips need ON.
2. **Q-MODEL-37** (new, **fix**; drafted in round 7 from MASK-RT-gf180mcu_fd_io-f02): in both modes a read-plane triangle descends into at most 1024 pieces, drawn from a pool of the read that starts at 65536 and grows by 1024 per triangle painted, at most 65536 per polygon; the read-unit rescale and the flatten copies repaint with the same budget. Cost as approved: at most about 1.05M tile steps per read paint and about 1.05M per triangle over a read; database paints keep Q-MODEL-35's 512. Code as landed (`mask::ReadTriangleBudget`); `mask-input-styles` "Polygon to region conversion", `layout-paint-semantics` "Non-Manhattan painting" and security.md state it.
3. **Q-MASK-419** (new, **compat**; drafted in round 7, `m5-r7-expand`): with `magic-compat` ON `expand`/`unexpand` follow Magic's DBExpandAll and dbExpandFunc as landed in round 7. With it OFF they keep the documented `cmd-hierarchy` rules and consider every array element under the box: the round 7 OFF walk descended into an expanded array in the frame of its first element only, so the decision round changes it to descend under every element the box overlaps (`ExpandWalk::element_frames`) and to act on each instance once per command. Regression tests in `tests/unit/view/commands_test.cpp`; `cmd-hierarchy` "Expand and unexpand commands" has the scenario "Expand under a second array element with magic-compat OFF".
4. **Q-MASK-420** (new, **compat**; drafted in the round 7 review): Magic's cifRectBoundingBox (`maxrect`) clears a region with the same idiom (cif/CIFgen.c:2671-2700), and FindMaxRectangle2 matches every tile carrying the start tile's mark (utils/maxrect.c:50, :107-108), so a later non-simple internal region's largest rectangle can lie on earlier regions' tiles. With `magic-compat` ON `op_maxrect` now clears only the start tile; with it OFF it clears the whole region, as before. Behaviour change with ON (implemented in the decision round); `mask/ops/topology.cpp` `op_maxrect`, `q_mask_420_clears_start_only`; regression test "maxrect of a later region over an earlier region's tiles (Q-MASK-420)" (`tests/unit/mask/ops/topology_test.cpp`, both modes); `mask-output-operators` "maxrect" has the scenario "A later region over an earlier region's tiles". No golden case or reference PDK style changes.

## User decisions of 2026-11-19

Taken on a fuzz fix; the entry's `Resolution:` line is in `open-questions/MASK.md`.

1. **Q-MASK-36** (new, **fix**, crash class; approved 2026-11-19): in both modes a `cifinput` `grow`, `grow-grid` or `shrink` distance above 1073741818 rejects the statement (`Grow/shrink distance must be at most 1073741818.`, MASK-INPUT-001, as Q-MASK-30 on output), the input scale normalisation and a read's rescale clamp distances to ±1073741818, and the grow, shrink, Euclidean grow and grow-min kernels compute their edges in 64 bits and paint on the plane; Magic computes them in int and overflows (cif/CIFrdtech.c, cif/CIFgen.c). `mask-input-styles` "Cifinput section grammar" and "Scale normalization", and `mask-output-operators` "grow and shrink (default, square metric)" and "grow-min" state it. Found by fuzz_cifinput_section (CI run 44423840149, UBSan `1700 + 2147483647` in grow_tile_square); seed `tests/fuzz/corpus/fuzz_cifinput_section/regression-ubsan-grow-overflow`.

## Audit decision D-20

**Resolved 2026-11-13 by the approved Q-MASK-413, reversing D-20's recommendation.** D-20 recommended "always accept both forms" (`Resolution: fix`); Q-MASK-413 recommends compat instead. The standing rule decides it: X-2 tier 2 puts parse-argument quirks that change results behind `magic-compat`, and accepting the third word changes GDS output, so the "superset, no output change" argument behind D-20 does not apply.

D-20 (`docs/decisions/audit/DECISIONS.md`) is the same question as Q-MASK-413: should `cif unfracture yes` set the switch, when Magic reads the value only from the fourth word? D-20's draft was "always accept both forms (fix), output-neutral". That premise does not hold: in Magic `cif unfracture yes` leaves the switch unchanged, so setting it would change GDS polygon partitioning. The draft here is D-20's second option, **the third-word form only with `magic-compat` OFF** (compat), with a warning under ON when the ignored word is yes/no. Approving Q-MASK-413 resolved D-20; DECISIONS.md records it.

## Notable changes to the entries' original recommendations

- **Q-MASK-302**: fix → compat.
- **Q-MASK-325**: fix → compat.
- **Q-MASK-326**: fix → compat.
- **Q-MASK-327**: fix → compat.
- **Q-MASK-331**: fix → compat.
- **Q-MASK-335**: fix → compat.
- **Q-MASK-330**: replicate → compat.
- **Q-MASK-311**: fix (reject) → compat.
- **Q-MASK-318**: replicate → fix (X-2 tier 1, data loss); DD compat.
- **Q-MASK-323**: "capture Magic's order and decide" → compat (follows Q-MASK-204).
- **Q-MASK-215**: replicate → compat.
- **Q-MASK-204**: replicate → compat (no longer a judgement item).
- **Q-MASK-413**: D-20 draft: fix → compat.
- Most other changed entries said "replicate" or "fix"; under the standing rule they become compat where the quirk changes output and Magic's intent is clear (each entry is marked `(corrected 2026-11-13, was ...)`).

## Evidence corrections

36 entries had wrong line numbers or an incomplete description; each entry's `Evidence:` line now carries the corrected lines. The ones that change the substance:

- **Q-DRC-13**: area and maxwidth errors that collapse to zero width are not reported at all, not just placed differently.
- **Q-MASK-6**: `tagged` also runs on cifinput, with the same unit mismatch; IHP's cifin uses it five times, so the IHP read depends on it (same as Q-MASK-310).
- **Q-MASK-7**: lines moved to CIFgen.c:4727-4800; the code comment says triangles are never square, so dropping them is not the intent.
- **Q-MASK-10**: the prefix test exists for `style base variants`; a plain exact compare would break variant re-reads.
- **Q-MASK-13**: every line moved; bloat-all is what keeps the PDK expander at 10 and so the GDS UNITS.
- **Q-MASK-23**: the box is that of the cell being written (CIFErrorDef), including label anchors and excluding text extents.
- **Q-MASK-110**: the stale planes are painted into the next structure; the error path also skips label cleanup and unique ids.
- **Q-MASK-200**: the swapped entries are at CalmaWrite.c:234; the table also maps STRNAMEs, and IHP sets `calma-permissive-labels`.
- **Q-MASK-211**: random() is not unseeded: `random seed` calls srandom, so batch sessions are deterministic.
- **Q-MASK-212**: a failed check is not recorded, so every later abstract cell from the same file reports it again.
- **Q-MASK-219**: an existing file of the same name is truncated, which makes this data loss.
- **Q-MASK-222**: the cited lines were a debug print; the multiplications are at nine places, including the label-midpoint sum.
- **Q-MASK-226**: every cell not yet written is skipped, not only the ancestors.
- **Q-MASK-307**: the cited CIFrdcl.c range was the wrong function; the spec's ref (spec.md:362) is wrong too.
- **Q-MASK-309**: all three PDK cifinput styles use copyup, so CIF reads with them lose the cross-hierarchy checks.
- **Q-MASK-310**: a live IHP case (`tagged isolbox`, `tagged well/sub!` with S > 1).
- **Q-MASK-315**: boxes that straddle 0 also lose width (B 3 2 0 0 gives -1..1).
- **Q-MASK-320**: Magic's own GUI writes `chip.cif.cif`; its docs say read accepts `file` or `file.cif`.
- **Q-MASK-324**: @@source and @@compiled are host or build dependent as well.
- Line numbers only: Q-MASK-1, Q-MASK-2, Q-MASK-18, Q-MASK-121, Q-MASK-202, Q-MASK-207, Q-MASK-215, Q-MASK-221, Q-MASK-223, Q-MASK-232, Q-MASK-306, Q-MASK-314, Q-MASK-316, Q-MASK-322, Q-MASK-323, Q-MASK-333, Q-MASK-335.

Entries whose evidence was right but incomplete carry a `Verified 2026-11-13:` line instead. Notable additions: Q-MASK-311 and Q-MASK-310 are live sky130 and IHP cases; Q-MASK-204 gives the exact bin rebuild trigger (10 uses, non-surrounding search) and where each writer samples the order; Q-MASK-318 adds that a pre-existing user cell named `n` is also cleared, and that a forward `C n` misbinds; Q-MASK-209 corrects the string-limit collision claim (names over 32 become `XXXXX<calmanum>`, they are not truncated); Q-MASK-205 records the Linux reference image.

## Corrections after the M5 plan review

The review of the M5 plan (2026-11-13) found two claims in the drafted evidence that Magic's source contradicts. Neither changes a decision; both change the evidence, the specs and the plan.

- **Q-MASK-204, Q-MASK-323: the first write of a fresh session is not unbinned.** Before any structure is processed, both writers call `DBCellReadArea(&dummy, &rootDef->cd_bbox, …)` (calma/CalmaWrite.c:316, cif/CIFwrite.c:137). It recurses through `DBCellSrArea` (database/DBexpand.c:328) and `DBSrCellPlaneArea`, which calls `BPEnumInit(…, BPE_OVERLAP, …)` (database/DBcellsrch.c:95). `BPE_OVERLAP` shrinks the area by 1 before testing that it surrounds `bp_bbox` (bplane/bpEnum.c:104-106), so a search over a cell's own bounding box is non-surrounding whenever a use touches its edge, and `bpBinsUpdate` rebuilds at 10 or more unbinned uses (bplane/bpBins.c:651). The root, and any descendant whose transformed area does not surround its uses, is therefore binned before `DBCellEnum` takes the SREFs (:1486) or the CIF numbers (:333). `BPE_EQUAL` (`DBCellFindDup`, database/DBcell.c:107) and `DBCellEnum`'s whole-plane search never rebuild. The array early-out of `dbReadAreaFunc` (database/DBexpand.c:336-337) decides which array elements are searched. Corrected: `gds-write` "Structure ordering" (searches 1-3, the definition of a non-surrounding search, a new scenario), `gds-write` "Write preconditions and subtree loading" item 2, `cif-format-io` "CIF output symbol numbering and order", the Q-MASK-204 note above, the Q-MASK-323 row, and the `Verified` lines of both entries in open-questions/MASK.md.
- **Library round trip: a read/write fixed point does not exist.** A GDS read pushes each SREF at the head of the unbinned list, and the next write walks it from the head, so SREF order reverses on every read/write cycle for a cell with 2 to 9 uses under ON, and always under OFF (whose canonical order is the reverse of SREF order). Regenerating masks from the read-back layers (cifinput, then cifoutput) is not guaranteed idempotent either (cuts, merges, labels). The Hefesto-only fixed-point check of the round-trip definition (m5-mask-gds-cif design D19) is replaced by a non-gating, order-insensitive decoded-geometry report.

## Spec changes after approval

Applied to `openspec/specs/*/spec.md` after the 2026-11-13 approval ("Align the M5 specs with the approved decisions"). Each spec got the text below, and each entry its `Resolution:` line.

### drc-cif-rules

- **Q-DRC-27 (2026-11-14)**: drc-cif-rules "Mask-layer check procedure": the corner radius is the corner distance modulo 4096 with magic-compat ON and the full distance with it OFF, and the scenario "Corner radius of 4096 mask units".
- **Q-DRC-13**: drc-cif-rules (spec.md:74): state that collapsed area and maxwidth errors are dropped with magic-compat ON. Add the OFF outward-rounding mapping and the diagnostic for dropped errors. Cite DRCcif.c:1364-1367, 1468-1471, 1497-1500 and 1554-1557.

### mask-output-operators

- **Q-MASK-1**: mask-output-operators grow-grid requirement (spec.md:169): add the magic-compat OFF formula (floor for lower edges, ceil for upper edges) and keep the current formula as the ON behaviour. Fix the evidence line to CIFgen.c:526-533.
- **Q-MASK-2**: mask-output-operators close (spec.md:498): state the ON (linear) and OFF (quadratic, exact) normalisation. mask-output-styles unit-normalisation pseudocode: note that close values take part in the GCD as lengths in both modes. Fix the evidence lines to CIFtech.c:2500-2502, 2648-2649 and 1912-1915.
- **Q-MASK-3**: mask-output-operators bridge pseudocode (spec.md:524) and bridge-lim (spec.md:637): mark `LB` as the ON behaviour and specify the OFF behaviour (bottom neighbour under the tile's right end, as BRight in pass 2).
- **Q-MASK-5**: mask-output-operators bridge-lim (spec.md:612): add the OFF unit conversion for limitFree, limitOverlap and eraseLimits, and the loader warning.
- **Q-MASK-6**: mask-output-operators tagged (spec.md:796): add the OFF conversion. mask-input-styles tagged: state the same Magic mismatch for input (internal-unit labels on read-unit planes) and the OFF conversion.
- **Q-MASK-7**: mask-output-operators not-square (spec.md:743): describe ON as now, and add OFF (copy triangles; side-correct neighbour types).
- **Q-MASK-15**: mask-output-operators grow-min (spec.md:223 area): spell out the exact h expression, its evaluation order and the 32-bit product, and that it is replicated in both modes.
- **Q-MASK-21**: mask-output-operators interacting (spec.md:762): add the OFF outward rounding.
- **Q-MASK-22**: mask-output-operators net (spec.md:780): add the lint warnings, and state that CIF and temp layers in the list contribute their whole plane, not only the net.
- **Q-MASK-23**: mask-output-operators bbox (spec.md:812): name the bbox source (the cell being generated, CIFErrorDef), and state that it includes label anchor rects and excludes text extents, plus the `top` parent rule. Check that layout-geometry-model's bbox definition includes label anchors.
- **Q-MASK-27**: mask-output-operators squares (spec.md:416 area): add the OFF sign-aware grid-limit adjustment.
- **Q-MASK-228**: mask-output-operators:637: keep the ON description, and add that with magic-compat OFF passes 1 and 2 enumerate a snapshot of the pass-0 plane.
- **Q-MASK-229**: mask-output-operators:612 and the scenario at 704: mark the full-tile, unscaled erase as magic-compat ON, and add the OFF rule (erase only the clipped part, in mask units).
- **Q-MASK-230**: mask-output-operators:352: qualify 'Trigger tiles ... are not reset (Q-MASK-230)' as magic-compat ON, scoped to the current generation pass, and add that with OFF every searched plane is reset.
- **Q-MASK-231**: mask-output-operators:352: mark the order-dependent seeding sentence as magic-compat ON, and add the OFF rule (every overlapping region is seeded).
- **Q-MASK-232**: mask-output-operators:352: mark 'truncating division (Q-MASK-232)' as magic-compat ON, and add the outward rounding for OFF.
- **Q-MASK-417** (2026-11-17): mask-output-operators "overlapping, nonoverlapping, interacting, noninteracting": the filter is the magic-compat OFF behaviour; with ON all four forms give an empty layer (new scenario "Every form is empty with magic-compat ON"); the touching and negative-coordinate scenarios now state OFF.
- **Q-MASK-418** (2026-11-17, round 7): mask-output-operators "squares": the region clearing is resolved as compat (ON: only the start tile, as Magic; OFF: the whole region), scenario "A later region's cuts over an earlier region".
- **Q-MASK-420** (2026-11-17, round 7): mask-output-operators "maxrect": ON clears only a region's start tile, so a later non-simple internal region counts the earlier regions' other tiles; OFF clears the whole region; new scenario "A later region over an earlier region's tiles".

### mask-output-styles

- **Q-MASK-8**: mask-output-styles gridlimit (spec.md:194): add the expander ≠ 10 warning. No behaviour change.
- **Q-MASK-10**: mask-output-styles (spec.md:72): replace the prefix rule with exact-name and base+variant matching, plus the warning.
- **Q-MASK-13**: mask-output-styles (spec.md:454): state that this is replicated in both modes, and cite the corrected lines.
- **Q-MASK-18**: mask-output-styles normalisation pseudocode (spec.md:447): add that OFF recomputes the radius on the g<=1 path.
- **Q-MASK-8 (amended 2026-11-14)**: mask-output-styles gridlimit: the warning is limited to styles with bloat-all and checked after every rescale; scenarios "gridlimit stored verbatim" (now quiet), "gridlimit in a bloat-all style with expander 1" and "PDK density and metfill styles stay quiet".
- **Q-MASK-29 (2026-11-14)**: mask-output-styles "Unit normalisation": the truncating division, the OFF warning, and the scenario "Scale factor truncated by the reduction".
- **Q-MASK-30 (2026-11-14)**: mask-output-styles "Operator statement arguments": the kPlaneMax rejection is marked as a fixed deviation (resolution: fix).
- **Q-MASK-401**: mask-output-styles:341 says `see-no-vendor` 'affects vendor (read-only) cell handling in hierarchical generation'. Change it to: accepted and stored, with no effect on generation (Q-MASK-401). mask-hierarchical-generation:312/671 already describe the copy correctly.

### gds-read

- **Q-MASK-135 (2026-11-14)**: "Read diagnostics": the `redirect` bullet states the decision (whole messages to the file, nothing on the console, both modes) and Magic's split as the deviation; scenario "Redirect file".
- **Round 3 review (2026-11-14, no new entry)**: "Odd width rounds outward" gives the ON result (y∈[-2,2]) and the OFF result (y∈[-3,3]); "Text-kind pin shape" gives port index 0 with magic-compat ON; "Read-only vendor views" and "End-of-read cleanup" say that read-only cells are queued for DRC at the end of the read; "Read diagnostics" says what Magic's redirect file holds and what Hefesto writes.
- **Q-MASK-110**: gds-read 'structure end' step 6 (spec.md:188): state that with magic-compat ON the uncleared planes are painted into the next processed structure, and that with magic-compat OFF the planes are cleared and the structure's geometry is discarded.
- **Q-MASK-111**: gds-read spec.md:238: replace 'rewound during this session' with 'rewound during this session (magic-compat ON) or during this read (magic-compat OFF)'.
- **Q-MASK-113**: gds-read spec.md:378: split by mode. Type 1 is treated as type 0 with magic-compat ON and as type 2 (with a warning) with magic-compat OFF.
- **Q-MASK-114**: gds-read spec.md:382 item 5: mark the per-axis rule and the 'negative ignored' rule as magic-compat ON, and add the OFF rule. oasis-read spec.md:264: change 'negative extensions are ignored' to 'follow gds-read (mode-dependent)'.
- **Q-MASK-115**: gds-read spec.md:383 item 6: limit 'W <= 0 dropped' to magic-compat ON, and add the OFF rule for negative widths (|W|, not magnified, warning).
- **Q-MASK-116**: gds-read spec.md:421: mark the 'head never removed' rule as magic-compat ON, and add that with OFF consecutive duplicates are removed for 0 <= i <= n-2.
- **Q-MASK-118**: gds-read spec.md:462 and the definition of H: mark H = 1.5708 and 'savetheta = 0 for the first segment' as magic-compat ON, and add the OFF values (pi/2; savetheta = theta of segment 1).
- **Q-MASK-119**: gds-read spec.md:487 'Path centerline properties': mark 'values stay in input units' as magic-compat ON, and add that with OFF the values are in internal units.
- **Q-MASK-120**: gds-read spec.md:521 item 2: mark the skip rule as magic-compat ON, and add the OFF rule (WIDTH honored wherever it appears between PRESENTATION or TEXTTYPE and STRANS).
- **Q-MASK-121**: gds-read spec.md:523 item 4, and the pin-rectangle conversion rule: 'truncating toward zero' with magic-compat ON, floor division with OFF.
- **Q-MASK-122**: gds-read spec.md:526: add the MAG formula's +0.5 rounding and the WIDTH formula (CIFScaleCoord, no 8/10) next to the DRC default formula, if they are not already stated.
- **Q-MASK-123**: gds-read spec.md:582 item 3: mark 'even when the kind is text' as magic-compat ON, and add the OFF rule (port data only for placeholders created on port-kind layers).
- **Q-MASK-124**: gds-read spec.md:661 item 2: mark the truncated ysep as magic-compat ON, and add the OFF rounding, symmetric with cols.
- **Q-MASK-125**: gds-read spec.md:688: mark 'ends property processing' as magic-compat ON, and add that with OFF unknown pairs are skipped and parsing continues.
- **Q-MASK-126**: gds-read spec.md:749: replace 'L_BGNSTR + 4 + len'' with 'to the start of the BGNSTR record (using the actual STRNAME record length)', and note that this equals Magic's arithmetic for conforming files.
- **Q-MASK-128**: gds-read spec.md:877: add the rule 'if the path is absolute and starts with $HOME followed by "/", the prefix is replaced by ~', applied to the GDS path after the PDK-variable check. Make the gds-write library-name comparison use the same substitution.
- **Q-MASK-129**: gds-read spec.md:877: 'the path of the file as opened' with magic-compat ON; with OFF, the absolute canonical path, then substituted.
- **Q-MASK-130**: gds-read spec.md:1017: mark 'Setting no SHALL also set the warning level to limit' as magic-compat ON, and state that it has no effect on the warning level with OFF.
- **Q-MASK-132**: gds-read spec.md:1100: add the time-zone override setting and require golden tests to run with a pinned zone. State that the PDK variables come from Tcl globals, seeded from settings on iPadOS (X-4).
- **Q-MASK-134**: gds-read spec.md:204: mark 'year taken as years since 1900', and the 32-bit truncation, as magic-compat ON, and add the OFF rule (year >= 1900 is a full year, no overflow).

### gds-write

- **Q-MASK-233 (2026-11-14)**: "Write preconditions and subtree loading" step 2: the 1024-level limit, GDS-WRITE-014 and its message, the empty file, the structure-traversal backstop; scenario "Hierarchy deeper than the limit".
- **Q-MASK-200**: gds-write/spec.md:214 (String records, item 6): keep the swap as the magic-compat ON rule. Add that with magic-compat OFF every printable character maps to itself. The name-legality rule (spec:356) uses the same table in both modes.
- **Q-MASK-201**: gds-write/spec.md:277: replace the conditional paragraph with a normative one. UNITS are derived from the current style's angstrom flag on every write, and the Magic session-sticky behaviour is listed as a fixed deviation (X-2 tier 1). oasis-write/spec.md:119 already states this and stays.
- **Q-MASK-202**: gds-write/spec.md:246: keep 'modification date is always the current time' as the magic-compat ON rule. Add that with OFF it is t = 0, and that BGNLIB, the BGNSTR of the full-dump path and the BGNSTR of vendor cells all follow the same rule.
- **Q-MASK-204**: gds-write/spec.md:331 (Structure ordering): replace 'The general order depends on the index's binning state' with a normative description of the bplane order (inBox LIFO, rebuild at 10 or more elements on a non-surrounding search, bin walk) and the DBReComputeBbox re-placement for ON, with the points where each writer enumerates, and the canonical order for OFF. oasis-write/spec.md:460 cross-reference is unchanged.
- **Q-MASK-205**: gds-write/spec.md:606: replace 'The order of equal port indices is unspecified' with 'labels with equal port index are written in reverse label-list order (stable sort of the reversed list)'.
- **Q-MASK-206**: gds-write/spec.md:606: keep the current text as the ON rule. Add the OFF fallback (rectangle on the port-text layer) and the warning in both modes.
- **Q-MASK-207**: gds-write/spec.md:206 (String records, item 2): mark the current rule as magic-compat ON and add the OFF rule (keep the last 32 characters of the unpadded string).
- **Q-MASK-209**: gds-write/spec.md:356 (item 2): replace 'No uniqueness check is made after mapping' with the uniquification rule (`XXXXX<calmanum>`, itself checked) and its warning. Align the wording in oasis-write/spec.md:156, which currently says gds-write does not check.
- **Q-MASK-210**: gds-write/spec.md:24 (item 3): keep the current rule as magic-compat ON; add the OFF rule (test only the basename).
- **Q-MASK-211**: gds-write/spec.md:769 (item 2): replace 'drawn from the C library random() sequence' with the following: ON: the glibc TYPE_3 random() algorithm with seed 1, shared with the `random` command and reseeded by `random seed`. OFF: a hash of the resolved file name. oasis-write/spec.md:460 is updated to match.
- **Q-MASK-212**: gds-write/spec.md:768 (item 1): drop 'when the `gds readonly` setting is currently yes'. Units are always checked, the dump is aborted once per library per write with an error, and Magic's readonly-only check is listed as a fixed deviation.
- **Q-MASK-214**: gds-write/spec.md:775 (item 4) and item 5 / Structure ordering (spec:329): state the ON naming (current text) and the OFF rule (appended structures take the recorded forward-reference name). Add the dangling-reference warning.
- **Q-MASK-215**: gds-write/spec.md:245: keep 'for every structure produced by a full dump it is the timestamp of the vendor cell that triggered the dump' as the magic-compat ON rule. Add that with OFF the creation date is copied from the source structure's BGNSTR unless `datestamp` is set.
- **Q-MASK-216**: gds-write:737: keep 'not rewritten' for compat ON, add a warning, and add OFF-mode rewriting. oasis-write:487 rule 2 ('matching gds-write') must follow the same split.
- **Q-MASK-219**: gds-write:299 step 1: replace 'the already-created output file is left empty' with 'the output file is not created or modified'. The style check must come before the file is opened.
- **Q-MASK-221**: gds-write:615: keep the ON sentence, and add that with magic-compat OFF MAG is divided by the `magscale` setting.
- **Q-MASK-222**: gds-write:385: replace 'computed in 32-bit signed integer arithmetic' with 'computed exactly (64-bit); a value outside the signed 32-bit range fails the write with an error'.
- **Q-MASK-225**: gds-write:383: keep the ON text and add that with OFF the write is refused before the file is opened and the command fails.
- **Q-MASK-226**: gds-write:810: correct 'the cell and all of its ancestors are not written' to 'every cell not yet written is skipped, except undefined-reference cells written at the end', and add the OFF pre-validation (no file created or modified).

### mask-input-styles

- **Q-MASK-31 (2026-11-14)**: "Scale normalization" step 2: g = min(gcd(M, distances), gcd(S, M)), the truncating division, the OFF warning, and the scenario "Scale factor truncated by the reduction".
- **Q-MASK-32 (2026-11-14)**: "Input style declaration and default style": a statement before the first `style` line fails the tech load with magic-compat ON and is ignored with a warning with it OFF; scenario "Statement before the first style".
- **Q-MASK-300**: mask-input-styles "scalefactor" step 3 (spec.md:160): keep SET for magic-compat ON; add "with magic-compat OFF, M is multiplied by 10/100" and the warning for decimal+unit.
- **Q-MASK-302**: mask-input-styles spec.md:100: describe prefix match as the magic-compat ON behaviour, exact match with OFF, and the tech-load warning in both modes.
- **Q-MASK-303**: mask-input-styles spec.md:138: replace "even when one of the matches is exact (see Q-MASK-303)" with "an exact match is selected; ambiguity is reported only among prefix matches when no exact match exists".
- **Q-MASK-306**: mask-input-styles spec.md:303: make the output-style dependence the magic-compat ON behaviour and add "with magic-compat OFF the square algorithm is always used". Update the Magic ref to CIFgen.c:5078-5079.
- **Q-MASK-307**: mask-input-styles "Input operator boundary" (spec.md:358) and the mask-hints requirement: make the layer-rule OR the magic-compat ON behaviour, add OFF = no-op plus the tech-load warning, state that copyup templayers ignore these operators, and fix the Magic ref to CIFrdcl.c:690-703.
- **Q-MASK-309**: mask-input-styles spec.md:343: replace "The CIF reader SHALL NOT perform the copy into parents" with the ON/OFF split, including the forward-call warning. cif-format-io call requirement: add the OFF copy.
- **Q-MASK-310**: mask-input-styles spec.md:392: make the unscaled search the magic-compat ON behaviour, add "with OFF the label rectangle is scaled by S", and note the IHP dependency. Update the refs to CIFgen.c:5542-5564 and 4058-4105.
- **Q-MASK-311**: mask-input-styles spec.md:478: make "the recorded type is the templayer's CIF-layer index" the magic-compat ON behaviour, add the OFF behaviour (statement ignored with a warning), and add the invalid-index guard in both modes.
- **Q-MASK-326**: mask-input-styles 'GDS layer and datatype mapping': make the '255 or more list entries' clause compat-ON only. OFF has no entry-count limit.
- **Q-MASK-330**: mask-input-styles 'Input operator not-square' and mask-output-operators 'not-square': make 'split tiles are dropped' compat-ON. OFF keeps split tiles unchanged.
- **Q-MASK-334**: mask-input-styles grow-grid (spec.md:317): add the OFF outward-rounding formula, and state that it is the shared function with mask-output-operators.
- **Q-MODEL-37** (2026-11-17, round 7): mask-input-styles "Polygon to region conversion" and layout-paint-semantics "Non-Manhattan painting": the read-plane triangle budget (1024 pieces per paint, pool 65536 + 1024 per triangle, at most 65536 per polygon) is resolved as fix in both modes.

### cif-format-io

- **Round 4 review (2026-11-14)**: Q-MASK-338 "CIF output labels" (proposed → resolution: compat); Q-MASK-339 "CIF output header" (the ON start-up technology fallback and the OFF `unknown`; the scenario "Header for a technology without description" now gives both modes, new scenario "Header for a technology without a version section"); Q-MASK-332 "CIF output preconditions and flat output" (reducer 0 refused for flat output too, both modes; scenario "Reducer 0 refused for flat output"); Q-MASK-233 "CIF output symbol numbering and order" (the 1024-level limit and CIF-WRITE-008; scenario "Hierarchy deeper than the limit").
- **Q-MASK-314**: cif-format-io spec.md:232: replace "(without changing the symbol scale, see Q-MASK-314)" with "and the symbol scale numerator is multiplied by 2". Add a golden deviation entry.
- **Q-MASK-315**: cif-format-io spec.md:160: make truncation the magic-compat ON behaviour, state the width-loss case for boxes straddling 0, and add the OFF subdivision.
- **Q-MASK-317**: cif-format-io spec.md:102: make the edit-cell rename the magic-compat ON behaviour and add "with OFF a top-level 9 is ignored with a warning".
- **Q-MASK-318**: cif-format-io spec.md:102: replace "a later DS n ... maps again to a cell found by the name n" and the implied overwrite of renamed cells with "within one read, symbol n (in C and DS) always maps to a cell created by that read; a cell defined earlier in the read is preserved (renamed n_k if it still has the default name); a cell from before the read keeps its name and the new cell is n_k; no existing cell is reused or cleared". Add the DD rule: ON forgets one symbol, OFF every symbol >= n (CIF 2.0).
- **Q-MASK-320**: cif-format-io 'cif read, write and flat options': replace 'Magic always appends .cif (see Q-MASK-320)' with the compat rule (ON always append; OFF append only if missing). Also state that picker-driven read/write passes the root name in both modes.
- **Q-MASK-321**: cif-format-io 'CIF output preconditions and flat output' and mask-hierarchical-generation 'Flat CIF output': describe the ON form (`__CIF2__`, no labels) as compat-ON and add the OFF form (root name, flattened labels as with `flatten`).
- **Q-MASK-322**: cif-format-io 'CIF output labels': replace 'Label text is written verbatim (see Q-MASK-322)' with the compat rule and the OFF substitution set (space, tab, newline, ';' → '_') plus the warning text.
- **Q-MASK-323**: cif-format-io 'CIF output symbol numbering and order': replace 'must be made deterministic (see Q-MASK-323)' with a reference to gds-write's 'use enumeration order' definition in the current mode, used for both numbering and `C` call order, and the ON sampling points (numbering before CIFGenSubcells, calls after).
- **Q-MASK-324**: cif-format-io preamble requirement: state @@tool = 'Hefesto <version>' and @@compiled = Hefesto build time, give the iPadOS source of USER/HOST, and list the six lines masked in golden comparisons.
- **Q-MASK-325**: cif-format-io 'cif see, paint, coverage and statistics options' and tapeout-fill-and-density (density formula, line ~184): replace 'triangles counted as full rectangles (see Q-MASK-325)' with the compat rule (ON full rectangle, OFF half area, exact 64-bit).
- **Q-MASK-327**: cif-format-io 'Label user extensions': spell out the ON search (first CIF-layer index < number of layer/templayer rules whose label type equals the current default type) and the OFF rule (the current `L` layer's kind), for 94 and for 95 without a layer.
- **Q-MASK-331**: cif-format-io 'Read diagnostics': make '(redirection applies only to GDS input)' compat-ON, and add the OFF rule that CIF read messages go to the redirect file.
- **Q-MASK-333**: cif-format-io 'Wire command': drop '(see Q-MASK-333)' and state that square half-width end extensions apply in both modes, noting the difference from the CIF standard's round ends.
- **Q-MASK-335**: cif-format-io 'Calls and transformations': mark 'the call is still made with the transform parsed so far, unscaled' as compat-ON, and add the OFF behaviour (skip the call, clear the pending id).

### mask-hierarchical-generation

- **Q-MASK-415 (2026-11-14)**: "Non-manhattan merge option": the ON internal-unit merge area and the OFF whole layer; scenario "Merge area with a scale factor".
- **Q-MASK-33 (2026-11-14)**: "Array correction replication": the ON reuse of the core windows for later layers and the OFF named windows.
- **Q-MASK-407 (amended 2026-11-14)**: "Array interaction geometry parameters": a zero pitch along a repeated axis skips the use's array correction in both modes; scenario "Zero pitch along a repeated axis".
- **Q-MASK-400**: mask-hierarchical-generation:264 pseudocode: state the ON/OFF split (OFF: skip include when no other use found). drc-engine:137-160 'Interaction area' (Compatibility: exact) currently computes O as the bbox of other uses with no (0,0,0,0) seed, i.e. it silently has the OFF behaviour; it must add the ON seed and cite Q-MASK-400.
- **Q-MASK-402**: mask-hierarchical-generation:386 and limitation item 3 (687): add the OFF behaviour, and note that bbox/boundary never stop a hierarchical layer because the removal pass excludes them.
- **Q-MASK-403**: mask-hierarchical-generation:149 (removal pass): add the OFF rule (transitive removal of dependents).
- **Q-MASK-404**: mask-hierarchical-generation:113 (radius) and limitation item 4 (688): add the OFF counting rule and the note that some reaches have no bound.
- **Q-MASK-405**: mask-hierarchical-generation:155 and limitation item 2 (686): add the OFF force set.
- **Q-MASK-406**: mask-hierarchical-generation:483: add the OFF filter.
- **Q-MASK-409**: mask-hierarchical-generation:557: replace 'Magic also prints ... informative' with 'Hefesto does not print these lines', and add the OFF geometry rules.
- **Q-MASK-410**: mask-hierarchical-generation:580: add 'with magic-compat OFF the CIF writer honours CIFhier like the GDS writer'.
- **Q-MASK-411**: mask-hierarchical-generation:637 and cif-format-io (flat write): add the OFF behaviour (labels and hints copied, symbol named after the root cell).
- **Q-MASK-413**: mask-hierarchical-generation:653 and cif-format-io:505: add the OFF third-word form and the ON warning. Update D-20 in docs/decisions/audit/DECISIONS.md to the compat option.
- **Q-MASK-412**: mask-output-operators "net": state that the net is searched in the cell being generated in both modes, with Magic's crash and stale-cell search as the fixed deviation.
- **Q-MASK-414**: mask-hierarchical-generation:727 [platform]: state progress callback, cancellation without partial output, and snapshot isolation.

### cmd-hierarchy

- **Q-MASK-419** (2026-11-17, round 7): "Expand and unexpand commands": the magic-compat ON rules are resolved as compat; with OFF an expanded array is searched under every element the box overlaps and each instance is acted on once per command; new scenario "Expand under a second array element with magic-compat OFF".

No spec change beyond the `Resolution:` reference (and evidence line numbers): Q-MASK-11, Q-MASK-20, Q-MASK-26, Q-MASK-203, Q-MASK-217, Q-MASK-223, Q-MASK-301, Q-MASK-316.

Outside the specs: D-20 in `docs/decisions/audit/DECISIONS.md` (Q-MASK-413), and golden deviation entries in `tests/golden/deviations.toml` for Q-MASK-314, any Q-MASK-10 listing case, MASK-HG-020 (`decisions = ["Q-MASK-412"]`, `outputs = ["b.gds"]`, once the case replays), and MASK-CF-004 (`decisions = ["Q-MASK-318"]`, `outputs = ["stdout.txt", "stderr.txt", "cells.txt"]`, approved 2026-11-14).
