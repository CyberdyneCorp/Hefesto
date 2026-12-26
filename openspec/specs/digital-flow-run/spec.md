# Digital Flow Run

## Purpose
Defines how the Hefesto desktop app configures and launches the open digital flow (LibreLane, built on Yosys, OpenROAD, Magic, KLayout and Netgen) as an external process. It covers locating the flow installation, editing the flow configuration, choosing the PDK through Hefesto's PDK manager, launching and cancelling runs, tracking progress from the run directory, managing run directories, recording what is needed to reproduce a run, and the consent and isolation rules that apply because the flow executes third-party code.

LibreLane reference: `librelane/librelane` @ `8494d4fea0ddd9bee12ea5e42a38b59438c2b128` (version 3.0.17). LibreLane references cite paths in that repository. Hefesto SHALL NOT bundle LibreLane or its tools; it drives an installation the user provides (see Q-DIGITAL-9).

The LibreLane run directory is not a stable public interface. Hefesto relies only on the parts listed in Requirement "Run directory layout" and tolerates their absence (see Q-DIGITAL-3).

## Requirements

### Requirement: Platform availability
Running the digital flow SHALL be available only in the desktop app on Linux and macOS, and only when the platform-services layer provides external-process execution (capability `hefesto-architecture`, Requirement "Platform services abstraction"). On iPadOS, or when process execution is unavailable, every run command SHALL fail with a diagnostic stating that the digital flow runs only in the desktop app, and the user interface SHALL follow capability `hefesto-ipad-feature-scope`. Existing run directories SHALL remain browsable read-only on every platform (capability `digital-flow-results`). See Q-DIGITAL-1.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Run requested on iPad
- **GIVEN** a project with a LibreLane design directory opened on iPadOS
- **WHEN** a script runs `flow run`
- **THEN** the command SHALL fail with a diagnostic stating that the digital flow is available only in the desktop app, and no file SHALL be written

### Requirement: Flow installation
Hefesto SHALL let the user register one or more LibreLane installations. Each installation SHALL have one of these launch modes:
- **native**: an executable path to the `librelane` command;
- **nix**: a Nix flake reference whose default app provides `librelane`, run with `nix run <ref> --`;
- **container**: a native `librelane` executable invoked with `--containerized` (LibreLane then runs itself in a Docker-compatible engine).

When an installation is registered, and again before each run, Hefesto SHALL query its version by running it with `--bare-version` and SHALL record the trimmed standard output as the installation's version. A query that fails, times out after 60 s, or prints an empty string SHALL mark the installation unusable with a diagnostic that includes the command's standard error.

Hefesto SHALL declare a set of tested LibreLane versions: an exact list of version strings compiled into Hefesto, initially `3.0.17`, compared byte for byte with the recorded version. A version SHALL be added to the list only when the live CI case DF-RUN-15 passes with it (Q-DIGITAL-19). Running with a version outside that set SHALL require the user to confirm a warning once per installation and version. When the first run of an installation needs both, the warning SHALL come first, then the consent of Requirement "Consent and isolation", then the start (Q-DIGITAL-90).

Each installation MAY carry environment overrides (name and value pairs added to the launch environment) and the path of its `pdk_hashes.yaml`. Registered installations SHALL be stored in the user's application settings, not in a project or design directory (Q-DIGITAL-22).

Compatibility: native

(LibreLane ref: librelane/__main__.py:368-430, pyproject.toml:64-68)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Version recorded
- **GIVEN** a native installation at `/opt/librelane/bin/librelane` whose `--bare-version` prints `3.0.17\n`
- **WHEN** it is registered
- **THEN** its recorded version SHALL be `3.0.17`

#### Scenario: Untested version
- **GIVEN** the tested set is {3.0.17} and an installation reports `3.1.0`
- **WHEN** the user starts the first run with it
- **THEN** Hefesto SHALL ask for confirmation, naming both versions, and SHALL NOT ask again for that installation and version once confirmed

#### Scenario: Untested version on the first run
- **GIVEN** an installation reporting `3.1.0` for which the user has given neither consent nor the confirmation
- **WHEN** the user starts its first run in the desktop
- **THEN** the untested-version warning SHALL be shown first, the consent dialog only after it is confirmed, and the run SHALL start only after both (Q-DIGITAL-90)

#### Scenario: Version query that never answers
- **GIVEN** an installation whose `--bare-version` does not exit
- **WHEN** it is registered
- **THEN** after 60 s its process group SHALL be killed and the installation SHALL be marked unusable with `DIGITAL-RUN-002`

#### Scenario: Installations and consent kept across a desktop restart
- **GIVEN** an installation registered and a run consented to in an earlier session, stored in the user preferences file
- **WHEN** the desktop app starts again and the same design is run with the same installation version
- **THEN** the installation SHALL be listed and the run SHALL start without asking for consent again; the desktop startup SHALL load the user preferences into the user settings layer as `hefesto-cli` does (Q-DIGITAL-121)

### Requirement: Design directory and configuration file
A flow design SHALL be a directory that contains one LibreLane configuration file, `config.json`, `config.yaml`, `config.yml` or a legacy `config.tcl`; a directory with more than one of these (a `config.tcl` next to a JSON or YAML file counts, Q-DIGITAL-61) SHALL require the user to pick one (`DIGITAL-CONFIG-002` listing them). Legacy `config.tcl` files SHALL be launchable but SHALL be read-only in the editor. Run directories SHALL be created by LibreLane under `<design dir>/runs/`.

