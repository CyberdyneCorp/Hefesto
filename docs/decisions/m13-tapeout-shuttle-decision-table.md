# M13 decision table: shuttle export packages

The change `openspec/changes/m13-tapeout-shuttle` (capability `tapeout-shuttle-packages`) cites one open question that was open before the plan (Q-TAPEOUT-15) and fourteen that the plan raised (Q-TAPEOUT-18 to -31). This table lists each decision, the option approved, where it is implemented and the requirement it settles.

| Group | Count |
|---|---|
| Entries cited by the spec before the plan (Q-TAPEOUT-15) | 1 |
| New entries raised by the plan (Q-TAPEOUT-18 to -31) | 14 |
| Entries raised by round 1 (Q-TAPEOUT-100 to -103) | 4 |
| Entries raised by the round-1 review fix (Q-TAPEOUT-104 to -108) | 5 |
| Entries raised by round 2 (Q-TAPEOUT-156 to -164) | 9 |
| Entries raised by the round-2 review fix (Q-TAPEOUT-245, -246) | 2 |
| Entries raised by round 3 (Q-TAPEOUT-330 to -339) | 10 |
| Entries raised by round 3 integration (Q-TAPEOUT-340) | 1 |
| Personal items (not decided here) | 2 |

**Status: approved 2026-12-02; the round-2 rows (Q-TAPEOUT-156 to -164) approved 2026-12-06.** Every row was approved on 2026-12-02 with its recommended option, under the user's standing rule of 2026-12-02 ("follow the recommendation"); Q-TAPEOUT-24 under the standing rule for crafted-input resource limits in both modes, with the recommended values. Each entry carries `Status: approved 2026-12-02 (...)` and a `- Resolution:` line in `docs/decisions/open-questions/TAPEOUT.md`. `python3 scripts/check_milestone_readiness.py --milestone M13` reports no `tapeout-shuttle-packages` entry (checked 2026-12-02, round 1).

## Method and sources

The program facts were read on 2026-12-02 from the pinned sources of the spec's Purpose (proposal "Sources"): tt-support-tools @ `9d13ff3e`, ttsky-verilog-template @ `a42e6662`, cf-precheck @ `fd84d3a6`, ChipFoundry caravel_user_project @ `b510613c`, gf180mcu-precheck @ `9b4e7dab`, Open-Silicon-MPW @ `18b9e30f` and the wafer.space program page. Round 1 re-read the files the golden cases use (`tools/golden/pins.toml` `[program_tools.*]`, full commits and licences); Q-TAPEOUT-100 and -101 come from that reading. Nothing of a program is linked, shipped or run by Hefesto (design D2); the program tools run only in the CI capture image.

Rounds and workstreams are those of design D1 and D3: R1 = SCAFFOLD, PROFILE, META, GOLDEN, FUZZ, DESIGN; R2 = PACKAGE, META (IHP), CMD, FUZZ; R3 = SHELL, adapters, PERF, `shuttle-drift`; R4 = INTEGRATION.

## Decisions