Hefesto SHALL offer a "new flow design" action that creates the directory with a minimal configuration holding `DESIGN_NAME`, `VERILOG_FILES`, `CLOCK_PORT` and `CLOCK_PERIOD`, with `VERILOG_FILES` written using the `dir::` prefix.

With no values given, a new flow design SHALL use the folder name as `DESIGN_NAME`, `dir::src/<name>.v`, `clk` and 10 ns, written as JSON unless YAML is asked for; it SHALL be refused with `DIGITAL-CONFIG-058` when the folder already holds a configuration file, and nothing SHALL be written (Q-DIGITAL-58).

Compatibility: native

(LibreLane ref: librelane/config/config.py:113-125, librelane/flows/flow.py:568-590, librelane/examples/spm/config.yaml)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: New flow design
- **WHEN** the user creates a flow design `counter` with Verilog file `src/counter.v`, clock port `clk` and period 10 ns, in JSON
- **THEN** `config.json` SHALL contain `"DESIGN_NAME": "counter"`, `"VERILOG_FILES": ["dir::src/counter.v"]`, `"CLOCK_PORT": "clk"` and `"CLOCK_PERIOD": 10`

#### Scenario: New flow design in a folder with a configuration
- **GIVEN** a folder holding `config.yaml`
- **WHEN** the user creates a flow design there
- **THEN** it SHALL fail with `DIGITAL-CONFIG-058` and `config.yaml` SHALL be unchanged

### Requirement: Configuration editor
Hefesto SHALL provide a structured editor for JSON and YAML configuration files that:
- shows each top-level key with its value, and, when the selected installation's version is in the tested set, the variable's type, default and documentation from Hefesto's bundled variable catalogue for that version and flow (`assets/digital/librelane-<version>-variables.json`, generated in CI from the pinned LibreLane release); no process SHALL be started to describe variables, and for an untested version the editor SHALL show no types and SHALL NOT warn on unknown keys (Q-DIGITAL-20);
- validates edited values against the known type (number, boolean, string, list, dictionary, path) before saving, and reports unknown keys as warnings, not errors;
- preserves, byte for byte, the text of every value it does not edit, including LibreLane preprocessor expressions (`dir::`, `pdk_dir::`, `ref::`, `refg::`, `expr::`) and conditional sections keyed `pdk::<glob>` and `scl::<glob>`;
- preserves the order of keys and inserts new keys at the end of their dictionary;
- for YAML, preserves comments attached to keys it does not edit;
- writes JSON with four-space indentation, LF line endings and one trailing LF.

Hefesto SHALL NOT evaluate preprocessor expressions itself; their effective values are taken from the run's `resolved.json` after a run (capability `digital-flow-results`). See Q-DIGITAL-8.

The editor SHALL accept JSON and a YAML subset: block mappings and block sequences, one-line plain, single-quoted and double-quoted scalars, one-line flow sequences and flow mappings of scalars, and comments. A YAML file with any other construct (anchors, aliases, tags, multi-line scalars, several documents, a carriage return inside a line other than a CRLF line end) SHALL open read-only with `DIGITAL-CONFIG-028` naming the line and the construct, and SHALL remain launchable (Q-DIGITAL-28).

YAML scalars SHALL resolve as PyYAML (YAML 1.1) resolves them, and a repeated key SHALL be read and edited at its last occurrence (Q-DIGITAL-62); a number SHALL be written to YAML in the form PyYAML reads as a number (`1e-3` is written `1.0e-3`). In the desktop editor, edits SHALL be staged and checked against the type, and SHALL be written on Save in edit order, all or nothing: nothing is written when any staged value does not fit its type or the document refuses it (Q-DIGITAL-92). A new YAML key SHALL go right after the last line of its mapping's last entry, and collections SHALL be written in block style so the file stays inside the subset (Q-DIGITAL-63).

Compatibility: native

(LibreLane ref: librelane/config/preprocessor.py:223-300, librelane/help/__main__.py:22-25)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Editing one key keeps an expression
- **GIVEN** a `config.yaml` with `FP_CORE_UTIL: 45`, `PNR_SDC_FILE: dir::src/impl.sdc` and a `pdk::sky130*:` section
- **WHEN** the user changes `FP_CORE_UTIL` to 40 and saves
- **THEN** only that value SHALL change, and `PNR_SDC_FILE` and the `pdk::sky130*:` section SHALL be unchanged byte for byte

#### Scenario: Wrong type
- **WHEN** the user enters `fast` for `CLOCK_PERIOD`, whose type is a number
- **THEN** the editor SHALL refuse to save and SHALL report the expected type

#### Scenario: YAML boolean words
- **GIVEN** a `config.yaml` with `PDN_SKIPTRIM: yes`
- **WHEN** it is opened
- **THEN** `PDN_SKIPTRIM` SHALL be the boolean true, and setting a string `yes` elsewhere SHALL write `"yes"`

#### Scenario: Number with an exponent in YAML
- **WHEN** the user sets the number `FP_CORE_UTIL` to `1e-3` in a `config.yaml`
- **THEN** the file SHALL hold `FP_CORE_UTIL: 1.0e-3`, which reads back as a number (Q-DIGITAL-62)

#### Scenario: Staged edits with one wrong value
- **GIVEN** two staged edits in the desktop editor, the second of which does not fit its type
- **WHEN** the user saves
- **THEN** the file SHALL NOT be written and the editor SHALL report the expected type (Q-DIGITAL-92)

### Requirement: Macros in the configuration
Hefesto SHALL let the user add an imported block (capability `digital-flow-block-import`) to the configuration's `MACROS` dictionary. The entry SHALL be keyed by the block name and SHALL list the block's views in the fields `gds`, `lef`, `vh`, `nl`, `pnl`, `spice`, `lib`, `spef`, `sdf` and `json_h`, omitting fields with no files. Each path SHALL be written relative to the design directory with the `dir::` prefix when the file lies inside the design directory, and as an absolute path otherwise. Instance placements MAY be added under `instances` as `{"<instance>": {"location": [x, y], "orientation": "<N|S|E|W|FN|FS|FE|FW>"}}`, with `x` and `y` in microns.

Orientations SHALL be LibreLane's names (`DIGITAL-PLACE-002` otherwise), locations SHALL be numbers (`DIGITAL-CONFIG-003`), an entry of the same block SHALL be replaced in place, and `MACROS` SHALL be created at the end of the top level when missing (Q-DIGITAL-64).

Compatibility: native

(LibreLane ref: librelane/config/variable.py:69-189, docs/source/usage/using_macros.md)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Add a block to MACROS
- **GIVEN** design directory `/w/top` and block `spm` stored at `/w/top/blocks/spm/` with `gds/spm.gds` and `lef/spm.lef`
- **WHEN** the user adds `spm` to `MACROS` with instance `u_spm` at (10, 20) µm, orientation N
- **THEN** the entry SHALL be `"spm": {"instances": {"u_spm": {"location": [10, 20], "orientation": "N"}}, "gds": ["dir::blocks/spm/gds/spm.gds"], "lef": ["dir::blocks/spm/lef/spm.lef"]}`

### Requirement: PDK selection through the PDK manager
The PDK for a run SHALL be chosen from the PDKs installed in Hefesto's PDK store (capabilities `hefesto-files-and-pdks` and `hefesto-pdk-manager`, decision P-14). The user SHALL choose the PDK variant (for example `sky130A`, `gf180mcuD`, `ihp-sg13g2`) and MAY choose a standard-cell library; with none chosen, LibreLane's PDK default is used.

Hefesto SHALL launch LibreLane with `--manual-pdk`, `--pdk-root <store root>` and `--pdk <variant>`, plus `--scl <library>` when chosen, so that LibreLane never downloads a PDK itself (see Q-DIGITAL-2). The chosen variant SHALL be the version the store has enabled (linked at `<store root>/<variant>`); when another version is chosen, Hefesto SHALL offer to enable it and SHALL NOT launch until it is enabled (`DIGITAL-RUN-025`). The store's open_pdks commit SHALL be the enabled version's hash.

Before launching, Hefesto SHALL compare the store's open_pdks commit for the PDK family with the commit LibreLane expects, read from the installation's `pdk_hashes.yaml`. The file SHALL be looked for at the path set on the installation, else next to the resolved `librelane` executable at `../lib/python3.*/site-packages/librelane/pdk_hashes.yaml`; when it is not found, the expected commit SHALL be recorded as unknown with an information note and no confirmation (Q-DIGITAL-25). A difference SHALL be shown as a warning that the user must confirm, and both commits SHALL be recorded with the run.

Compatibility: native

(LibreLane ref: librelane/flows/cli.py:426-470, librelane/pdk_hashes.yaml:1-3)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: PDK version mismatch
- **GIVEN** the PDK store holds sky130A at open_pdks commit `0fe599b2`, and the installation's `pdk_hashes.yaml` lists `sky130: 8afc8346a57fe1ab7934ba5a6056ea8b43078e71`
- **WHEN** the user starts a run with sky130A
- **THEN** Hefesto SHALL warn that the PDK differs from the one LibreLane expects, show both commits, and launch only after confirmation

#### Scenario: PDK not installed
- **WHEN** the user selects `gf180mcuD` and it is not in the PDK store
- **THEN** Hefesto SHALL offer to install it through the PDK manager and SHALL NOT launch the run until it is installed

### Requirement: Launch
A run SHALL be started by creating a process directly from an argument vector, never through a shell. The vector SHALL be, in order:
1. the launch prefix of the installation (`<exe>` for native; `nix run <ref> --` for nix; `<exe> --containerized` for container, preceded by `--container-mount <dir>` for each extra directory that must be visible, before `--containerized`);
2. the PDK options of Requirement "PDK selection through the PDK manager";
3. `--run-tag <tag>`;
4. `--flow <name>` when the user chose a flow other than the configuration's default;
5. `--from <step id>`, `--to <step id>`, `--skip <step id>` (repeated) and `--only <step id>` when the user restricted the steps;
6. `-j <n>` when the user limited parallel jobs;
7. the absolute path of the configuration file.