| Row | Topic | Approved option | Status | Resolution | Implemented by | Spec requirement |
|---|---|---|---|---|---|---|
| Q-TAPEOUT-15 | Unconfirmed program requirements | verification record per profile; facts read 2026-12-02 verified, the rest unverified; export allowed, unverified facts listed, never blocking | approved 2026-12-02 | Every built-in profile carries a `verification` record (source URL, commit, date read, unverified facts); the readiness summary lists each unverified fact with its source; an unverified fact alone does not make a package not ready; profiles re-verified before each run. | R1 PROFILE (records, task 3.5); R2 PACKAGE (summary, task 8.4); R4 INTEGRATION (re-verification, task 13.1) | Program sources and verification; Submission readiness summary |
| Q-TAPEOUT-18 | IHP open MPW submission form | (a) `ihp-openmpw` rewritten for Open-Silicon-MPW | approved 2026-12-02 | `IHP__<abbrev><NNNN>` repositories, `doc/info.json`, `release/<version>/{gds,netlist,doc}`, fill, seal ring and LVS required, KLayout SG13G2 minimal DRC, submission by issue; die-area limit unverified. | R1 PROFILE (profile data, task 3.5); R2 META-IHP (task 8.1) | Built-in program profiles; Reproduced program prechecks; Submission readiness summary; IHP Open-Silicon-MPW metadata |
| Q-TAPEOUT-19 | ChipFoundry Caravel profile | (a) `chipfoundry-caravel`, sky130A only, cf-precheck names and order | approved 2026-12-02 | cf-precheck's 17 checks in order; `magic_drc` non-gating; `gpio_defines`, `pdn`, `openram_sram_check` external; alias `caravel-user-project`; no gf180mcu or OpenFrame profile. | R1 PROFILE (profile data, alias, tasks 3.4, 3.5); R2 PACKAGE (check mapping, task 8.3) | Built-in program profiles; Reproduced program prechecks |
| Q-TAPEOUT-20 | wafer.space seal ring and fill | (a) seal ring and fill required in the layout | approved 2026-12-02 | `requires.seal_ring` and `requires.fill` true; Run 3 slots and deadlines are profile data and `notes`. | R1 PROFILE (task 3.5); R2 PACKAGE (assembly, task 7.1) | Built-in program profiles; Final layout assembly |
| Q-TAPEOUT-21 | Tiny Tapeout data pin | (a) data pinned at tt-support-tools `9d13ff3e`; weekly informative `shuttle-drift` job | approved 2026-12-02 | Profile data stays at the pin; the drift job reports tile tables, template names, check lists and `yaml_version` changes; a maintainer re-pins with a new profile version. | R1 PROFILE (data at the pin, task 3.5); R3 INTEGRATION (`shuttle-drift`, task 11.3) | Built-in program profiles; Program sources and verification |
| Q-TAPEOUT-22 | Profile delivery | (a) `ProfileSource` with project, catalog and built-in sources; highest version wins | approved 2026-12-02 | Project files `<project>/shuttle/profiles/*.json`, the catalog adapter once the catalog has a `programs` index, the built-in profiles; the highest version of an id wins and its source is shown. | R1 PROFILE (built-in and project sources, task 3.4); R3 PROFILE (catalog adapter, task 11.2) | Program profile format; Built-in program profiles |
| Q-TAPEOUT-23 | `info.yaml` reading and writing | (a) native bounded YAML subset, round-trip | approved 2026-12-02 | Block mappings and sequences, plain and quoted scalars, comments, one document; edits keep key order, comments and unknown keys; anchors, aliases, tags, other flow collections and multiple documents rejected. | R1 META (tasks 4.1, 4.2) | Tiny Tapeout metadata; Package input limits |
| Q-TAPEOUT-24 | Input limits, both modes | (a) the limits of "Package input limits" | approved 2026-12-02 (standing rule for crafted-input limits) | Profile 1 MiB, depth 32, 4 096 items, 4 096-byte strings; `info.yaml` 256 KiB, 4 096 lines of 4 096 bytes, depth 16; `doc/info.json` 256 KiB, depth 32; manifest 1 MiB, 16 384 lines; package paths and 256 entries; `.zip` 65 535 entries, < 4 GiB; no write through a symbolic link. | R1 PROFILE (profile limits, task 3.1; path rules in the validator, task 3.2); R1 META (`info.yaml` limits, task 4.1); R2 PACKAGE (paths, target, manifest, `.zip`, tasks 6.1-6.3); R2 META-IHP (`doc/info.json`, task 8.1); R1/R2 FUZZ (task 9.3) | Package input limits |
| Q-TAPEOUT-25 | Sign-off before the checklist lands | (a) `SignoffPort`, stub never ready, scripted test port | approved 2026-12-02 | The stub reports every item `not-run` and the package not ready ("sign-off checklist not available in this build"); the real adapter once `m13-tapeout-signoff` is on main. | R1 SCAFFOLD (port header and stub, task 2.3); R3 INTEGRATION (adapter, task 11.1) | Submission readiness summary; Reproduced program prechecks |
| Q-TAPEOUT-26 | Seal ring and fill before their changes land | (a) `SealRingPort` and `FillPort` stubs; existing cells accepted; `-draft` | approved 2026-12-02 | Stubs report unavailable; a seal ring or fill cell already in the layout is accepted through the profile's `seal_ring_cell` and `fill_cell` patterns; otherwise export stops, or with `-draft` writes a package that is never ready. | R1 SCAFFOLD (ports and stubs, task 2.3; the `seal_ring_cell` and `fill_cell` fields in the profile model header); R1 PROFILE (reader); R2 PACKAGE (assembly, task 7.1); R3 INTEGRATION (adapters) | Final layout assembly; Shuttle export command |
| Q-TAPEOUT-27 | Owner of the profile model | (a) this change owns `ProgramProfile` and its reader | approved 2026-12-02 | `hefesto/tapeout/shuttle/profile/profile.hpp` is published in round 1 as a read-only contract; the checklist reads it; any interim type of the checklist is mapped and retired at the M13 exit. | R1 SCAFFOLD (profile model header, task 2.2); R1 PROFILE (reader, task 3.1) | Program profile format |
| Q-TAPEOUT-28 | `.zip` format | (a) deterministic deflate ZIP writer on zlib | approved 2026-12-02 | Entries sorted by path, every time 1980-01-01 00:00, no extra fields, mode 0644, no ZIP64, `MANIFEST.sha256` included. | R2 PACKAGE (task 6.3) | Package layout templates; Package input limits |
| Q-TAPEOUT-29 | Black-box Verilog | (a) template port order, buses collapsed, `inout` with a warning | approved 2026-12-02 | Ports in the program template's order (else signal ports by name, then power pins); `name[i]` bits collapsed to `name[msb:lsb]`; a port without `class` written `inout` with a warning; a bus with missing bits stops the export. | R2 PACKAGE (task 7.4) | Generated companion views |
| Q-TAPEOUT-30 | Target folder rules | (a) empty folder, template clone or previous export; atomic files, manifest last; nothing deleted | approved 2026-12-02 | Any other non-empty folder refused; files of an earlier manifest no longer listed are reported and kept. | R2 PACKAGE (task 6.2) | Package layout templates; Package input limits |
| Q-TAPEOUT-31 | IHP name and `doc/info.json` | (a) proposed random digits, `setdefault` merge, `pdk_version` from the pin | approved 2026-12-02 | Four random digits proposed and editable; an existing `doc/info.json` wins key by key, unknown keys kept; `pdk_version` from the PDK pin, `technology` `IHP`; category table from `ip-categories.json` @ `18b9e30f`. | R2 META-IHP (task 8.1) | IHP Open-Silicon-MPW metadata |