The working directory SHALL be the design directory. The environment SHALL be the user's login environment, plus the installation's environment overrides, with `PDK_ROOT` set to the store root and `PDK` to the variant. The login environment SHALL be obtained once per app session by running the user's shell (`$SHELL`, else `/bin/sh`) as `<shell> -l -c 'env -0'` with an empty standard input and a 10 s timeout; when that fails, Hefesto SHALL use its own environment and show warning `DIGITAL-RUN-024` (Q-DIGITAL-24). Hefesto SHALL generate the run tag as `RUN_%Y-%m-%d_%H-%M-%S` in local time, the same format LibreLane uses when no tag is given, so that the run directory `<design dir>/runs/<tag>` is known before launch. If that directory already exists, Hefesto SHALL append `_2`, `_3`, … to the tag until it does not, because LibreLane would otherwise resume the existing run.

The complete argument vector SHALL be shown to the user before the first launch and SHALL be recorded with the run.

Compatibility: native

(LibreLane ref: librelane/flows/flow.py:568-590, librelane/flows/flow.py:596-655, librelane/flows/cli.py:278-400)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Argument vector for a native run
- **GIVEN** a native installation `/opt/ll/bin/librelane`, PDK store root `/home/u/.hefesto/pdks`, PDK `sky130A`, library `sky130_fd_sc_hd`, design `/w/spm/config.yaml`, and the local time 2026-11-06 14:03:09
- **WHEN** the user starts a full run
- **THEN** the argument vector SHALL be `/opt/ll/bin/librelane --manual-pdk --pdk-root /home/u/.hefesto/pdks --pdk sky130A --scl sky130_fd_sc_hd --run-tag RUN_2026-11-06_14-03-09 /w/spm/config.yaml`, with working directory `/w/spm`

#### Scenario: Tag collision
- **GIVEN** `/w/spm/runs/RUN_2026-11-06_14-03-09` already exists
- **WHEN** a run is started in the same second
- **THEN** the tag SHALL be `RUN_2026-11-06_14-03-09_2`

#### Scenario: Requested tag already used
- **GIVEN** `/w/spm/runs/baseline` already exists
- **WHEN** a new run is started with `-tag baseline`
- **THEN** the tag SHALL be `baseline_2`, the same suffix rule as for a generated tag, and the existing run SHALL NOT be resumed (Q-DIGITAL-69)

#### Scenario: Desktop launch with a warning the sheet showed
- **GIVEN** the desktop launch sheet showing warning `DIGITAL-RUN-005` (the store's PDK commit differs from the installation's `pdk_hashes.yaml`) under the argument vector, and consent already given
- **WHEN** the user presses Run
- **THEN** the warning SHALL count as confirmed and the run SHALL start; a question the sheet did not show SHALL be declined and the run SHALL be refused with its code, nothing started (Q-DIGITAL-107)

#### Scenario: Desktop start off the user-interface thread
- **WHEN** the user accepts the consent dialog on the desktop
- **THEN** the version query and the launch SHALL run on a background job, the sheet SHALL show "Starting LibreLane…" until the process has started, and the progress view SHALL then open on the new run

### Requirement: Resuming a run
Hefesto SHALL let the user resume an incomplete run. Resuming SHALL launch with `--run-tag <existing tag>` and, when the user chose a starting step, `--from <step id>`. Hefesto SHALL state, before launching, that LibreLane continues after the last step that wrote `state_out.json`. Resuming SHALL be refused for a run whose recorded installation version or PDK commit differs from the current ones, unless the user confirms.

Compatibility: native

(LibreLane ref: librelane/flows/flow.py:596-655)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Resume a cancelled run
- **GIVEN** run `RUN_2026-11-06_14-03-09` cancelled during step 37
- **WHEN** the user resumes it
- **THEN** the argument vector SHALL contain `--run-tag RUN_2026-11-06_14-03-09`, and no new run directory SHALL be created

### Requirement: Run directory layout
Hefesto SHALL rely only on these parts of a LibreLane run directory `<design dir>/runs/<tag>/`:

| Path | Meaning |
|---|---|
| `resolved.json` | The fully resolved configuration of the run |
| `flow.log`, `warning.log`, `error.log` | Flow log at verbose level, and warnings and errors only |
| `<NN>-<step slug>/` | One directory per executed step. `NN` is the step ordinal, zero-padded to the number of digits of the flow's step count. The slug is the step id in lower case, with characters other than letters, digits, `_`, `-`, `.` and spaces removed, and runs of spaces and dots replaced by `-` |
| `<NN>-<slug>/config.json`, `state_in.json` | Step inputs; their presence means the step has started |
| `<NN>-<slug>/state_out.json` | Step outputs, including a `metrics` object; its presence means the step has finished |
| `<NN>-<slug>/runtime.txt` | Step wall-clock time |
| `<NN>-<slug>/<slug>.log` | Step tool log |
| `<NN>-<slug>/reports/` | Step reports |
| `final/` | Final views by view id, plus `metrics.json` and `metrics.csv`; present when the flow reached its end |

Any of these MAY be missing; Hefesto SHALL then show the information it has and SHALL NOT fail. Hefesto SHALL write only one file inside a run directory, `hefesto-run.json` (Requirement "Reproducibility record"); this name does not start with a digit, so LibreLane does not treat it as a step directory.

Compatibility: native

(LibreLane ref: librelane/flows/flow.py:215-221, librelane/flows/flow.py:604-680, librelane/flows/flow.py:720-735, librelane/steps/step.py:1146-1199, librelane/steps/step.py:1235, librelane/flows/sequential.py:400-411, librelane/state/state.py:193-218)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Step directory naming
- **GIVEN** the Classic flow with 80 steps, whose 39th step has id `OpenROAD.GlobalRouting`
- **WHEN** that step starts
- **THEN** Hefesto SHALL recognize the directory `39-openroad-globalrouting` as step 39 (verify against LibreLane)

### Requirement: Progress reporting
While a run is active, Hefesto SHALL show:
- the current step's ordinal, id and elapsed time, and the total step count of the flow when it is known. The total SHALL come from Hefesto's bundled step list for the installation's version and the flow, restricted by `--from`, `--to`, `--skip` and `--only`; for an untested version or a flow without a bundled list the total is unknown and progress SHALL be shown as indeterminate (Q-DIGITAL-21);
- a progress fraction equal to (number of step directories containing `state_out.json`) ÷ (total step count); steps the user skipped count as finished;
- the live tail of `flow.log`, and counts of lines in `warning.log` and `error.log`;
- metrics as they appear, read from the newest `state_out.json`; Python's `NaN`, `Infinity` and `-Infinity` SHALL be shown as written, as numbers without a value (Q-DIGITAL-80).

Progress SHALL be derived by watching the run directory and reading the process's standard output and error; Hefesto SHALL NOT require any LibreLane plug-in. Progress updates SHALL NOT block the user interface (capability `hefesto-architecture`, Requirement "Concurrency model"). The run SHALL be started in a new process group with standard output and error redirected to `hefesto-stdout.log` in Hefesto's per-run data (Requirement "Hefesto data of a design"), not to pipes and not in the run directory, and Hefesto SHALL read that file, so an attached and a detached run report progress the same way (Q-DIGITAL-23).

Compatibility: native

(LibreLane ref: librelane/flows/flow.py:186-221, librelane/steps/step.py:130-160)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Progress fraction
- **GIVEN** an 80-step flow where 20 step directories contain `state_out.json`, and the user skipped 4 other steps
- **WHEN** progress is computed
- **THEN** the fraction SHALL be 24 ÷ 80 = 0.30

#### Scenario: Gated-off steps
- **GIVEN** an 80-step flow whose `resolved.json` sets `RUN_EQY` and three other gating flags to false, so that LibreLane creates 76 step directories
- **WHEN** all 76 contain `state_out.json`
- **THEN** the 4 steps gated off by a false flag SHALL count as skipped and the fraction SHALL be 1.0 (Q-DIGITAL-66)

#### Scenario: Live metric with Infinity
- **GIVEN** an active run whose newest `state_out.json` holds `"timing__setup_r2r__ws__corner:nom_tt_025C_1v80": Infinity`
- **WHEN** progress is updated
- **THEN** that metric SHALL be shown as `Infinity`, the other metrics SHALL be shown, and no diagnostic SHALL be added (Q-DIGITAL-80)

### Requirement: Run status
When the process ends, Hefesto SHALL classify the run as exactly one of:
- **succeeded**: exit status 0 and `final/metrics.json` exists;
- **completed with errors**: nonzero exit status, `final/metrics.json` exists, and `error.log` is not empty (sign-off checks that failed after the final views were saved); no message text is matched (Q-DIGITAL-27);
- **failed**: any other nonzero exit status, or exit status 0 without `final/`;
- **cancelled**: the user cancelled it (Requirement "Cancellation").

The status, exit status, start and end time SHALL be stored in `hefesto-run.json`.

Compatibility: native

(LibreLane ref: librelane/flows/sequential.py:400-411)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Sign-off check fails
- **GIVEN** a run whose LVS checker step fails after the final views were saved, and LibreLane exits with status 1
- **WHEN** the run ends
- **THEN** its status SHALL be "completed with errors", and its final views SHALL be available to capability `digital-flow-results`

#### Scenario: Run that ended while detached
- **GIVEN** a detached run whose process ended while Hefesto was closed, so that its exit status is unknown
- **WHEN** its design is opened again
- **THEN** its status SHALL be "succeeded" when `final/metrics.json` exists and `error.log` is empty, "completed with errors" when `final/metrics.json` exists and `error.log` is not empty, and "failed" otherwise, and the record SHALL keep `exit_status` null (Q-DIGITAL-67)

### Requirement: Cancellation
The user SHALL be able to cancel an active run. Cancellation SHALL:
1. send an interrupt to the run's process group; in container mode the same sequence is sent to the `librelane --containerized` process group and the container engine forwards it, and Hefesto SHALL NOT call the container engine itself (Q-DIGITAL-26);
2. if the process has not exited after 10 s, send a termination request;
3. if it has not exited 10 s after that, kill the process group.