## Rows raised by round 1

| Row | Topic | Approved option | Status | Resolution | Implemented by | Spec requirement |
|---|---|---|---|---|---|---|
| Q-TAPEOUT-100 | Tiny Tapeout tile table | (a) tile names from the PDK's `tile_sizes.yaml` at the pin; die areas from the template DEFs (analog tiles from their analog template) | approved 2026-12-02 (standing rule) | tt-support-tools' loader validates `tiles` against `tile_sizes.yaml` (twelve sky130A sizes, not the seven of the template comment); the sky130A analog 1x2 die is 145.36 × 225.76 µm. | R1 PROFILE (task 3.5); GOLDEN (TAPEOUT-SHUTTLE-02) | Built-in program profiles; Tiny Tapeout metadata |
| Q-TAPEOUT-101 | Python of the program prechecks in the capture image | (a) a pinned CPython 3.12 with one virtual environment per program and that program's own pins | approved 2026-12-02 (standing rule) | tt-support-tools' precheck pins have no CPython 3.13 wheels and cf-precheck pins `klayout` 0.29.12; round 1 needs neither. | R2 GOLDEN (task 8.6) | — (test infrastructure) |
| Q-TAPEOUT-102 | Package path placeholders beyond `{top}`, `{pdk}`, `{slot}` | (a) profile-defined `{version}`, `{trl_kind}`, `{netlist_ext}` | approved 2026-12-02 (standing rule) | The IHP Open-Silicon-MPW tree needs the release version, the TRL document kind and the netlist extension; the built-in `ihp-openmpw` profile uses the three placeholders. | R1 PROFILE (profile data, task 3.5); R2 PACKAGE (`expand_paths`, task 6.1, with the spec amendment) | Package layout templates |
| Q-TAPEOUT-103 | `info.yaml` reader and validation behaviours tt-support-tools leaves open | (1) as landed: duplicate keys refused, `ua[0..5]` required with analog pins, own GDS-stem message, new keys double-quoted, floats not resolved, control characters refused | approved 2026-12-02 (standing rule) | Same in both modes; each behaviour has a unit test in `tests/unit/tapeout/shuttle/meta/`. | R1 META (tasks 4.1-4.3) | Tiny Tapeout metadata; Package input limits |
| Q-TAPEOUT-104 | ChipFoundry check names from the cf-precheck code | (a) the 17 `ALL_CHECKS` `__ref__` names in code order (`lvs` before `oeb`); `pdnmulti` gf180-only; `gpio_defines`, `pdnmulti`, `openram_sram_check`, `oeb` external | approved 2026-12-02 (standing rule) | Corrects Q-TAPEOUT-19's README-based list; the names equal the keys of cf-precheck's results (cases 09, 10). | R1 fix (profile data) | Reproduced program prechecks |
| Q-TAPEOUT-105 | Tiny Tapeout tile with no template DEF | (a) all 17 IHP tiles of `tile_sizes.yaml`; `tiles` accepted; template selection stops with TAPEOUT-SHUTTLE-115 | approved 2026-12-02 (standing rule) | `2x1`, `3x1`, `4x1`, `6x1`, `8x1` have no `_pgvdd.def` at `9d13ff3e`. | R1 fix (profile data) | Built-in program profiles; Tiny Tapeout pin template selection |
| Q-TAPEOUT-106 | Two profiles with the same id in one source | (a) the higher version wins, the other is ignored with TAPEOUT-SHUTTLE-117; equal versions keep the first file | approved 2026-12-02 (standing rule) | Q-TAPEOUT-22 applied inside one source. | R1 fix (`profile/sources/source.cpp`) | Built-in program profiles |
| Q-TAPEOUT-107 | wafer.space default top and alternative layout formats | (a) optional `top.default` (`chip_top`); the layout format is chosen by the export in round 2 | approved 2026-12-02 (standing rule) | Additive model field `TopRule::default_name`. | R1 fix (model, reader, validator, profile); R2 PACKAGE (formats, task 6.1) | Program profile format; Built-in program profiles |
| Q-TAPEOUT-108 | Reader and writer edge cases found by the review | (1) escaped control characters refused; CRLF kept on added lines; repeated JSON keys refused; Wokwi GDS stem follows `top_module` when present; `set` refuses control characters; listing bounded at 4096 entries | approved 2026-12-02 (standing rule) | Same in both modes; one regression test each. | R1 fix (META, PROFILE) | Tiny Tapeout metadata; Program profile format; Package input limits |
| Q-TAPEOUT-156 | The earlier MANIFEST.sha256 during a re-export | (a) removed before the first file is written; the new one written last | approved 2026-12-06 (standing rule) | An interrupted re-export or a `shuttle metadata set` leaves no manifest naming partial content. | R2 PACKAGE (task 6.2) | Package layout templates |
| Q-TAPEOUT-157 | Name of the assembled top when a port adds geometry | (a) a scratch cell with the package top name holding the design cell (`-cell`); TAPEOUT-SHUTTLE-328 when the design cell has that name | approved 2026-12-06 (standing rule) | User cells never renamed or changed; revisit with the adapters (task 11.1). | R2 PACKAGE (task 7.1) | Final layout assembly |
| Q-TAPEOUT-158 | Width of a bus in the black-box Verilog | (a) exactly the layout's bits, `[max:0]`, bits from 0 required; lone `ua[0]` is `[0:0]` | approved 2026-12-06 (standing rule) | Settles the R1 GOLDEN note on TAPEOUT-SHUTTLE-07. | R2 PACKAGE (task 7.4) | Generated companion views |
| Q-TAPEOUT-159 | A placeholder value that holds `/` | (a) refused with TAPEOUT-SHUTTLE-300; the expanded path is checked too | approved 2026-12-06 (standing rule for crafted-input limits) | Both modes. | R2 PACKAGE (task 6.1) | Package input limits |
| Q-TAPEOUT-160 | Power pins of the ChipFoundry gate-level check | (a) `vccd1`/`vssd1` required, the other six supplies optional in the profile; `USE_POWER_PINS` defined | approved 2026-12-06 (standing rule) | Matches the TAPEOUT-SHUTTLE-09/-10 oracles; profile version unchanged. | R2 PACKAGE (task 7.4); profile data | Generated companion views |
| Q-TAPEOUT-161 | Which path components the symbolic-link rule checks | (a) the target folder and every component below it, final file and temporary file included; not its ancestors | approved 2026-12-06 (standing rule) | Both modes. | R2 PACKAGE (task 6.2) | Package input limits |
| Q-TAPEOUT-162 | Dates in the package GDS | (a) every date 1970-01-01 00:00:00 UTC in both modes | approved 2026-12-06 (standing rule) | Byte-identical packages and archives. | R2 PACKAGE (task 7.2) | Final layout assembly |
| Q-TAPEOUT-163 | Where a copied package file comes from | (a) `netlist` = `-netlist`, bundled templates, the project, then the target (a clone's own file kept); missing required stops (325), optional skipped (326) | approved 2026-12-06 (standing rule) | IHP TRL templates bundled at configure time. | R2 PACKAGE (task 8.5) | Package layout templates |
| Q-TAPEOUT-164 | Which info.yaml a Tiny Tapeout export edits | (a) the target's, else the project's, else generated; only differing values set; the top defaults to its `top_module` | approved 2026-12-06 (standing rule) | Makes "Headless export in CI" work without `--top`. | R2 PACKAGE (task 8.5) | Tiny Tapeout metadata; Shuttle export command |
| Q-TAPEOUT-245 | Forbidden layers of a profile without GDS numbers | (a) built-in profiles carry the numbers; no datatype = every datatype; a name-only entry is reported (330, warning) | approved 2026-12-06 (standing rule) | Tiny Tapeout met5/Metal5/TopMetal checked in the written GDS. | R2 review fix (`package/validate/validate.cpp`, profile data) | Built-in program profiles; Program profile format |
| Q-TAPEOUT-246 | Limits of the package GDS scan | (a) streamed records; plain ≤ 4 GiB, `.gz` ≤ 1 GiB compressed and ≤ 4 GiB inflated, table ≤ 256 MiB (331) | approved 2026-12-06 (standing rule for crafted-input limits) | Both modes. | R2 review fix (`package/validate/gds_scan.cpp`) | Package input limits |

Q-TAPEOUT-100 and -101 were first numbered -70 and -71 on the GOLDEN branch; INTEGRATION renumbered them because the parallel `m13-tapeout-fill` round-1 branch takes -70 to -73 and `m13-tapeout-signoff` takes -80 to -93. Q-TAPEOUT-100 to -103 leave room for both.

## Spec scenarios added in round 1

Appended to `openspec/specs/tapeout-shuttle-packages/spec.md` on 2026-12-02 (scenarios only; no requirement heading changed; `openspec validate --all --strict` passes):

| Requirement | Scenario | Decision |
|---|---|---|
| Built-in program profiles | Earlier Caravel id | Q-TAPEOUT-19 |
| Built-in program profiles | Project profile with a higher version | Q-TAPEOUT-22 |
| Tiny Tapeout metadata | Unchanged file written back | Q-TAPEOUT-23 |
| Tiny Tapeout metadata | Edit keeps comments and unknown keys | Q-TAPEOUT-23 (TAPEOUT-SHUTTLE-04) |
| Tiny Tapeout pin template selection | sky130A analog tile with VAPWR | TAPEOUT-SHUTTLE-03 |
| Submission readiness summary | Sign-off checklist not available | Q-TAPEOUT-25 |
| Package input limits | Profile over a limit | Q-TAPEOUT-24 |
| Package input limits | info.yaml over a limit | Q-TAPEOUT-24 |
| Package input limits | YAML outside the subset | Q-TAPEOUT-23, -24 |
| Package input limits | Too many project profiles | design D12 (64 files), standing rule for crafted-input limits |
| Program profile format | Profile update that changes only the PDK or the top rule | design D5 (staleness) |
| Program profile format | Repeated key in a profile | Q-TAPEOUT-108 |
| Built-in program profiles | Two project profiles with the same id | Q-TAPEOUT-22, -106 |
| Built-in program profiles | IHP Tiny Tapeout tile table | Q-TAPEOUT-100, -105 |
| Built-in program profiles | wafer.space default top | Q-TAPEOUT-107 |
| Tiny Tapeout metadata | Key added to a CRLF file | Q-TAPEOUT-108 |
| Tiny Tapeout metadata | Escaped control character | Q-TAPEOUT-103, -108 |
| Tiny Tapeout metadata | Wokwi project with a top_module key | Q-TAPEOUT-108 |
| Tiny Tapeout pin template selection | Tile with no template DEF | Q-TAPEOUT-105 |
| Reproduced program prechecks | ChipFoundry names from the program code | Q-TAPEOUT-104 |

## Spec scenarios added in round 2

Added to `openspec/specs/tapeout-shuttle-packages/spec.md` on 2026-12-06; "Package layout templates" also gains the profile-defined placeholders `{version}`, `{trl_kind}` and `{netlist_ext}` (Q-TAPEOUT-102). `openspec validate --all --strict` passes.

| Requirement | Scenario | Decision |
|---|---|---|
| Package layout templates | Interrupted re-export | Q-TAPEOUT-156 |
| Package layout templates | Missing required source | Q-TAPEOUT-163 |
| Final layout assembly | Seal ring placed by an available port | Q-TAPEOUT-157 |
| Final layout assembly | Repeated export | Q-TAPEOUT-162 |
| Generated companion views | Lone analog pin | Q-TAPEOUT-158 |
| Generated companion views | Gate-level netlist without vccd1 | Q-TAPEOUT-160 |
| Tiny Tapeout metadata | Export from a project without a template clone | Q-TAPEOUT-164 |
| Package input limits | Placeholder value with a slash | Q-TAPEOUT-159 |
| Package input limits | Symbolic link on the package path | Q-TAPEOUT-161 |
| Built-in program profiles | met5 in a Tiny Tapeout package | Q-TAPEOUT-245 |
| Built-in program profiles | Forbidden layer without numbers | Q-TAPEOUT-245 |
| Package input limits | Package GDS over a scan limit | Q-TAPEOUT-246 |

## Rows raised by round 3

All approved under the user's standing rule of 2026-12-02 (every proposed decision row is approved with its recommended option), on the day each was raised: 2026-12-17, and 2026-12-18 for Q-TAPEOUT-339; Q-TAPEOUT-340 approved 2026-12-23 by the user (Option 1 of the D15 gate decision); full text in `docs/decisions/open-questions/TAPEOUT.md`.

| Row | Topic | Approved option | Status | Resolution | Implemented by | Spec requirement |
|---|---|---|---|---|---|---|
| Q-TAPEOUT-330 | Program checks run as sign-off checklist items | (a) deck items as `klayout:<id>`, checklist ids kept, a table for the program's structural ids, others `not-run`; `warning`/`not-applicable` shown as `pass` with a message | approved 2026-12-17 (standing rule) | Structural checks show their native result under the program's name. Both modes. | R3 INTEGRATION (`ports/signoff_adapter.cpp`, task 11.1) | Reproduced program prechecks |
| Q-TAPEOUT-331 | Sign-off run folder of an export | (a) `<project>/signoff`, else `<folder>.signoff`; never inside the package | approved 2026-12-17 (standing rule) | `SignoffRequest::report_base` (additive). Both modes. | R3 INTEGRATION (`package/export.cpp`, task 11.1) | Submission readiness summary |
| Q-TAPEOUT-332 | Port adapters on main; existing seal-ring and fill cells | (a) checklist adapter by default, seal-ring adapter in command sessions where the generator runs (not gf180mcu yet), fill stub; an existing matching cell passes the step even with an available port | approved 2026-12-17 (standing rule) | No second ring around a design that has one. Both modes. | R3 INTEGRATION (`ports/session_ports.cpp`, `ports/sealring_adapter.cpp`, `package/views/assemble.cpp`, task 11.1) | Final layout assembly |
| Q-TAPEOUT-333 | File > "Export for Shuttle…" before the wizard window | (a) item after "Export Image…", disabled with a tooltip until the window dispatch opens the wizard | approved 2026-12-17 (standing rule) | The dispatch hook in `m4_window.cpp` is an open item outside this change. | R3 SHELL (task 10.2) | Export for Shuttle wizard |
| Q-TAPEOUT-334 | Types of `shuttle metadata set` values | (a) `yaml::typed_scalar`: booleans and integers plain unless the replaced value is quoted | approved 2026-12-17 (standing rule) | Regression: `uses_vapwr` was written as a string. Both modes. | R3 META/CMD (`meta/yaml/document.cpp`, `cmd/commands.cpp`) | Tiny Tapeout metadata |
| Q-TAPEOUT-335 | What the shuttle-drift job reports | (a) the listed facts per program at head against the pins; informative; fails only on an unreadable repository | approved 2026-12-17 (standing rule) | Runs 50028713145 (push) and 50029804021 (dispatch). | R3 INTEGRATION (`.github/workflows/shuttle-drift.yml`, `tools/golden/shuttle_drift.py`, task 11.3) | Program sources and verification |
| Q-TAPEOUT-336 | Catalog profile source without a `programs` index | (a) a later item; registry keeps the catalog origin and precedence | approved 2026-12-17 (standing rule) | No catalog `programs` index on main; task 11.2 left open. | — | Program profile format |
| Q-TAPEOUT-337 | Where gf180mcu-precheck runs in the capture image | (a) in the pinned LibreLane image, a later round; `not-run` until then | approved 2026-12-17 (standing rule) | It imports LibreLane; no venv can hold it. | — (task 8.6, later round) | Reproduced program prechecks |
| Q-TAPEOUT-338 | Peak-memory reference of the ChipFoundry export workload | (a) at most 1.2 × the peak of gds + lef + def write of the same top; `gds write` alone reported | approved 2026-12-17 (standing rule) | D15's figure against `gds write` alone cannot be met by an export that writes the LEF and DEF. | R3 PERF (`bench/shuttle/shuttle_gate.py`, task 12.1) | hefesto-performance: Shuttle export throughput |
| Q-TAPEOUT-339 | What the shuttle export's instruction gate counts | (a) the stub sign-off port of D15: callgrind leaves out the checklist adapter's run; 1.10 × kept, the manifest hash and validation scan counted; no baseline before the ratios are met | approved 2026-12-18 (standing rule) | The checklist run cost 0.55 × the tile's views; `pdk::Sha256` at about 70 instructions per byte keeps both ratios above 1.10 (1.41 ×, 1.18 ×, run 50285976396) until it is accelerated (open item, `pdk` area). | R3 PERF (`bench/shuttle/shuttle_bench.py`, `shuttle_gate.py`, task 12.1) | hefesto-performance: Shuttle export throughput |
| Q-TAPEOUT-340 | The manifest hash in the shuttle export's instruction ratio | (1) the hash left out of both export ratios (callgrind toggle on the shuttle writer's `sha256_hex`); hashing gated by the `hash` workload: >= 300 MB/s on the M3 Pro, >= 250 MB/s on the CI runner; 1.10 ×, workloads and baselines unchanged | approved 2026-12-23 by the user (Option 1 of the D15 gate decision) | Under callgrind the hash costs about 34 instructions per byte (no SHA extensions in its CPU model): at least 52 M on the tile against a 51 M allowance (1.19 ×, runs 50982283151 to 51245679214). Runner floor about half the slowest of six runs (510..903 MB/s). | R3 PERF (`bench/shuttle/shuttle_bench.py` `HASH_TOGGLE`, `shuttle_gate.py` `MACHINE_FLOORS`, `package/fs/atomic_writer.cpp`, task 12.1) | hefesto-performance: Shuttle export throughput |