After cancellation the run directory SHALL be kept, the run SHALL be marked cancelled, and it MAY be resumed. Closing the app with an active run SHALL ask whether to keep it running detached, cancel the run (the window closes once the run has ended), or not close (Q-DIGITAL-91); a detached run SHALL be re-attached for progress reporting the next time its design is opened, if its process is still alive. At launch Hefesto SHALL record the process id, process-group id and process start time in `process.json` (Requirement "Hefesto data of a design"), and SHALL treat the process as alive only when a process with that id and start time exists (Q-DIGITAL-23). Because `process.json` is crafted input (Q-DIGITAL-70), a re-attached run SHALL be signalled only when that process still leads the recorded process group; otherwise nothing SHALL be signalled.

Compatibility: native

(LibreLane ref: librelane/__main__.py:285-305)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Cancel during routing
- **GIVEN** an active run in step `OpenROAD.DetailedRouting` that ignores the interrupt
- **WHEN** the user cancels it
- **THEN** a termination request SHALL be sent 10 s after the interrupt, the process group SHALL be killed 10 s later if still alive, and the run SHALL be marked cancelled with its directory kept

#### Scenario: Close with an active run
- **GIVEN** an active run in the desktop
- **WHEN** the user closes the window
- **THEN** Hefesto SHALL offer Keep running, Cancel run and Don't close; Don't close SHALL leave the window and the run as they were (Q-DIGITAL-91)

#### Scenario: Crafted process group in process.json
- **GIVEN** a `process.json` naming a live process with its real start time and the process group of another process of the user
- **WHEN** the user cancels the run
- **THEN** no signal SHALL be sent to either process

### Requirement: Run directory management
Hefesto SHALL list the runs of a design by reading `<design dir>/runs/*/`, newest first by directory modification time, showing tag, status, start time, duration, LibreLane version, PDK and disk usage. The user SHALL be able to:
- rename a run's display label (the directory is not renamed; labels and kept marks are stored in `.hefesto/digital.json`, Requirement "Hefesto data of a design");
- mark a run as kept, which excludes it from cleanup;
- delete a run, after a confirmation that names the directory and its size;
- clean up, which proposes deleting all runs that are not kept and are older than a user-chosen number of days (a whole number from 0 to 36,500; a larger one fails with `DIGITAL-RUN-018` and deletes nothing, Q-DIGITAL-74), and deletes only after confirmation.

A run started outside Hefesto has no recorded status: the list SHALL show it as lost until its summary is read, and then the status decided from its folder by the rule of scenario "Run that ended while detached" (Q-DIGITAL-73, -67).

Hefesto SHALL NOT delete any run directory without explicit confirmation, and SHALL NOT start more than one run on the same design directory at a time. The default limit on simultaneous runs across all designs SHALL be 1, configurable in settings.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Second run on the same design
- **GIVEN** an active run on `/w/spm`
- **WHEN** the user starts another run on `/w/spm`
- **THEN** Hefesto SHALL refuse with a diagnostic naming the active run

#### Scenario: Status of a run started outside Hefesto
- **GIVEN** a run directory without `hefesto-run.json`, with `final/metrics.json` and an empty `error.log`
- **WHEN** the design's run list is shown and the run's summary is then read
- **THEN** the run SHALL be listed as lost, and as succeeded once its summary is read (Q-DIGITAL-73)

#### Scenario: Cleanup age out of range
- **WHEN** `flow cleanup spm 999999 -yes` runs
- **THEN** it SHALL fail with `DIGITAL-RUN-018` naming the 36,500-day limit, and no run SHALL be deleted (Q-DIGITAL-74)

### Requirement: Reproducibility record
Before launching, Hefesto SHALL write `hefesto-run.json` into the run directory, as UTF-8 JSON with two-space indentation and sorted keys, holding:
- `hefesto_run`: format version, 1;
- `hefesto_version`;
- `installation`: launch mode, executable path or flake reference, and LibreLane version; for nix, the locked flake revision when available; for container, the image reference reported by LibreLane when available;
- `argv`: the complete argument vector;
- `pdk`: variant, standard-cell library, store open_pdks commit, and the commit expected by LibreLane;
- `config`: the configuration file's path and SHA-256 at launch;
- `inputs`: the SHA-256 of every file the configuration names through `dir::` that exists at launch. Patterns with `*`, `?` and `[...]` SHALL be expanded within one path component (no `**`) relative to the design directory; only regular files SHALL be hashed; paths that leave the design directory, symbolic links and directories SHALL be listed under `skipped` instead (Q-DIGITAL-35);
- `status`, `exit_status`, `started`, `ended` (ISO 8601 with offset), updated when the run ends.

Hefesto SHALL offer "rerun with the same settings", which launches a new run with the same argument vector except the run tag. It SHALL warn, listing each difference, when the installation version, PDK commit, configuration hash or any input hash differs from the record.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Rerun after an input changed
- **GIVEN** a recorded run whose input `src/spm.v` had SHA-256 `a1…` and the file has since changed
- **WHEN** the user chooses "rerun with the same settings"
- **THEN** Hefesto SHALL warn that `src/spm.v` changed, and SHALL launch only after confirmation

### Requirement: Consent and isolation
Running the flow executes third-party programs and design-supplied scripts (for example custom PDN or floorplan scripts named by the configuration). Therefore:
- opening a project or design SHALL NEVER start a run;
- the first run of each pair (installation version, design directory) SHALL require consent in a dialog that shows the executable, its version, the argument vector, the design directory, and a statement that the flow runs with the user's permissions and may access the network (nix and container modes may download software);
- consent SHALL be recorded per installation version and design directory in the user's application settings, never in a project or design directory, and SHALL be asked again when either changes (Q-DIGITAL-22);
- the AI agent and scripts SHALL be able to start a run only through the same command, and an agent-initiated run SHALL require the user's explicit approval (capability `agent-safety-and-approval`);
- the headless CLI SHALL run the flow only when given an explicit `--allow-external-flow` option;
- Hefesto SHALL NOT run the flow with elevated privileges, and SHALL refuse to launch if its own process is running as root;
- in container mode, Hefesto SHALL pass `--container-mount` only for the design directory, the PDK store root and the directories of macro views outside the design directory.

Compatibility: native

(LibreLane ref: librelane/__main__.py:380-410)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: First run asks for consent
- **GIVEN** a design directory never run before with installation version 3.0.17
- **WHEN** the user clicks Run
- **THEN** the consent dialog SHALL be shown, and the process SHALL start only if the user accepts

#### Scenario: Agent starts a run
- **WHEN** the AI agent proposes to run the flow on `/w/spm`
- **THEN** the run SHALL start only after the user explicitly approves that proposal

#### Scenario: Script starts a run
- **GIVEN** stored consent for the design and installation version
- **WHEN** a script, key macro or plug-in runs `flow run`, `flow resume` or `flow install add|check`
- **THEN** Hefesto SHALL ask the user to approve that invocation, and with nobody to ask (a headless session) SHALL refuse with `DIGITAL-RUN-007` without starting a process (Q-DIGITAL-65)

### Requirement: Hefesto data of a design
Hefesto SHALL keep its own data about a flow design in the folder `<design dir>/.hefesto/` (Q-DIGITAL-22):
- `digital.json`: the design's gate set (capability `digital-flow-results`, Requirement "Metric evaluation"), run display labels and kept marks, as UTF-8 JSON with two-space indentation and sorted keys;
- `runs/<tag>/hefesto-stdout.log`: the run's standard output and error;
- `runs/<tag>/process.json`: process id, process-group id, process start time and launch time.

LibreLane does not read `.hefesto/`. Consent records and registered installations SHALL NOT be stored there. A missing or unreadable `digital.json` SHALL fall back to the default gates with a warning.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Label stored with the design
- **GIVEN** design `spm` with run `RUN_2026-11-06_14-03-09`
- **WHEN** the user labels that run `baseline`
- **THEN** `spm/.hefesto/digital.json` SHALL record the label for that tag, and nothing inside `runs/RUN_2026-11-06_14-03-09/` SHALL change

#### Scenario: Consent not taken from a project
- **GIVEN** a design directory whose `.hefesto/digital.json` contains a member named `consent`
- **WHEN** the user starts the first run of that design
- **THEN** the consent dialog SHALL be shown

### Requirement: Flow input limits
Reading configuration files and run directories SHALL enforce these limits in both `magic-compat` modes (Q-DIGITAL-18). At a limit Hefesto SHALL stop reading that file with `DIGITAL-RUN-018`, naming the limit and the value, and SHALL show the rest of the design or run.

| input | limit |
|---|---|
| configuration file | 16 MiB, nesting depth 64, 100,000 keys |
| `resolved.json`, `state_out.json`, `hefesto-run.json`, `digital.json` | 64 MiB each |
| step directories per run; runs listed per design | 10,000; 10,000 |
| `dir::` input files hashed per run | 100,000 |
| login-environment output | 1 MiB |

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Too many inputs
- **GIVEN** a configuration whose `VERILOG_FILES` pattern matches 150,000 files
- **WHEN** the run is prepared
- **THEN** preparation SHALL stop with `DIGITAL-RUN-018` naming the 100,000-file limit, and no process SHALL be started

Hefesto also bounds the other files it reads about runs, in both modes and with `DIGITAL-RUN-018` (Q-DIGITAL-70): nesting depth 64 in every run JSON file; `process.json` 64 KiB; `--bare-version` output 64 KiB; `pdk_hashes.yaml` 1 MiB; one hashed input file 8 GiB; the displayed `flow.log` tail 64 KiB; each `flow-*` user setting 1 MiB; 256 registered installations; 100,000 live metrics per `state_out.json`; 10,000 run-tag collision suffixes; 1,000,000 entries visited when sizing or deleting one run.

#### Scenario: Deeply nested run file
- **GIVEN** a `hefesto-run.json` nested 100 levels deep
- **WHEN** the runs of the design are listed
- **THEN** that run SHALL be shown with status unknown, and the record SHALL NOT be parsed

### Requirement: Flow commands
The flow SHALL be available to scripts and the console through the command `flow` (Q-DIGITAL-11): `flow install add|remove|list|check`, `flow design new <dir>`, `flow config get|set <key> [<value>]`, `flow macro add <block> [<instance> <x> <y> <orientation>]`, `flow run <design dir> [-tag <tag>] [-flow <name>] [-from <step>] [-to <step>] [-skip <step>]... [-only <step>] [-j <n>] [-pdk <variant>] [-scl <library>] [-install <name>] [-rerun <tag>]`, `flow resume <run dir> [-from <step>]`, `flow cancel <run dir>`, `flow status <run dir>`, `flow runs <design dir>`, `flow keep <run dir> [-off]`, `flow label <run dir> <label>`, `flow delete <run dir> [-yes]`, `flow cleanup <design dir> <days> [-yes]`, and the results subcommands `results`, `report`, `compare` and `open` of capability `digital-flow-results`.