## Spec scenarios added in round 3

Added to `openspec/specs/tapeout-shuttle-packages/spec.md` on 2026-12-17. `openspec validate --all --strict` passes.

| Requirement | Scenario | Row |
|---|---|---|
| Reproduced program prechecks | Checklist items under the program's names | Q-TAPEOUT-330 |
| Submission readiness summary | Sign-off reports outside the package | Q-TAPEOUT-331 |
| Final layout assembly | Existing seal ring with an available port | Q-TAPEOUT-332 |
| Final layout assembly | Seal ring generated in the session | Q-TAPEOUT-332 |
| Export for Shuttle wizard | Menu entry before the wizard window | Q-TAPEOUT-333 |
| Tiny Tapeout metadata | Typed metadata values | Q-TAPEOUT-334 |
| Program sources and verification | Weekly drift report | Q-TAPEOUT-335 |

## Personal items (pending; never marked approved here)

| Item | Owner | State |
|---|---|---|
| Design sign-off of the "Export for Shuttle" board (`docs/design/mockups/ShuttleExport.dc.html`, task 10.1) | the user | signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: the board rendered in WebKit in both themes with every state drawn; the wizard is not built yet); recorded in `docs/design/m13-tapeout-shuttle-ui-conformance.md` |
| Outside review of the program facts in the built-in profiles (each program's maintainers or a submitter's check) | the user | pending |
| The shuttle facts check by a person before exit (task 13.1 re-verification of every built-in profile against its sources) | the user | pending (not signable by delegation) |