Each subcommand that starts a process SHALL go through Requirement "Consent and isolation". `hefesto-cli --flow-run <design dir> --allow-external-flow [run options]` (the options of `flow run`, plus `-resume <tag>`) SHALL run the flow headless and exit with status 0 when the run succeeded, 10 when it ended failed or completed with errors, and 1 for other errors. Results of `list`, `status` and `runs` SHALL be Tcl lists.

`flow config` and `flow macro` act on `-design <dir>` (default: the current folder) or `-config <file>`; `flow config get` of a missing key fails with `DIGITAL-CONFIG-057`; `flow config set` reads its value by the key's catalogue type for `-version <v>` (default: the newest tested version) (Q-DIGITAL-57, -59). A dot in the key separates a path into a section: `pdk::sky130*.FP_CORE_UTIL` names `FP_CORE_UTIL` in the `pdk::sky130*` section, checked against that variable's type (Q-DIGITAL-72).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Headless run without the option
- **WHEN** `hefesto-cli --flow-run spm` runs without `--allow-external-flow`
- **THEN** it SHALL exit with status 1 and a diagnostic naming the option, and no process SHALL be started

#### Scenario: Headless warnings
- **GIVEN** an installation reporting the untested version `3.1.0`
- **WHEN** `hefesto-cli --flow-run spm --allow-external-flow` runs
- **THEN** the warning SHALL be printed as `DIGITAL-RUN-012` "confirmed by --allow-external-flow", the run SHALL go on, and neither consent nor the confirmation SHALL be stored in the user settings (Q-DIGITAL-68)

#### Scenario: Delete from a script
- **WHEN** a headless script runs `flow delete spm/runs/RUN_1` without `-yes`
- **THEN** nothing SHALL be deleted and the command SHALL fail naming the directory; with `-yes` the directory SHALL be deleted (Q-DIGITAL-71)

#### Scenario: Get a missing key
- **WHEN** `flow config get NOPE -design d` runs on a design without `NOPE`
- **THEN** it SHALL fail with `DIGITAL-CONFIG-057`

#### Scenario: Set a key in a PDK section
- **GIVEN** a `config.yaml` whose `pdk::sky130*` section holds `FP_CORE_UTIL: 45`
- **WHEN** `flow config set pdk::sky130*.FP_CORE_UTIL 40 -config config.yaml` runs
- **THEN** only that value SHALL change to 40

#### Scenario: Digital windows opened by command
- **WHEN** a desktop script runs `hefesto::digital_flow_designs`, `hefesto::digital_flow_installations`, `hefesto::digital_flow_run`, `hefesto::digital_runs`, `hefesto::digital_compare_runs` or `hefesto::digital_export_macro`
- **THEN** the window the Digital menu item of the same script opens SHALL open, and the command SHALL return "<window> window opened"; in `hefesto-cli` these commands SHALL not exist (Q-DIGITAL-105)

#### Scenario: Design selected by command
- **GIVEN** a project folder holding the design `spm` with a run of `spm` going
- **WHEN** a desktop script runs `hefesto::digital_flow_designs spm`
- **THEN** Flow Designs SHALL open with `spm` selected as a click on its row selects it, the live run SHALL be re-attached and its progress view SHALL open, and the command SHALL return "Flow Designs window opened; design spm selected; progress window opened for run <tag>"; a name that is not a design of the project SHALL fail with `CMD-USAGE-001`, and the other Digital window commands SHALL take no argument (Q-DIGITAL-120)

### Requirement: LibreLane mechanisms (informative)
Hefesto SHALL treat this requirement as a description of LibreLane, not as a constraint on Hefesto. LibreLane is a Python package (entry point `librelane`) distributed through Nix and PyPI, with an option to re-run itself in a container. Each step invokes its tool as a subprocess; Magic steps run `magic -dnull -noconsole -rcfile <MAGICRC> <wrapper.tcl>` with the step script passed in an environment variable; Netgen LVS runs `lvs` with `-blackbox -json`. Tools report metrics to LibreLane by printing lines `%OL_METRIC`, `%OL_METRIC_I` or `%OL_METRIC_F` followed by a name and value. Hefesto MAY differ from these mechanisms; they are recorded so that Hefesto's parsing and future compatibility work (Q-DIGITAL-7) have a reference.

Compatibility: informative

(LibreLane ref: librelane/steps/magic.py:175-183, librelane/steps/netgen.py:255, librelane/steps/step.py:130-160, librelane/flows/classic.py:40-121)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Magic invocation seen in a step log
- **GIVEN** a completed run
- **WHEN** the user opens the `COMMANDS` file of the `Magic.DRC` step directory
- **THEN** it SHALL show a `magic -dnull -noconsole -rcfile …` command line, which Hefesto displays without interpreting it
