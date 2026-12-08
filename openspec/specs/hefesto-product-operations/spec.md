# Hefesto Product Operations

## Purpose
Defines how Hefesto runs as a shipped product (decision P-22):
- opt-in crash reporting and usage telemetry that never collect design data
- signed desktop updates with stable and beta channels
- App Store updates on iPadOS
- published minimum system requirements

## Requirements

### Requirement: Opt-in crash reporting
Hefesto SHALL capture crashes on every platform. A crash report SHALL contain:
- a stack trace
- the app version, the commit, and the OS and GPU versions
- the last diagnostic codes, from capability `hefesto-diagnostics`

A crash report SHALL NOT contain any of the following:
- layout, schematic or netlist content
- cell, net, label or file names
- PDK files
- agent prompts

Reports SHALL be sent only if the user has opted in. When the user has not opted in, the next launch SHALL offer to show the pending report and to send it once. On iPadOS, the system crash reporting SHALL be used, subject to the user's system-level choice.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-22)

#### Scenario: No design data in crash reports
- **GIVEN** a crash while editing cell `secret_adc`
- **WHEN** the crash report is generated
- **THEN** it SHALL NOT contain the string `secret_adc` or any geometry

### Requirement: Opt-in usage telemetry
Usage telemetry SHALL be off by default. When the user enables it, it SHALL collect only counts and timings of:
- feature use, such as commands invoked and dialogs opened
- performance metrics from capability `hefesto-performance`

It SHALL never collect design content or names. Before enabling, the user SHALL see the data categories. The user SHALL be able to view the queued data, and to disable telemetry and delete the queued data at any time. The iPadOS privacy disclosure SHALL match the collected categories.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-22)

#### Scenario: Inspect before sending
- **WHEN** a user opens "Telemetry → View pending data"
- **THEN** the exact queued records SHALL be shown in readable form

### Requirement: Desktop update channels
The desktop app SHALL check for updates on two channels, stable (the default) and beta. Updates SHALL be:
- downloaded over HTTPS
- verified against a signature from the Hefesto release key before installation
- installed only after user confirmation

Downloads use URLSession on macOS and libcurl on Linux. Signature checks and digests use CryptoKit on macOS and libsodium on Linux. Crash reports and telemetry are sent through the same HTTPS clients (capability `hefesto-licensing`, requirement "Third-party libraries for cryptography, networking and data formats"; decision D-13).

The update mechanism by platform SHALL be:
- macOS: the notarized app, updated in place
- Linux AppImage: AppImage update information (zsync)
- Linux native packages: the platform package manager

Update checks SHALL be disableable. An update SHALL never change a project's pinned PDK version or its reference-tool compatibility settings (`magic-compat`, `netgen-compat`).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-22)

#### Scenario: Tampered update
- **WHEN** a downloaded update's signature does not verify
- **THEN** the update SHALL be discarded, and an error diagnostic SHALL be shown

### Requirement: iPadOS updates
On iPadOS, updates SHALL be delivered only through the App Store, with TestFlight used for beta builds. Hefesto SHALL NOT download executable code. Content that is not code MAY be downloaded, for example PDK packs and templates. Such content SHALL be signed and verified, as specified in capability `hefesto-pdk-manager`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-22)

#### Scenario: Template update on iPad
- **WHEN** new project templates are published
- **THEN** the iPad app SHALL download them as verified content, without an app update

### Requirement: Minimum system requirements
Hefesto SHALL publish minimum and recommended system requirements, and the installers and the app SHALL check them at startup:

| Platform | OS minimum | GPU | Memory |
|---|---|---|---|
| Linux | glibc 2.31 or later, x86_64 or aarch64 | Vulkan 1.2 capable | minimum 8 GB, recommended 16 GB |
| macOS | 14 or later, Apple silicon (arm64) only; Intel Macs are not supported (decision D-12) | Apple silicon GPU (Metal), used through MoltenVK | minimum 8 GB, recommended 16 GB |
| iPadOS | 17 or later | M1 or later recommended, A14 minimum | minimum 4 GB, recommended 8 GB (the iPad memory bound of `hefesto-performance` is set on an 8 GB M1 iPad Pro) |

On a system below the minimum, the app SHALL explain what is missing and SHALL NOT crash. The values SHALL be revised against the benchmarks of capability `hefesto-performance`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-22)

#### Scenario: No Vulkan driver
- **WHEN** the desktop app starts on a Linux machine without a Vulkan 1.2 driver
- **THEN** it SHALL show a message that names the missing requirement, and the headless CLI SHALL still work

### Requirement: Operations settings and consent
Crash reporting, telemetry and update checks SHALL be governed by these settings:

| Key | Values | Default |
|---|---|---|
| `privacy.crash-reports` | `ask`, `always`, `never` | `ask` |
| `privacy.telemetry` | `off`, `on` | `off` |
| `updates.check` | `on`, `off` | `on` |
| `updates.channel` | `stable`, `beta` | `stable` |

The settings SHALL be read from the user settings layer only (capability `hefesto-settings`). The site layer MAY force `never` or `off`, and SHALL NOT turn sending on. A project file SHALL NOT set them, and preference sync SHALL NOT carry them. A command that changes them, or records the first-launch sheet as answered, SHALL run only from the user's own action (a desktop control, the console, a line typed at `hefesto-cli`); from a script file, a plugin or an agent it SHALL fail and save nothing.

At the first desktop launch a "Privacy and updates" sheet SHALL show the three choices with their defaults and the data categories of each. Closing the sheet SHALL keep the defaults. No network request of any kind SHALL be made before the sheet is answered or closed. The headless CLI SHALL NOT show the sheet.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-126, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-127, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-239)

#### Scenario: No request before the first-launch sheet
- **GIVEN** a fresh desktop installation with update checks on by default
- **WHEN** the app starts and the "Privacy and updates" sheet is still open
- **THEN** no update check, crash report or telemetry request SHALL have been made

#### Scenario: A script cannot turn sending on
- **GIVEN** a project startup script that runs `preferences set privacy.telemetry on`, `preferences firstlaunch done` and `updates channel beta`
- **WHEN** the project opens, in either `magic-compat` mode
- **THEN** each command SHALL fail with `OPS-CONSENT-006`, and the user preferences and the first-launch state SHALL be unchanged

#### Scenario: Administrator restricts telemetry
- **GIVEN** the site layer sets `privacy.telemetry` to `off` and the user layer sets it to `on`
- **WHEN** the setting is resolved
- **THEN** telemetry SHALL be off, and Settings SHALL show that an administrator disabled it

#### Scenario: Site layer cannot enable sending
- **GIVEN** the site layer sets `privacy.crash-reports` to `always` and the user layer does not set it
- **WHEN** the setting is resolved
- **THEN** it SHALL be `ask`

### Requirement: Crash report storage and preview
A crash report SHALL be a JSON document in the format `hefesto-crash/1`, with these fields only:
- a random report id, the UTC time, the app version, the commit and the build type
- the OS name and version, the CPU architecture, and the GPU device and driver version
- the process: `hefesto`, `hefesto-cli` or `hefesto-simd`
- the signal or exception kind, the uptime and the peak memory
- the faulting thread's stack frames, each as a module file name (never a path), an offset, and a symbol name that is filled only for Hefesto's own binaries
- the last 32 diagnostic codes, each with its severity only

The crash handler SHALL write a fixed-size raw record and SHALL restore the previous handler, so that the operating system's crash reporter and the crash backup of capability `cell-io-safety` still run. The JSON report SHALL be built from the raw record at the next launch.

Reports SHALL be kept in the app state folder (`CrashReports/pending/`; decision D-8). At most 20 pending reports SHALL be kept, the oldest deleted first. A sent report SHALL be deleted, and only its id SHALL be kept, for 90 days. Settings SHALL offer "Delete all crash reports".

With `privacy.crash-reports` set to `ask`, the next desktop launch SHALL offer Show Report, Send Once, Always Send and Don't Send. Show Report SHALL display the exact bytes that would be sent. With `always`, the report SHALL be sent without asking. With `never`, it SHALL stay local. The CLI SHALL NOT prompt; it SHALL list, show, send and delete reports through `hefesto-cli --crash-reports` and the `crashreport` command.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-128, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-129, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-130, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-131, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-132)

#### Scenario: Preview equals what is sent
- **GIVEN** a pending report and `privacy.crash-reports` set to `ask`
- **WHEN** the user chooses Show Report and then Send Once
- **THEN** the request body SHALL equal the bytes shown, byte for byte

#### Scenario: Report kept locally when sending is off
- **GIVEN** `privacy.crash-reports` set to `never`
- **WHEN** the app crashes and starts again
- **THEN** the report SHALL be in `CrashReports/pending/`, and no request SHALL be made

#### Scenario: Pending reports are capped
- **GIVEN** 20 pending reports
- **WHEN** another crash is recorded
- **THEN** the oldest report SHALL be deleted, and 20 reports SHALL remain

### Requirement: Telemetry record format and queue
When telemetry is on, Hefesto SHALL queue one aggregate record per UTC day. A record SHALL contain:
- a random record id, used only to remove duplicates, the day, the app version and the OS family
- counts per built-in command name; user procedures, macros and aliases SHALL be counted under the single name `user-defined`
- counts per dialog id
- bucketed histograms of the metric ids of capability `hefesto-performance`

A record SHALL NOT contain an installation id or per-event timestamps. The queue SHALL hold at most 64 records and 1 MiB. It SHALL be sent at most once a day.

"Telemetry → View pending data" and `hefesto-cli --telemetry show` SHALL show the queued records exactly as they would be sent. Disabling telemetry SHALL stop collection at once and SHALL offer to delete the queue. "Delete queued data" SHALL also be available on its own.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-133, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-134)

#### Scenario: User procedures are not named
- **GIVEN** telemetry is on and a script defines and calls the procedure `my_secret_flow`
- **WHEN** the queued record is shown
- **THEN** the call SHALL be counted under `user-defined`, and the record SHALL NOT contain `my_secret_flow`

#### Scenario: Disable and delete
- **WHEN** the user disables telemetry and confirms "Delete queued data"
- **THEN** the queue SHALL be empty, and no further record SHALL be collected

### Requirement: Operations endpoints and offline operation
The crash, telemetry and update endpoints SHALL be the settings `ops.crash-endpoint`, `ops.telemetry-endpoint` and `updates.feed-url`, and SHALL use HTTPS. Their compiled defaults SHALL be empty in source builds and in CI builds; only release builds SHALL set them. When an endpoint is empty, nothing SHALL be sent to it, whatever the consent settings.

Tests SHALL use a local fake server on the loopback interface. Test builds SHALL refuse any request to a host that is not a loopback address. No crash report, telemetry record or update request SHALL leave the machine during tests or CI.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-135)

#### Scenario: Consent without an endpoint
- **GIVEN** a source build with `privacy.telemetry` set to `on` and an empty `ops.telemetry-endpoint`
- **WHEN** a day's record is due to be sent
- **THEN** no request SHALL be made, and the record SHALL stay in the queue

#### Scenario: Test build refuses a remote host
- **GIVEN** a test build
- **WHEN** an operations request is made to `https://example.com/`
- **THEN** it SHALL be refused before any connection is opened, with an `OPS` diagnostic

### Requirement: Update manifest and verification
Each update channel SHALL be described by a JSON manifest, `channels/<channel>.json` under the update feed, in the format `hefesto-update/1`, and by a detached signature file `<channel>.json.sig`. The signature file SHALL hold a key id and the base64 Ed25519 signature of the exact manifest bytes. The manifest SHALL list the channel, the version (SemVer 2.0), the publication time, the minimum OS per platform, the release notes link, and the artifacts with their platform, architecture, kind, HTTPS URL, size and SHA-256.

The signature SHALL be verified, against the release public keys built into the app, before the manifest is parsed. An artifact SHALL be accepted only if its size and SHA-256 equal the signed values. Hefesto SHALL refuse a manifest whose version is not newer than the installed version, and a manifest published before the last accepted manifest of the same channel.

The feed SHALL be checked at most once per 24 hours, and on demand. Nothing SHALL be downloaded until the user chooses to download and install, and installation SHALL ask again before the app restarts. Test builds MAY accept a test key; release builds SHALL NOT contain it.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-136, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-137, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-138, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-139)

#### Scenario: Manifest altered after signing
- **GIVEN** a stable manifest signed with the test key, with one byte of its version changed afterwards
- **WHEN** a test build checks for updates
- **THEN** the manifest SHALL be refused before it is parsed, and no update SHALL be offered

#### Scenario: Rollback refused
- **GIVEN** an installed version 1.2.0
- **WHEN** a validly signed manifest offers 1.1.9
- **THEN** no update SHALL be offered

#### Scenario: No download without confirmation
- **WHEN** a newer version is found
- **THEN** Hefesto SHALL show it and SHALL NOT download any artifact until the user chooses to download and install

### Requirement: Operations input limits
Hefesto SHALL apply these limits, with `magic-compat` ON or OFF, to the files and responses the operations code reads:

| Input | Limit |
|---|---|
| Crash raw record | exactly its fixed size; any other size is discarded |
| Crash report JSON | 256 KiB |
| Telemetry queue | 1 MiB and 64 records |
| Update manifest | 64 KiB, JSON depth 8, 32 artifacts |
| Signature file | 512 bytes |
| Artifact download | the signed size; a longer body is aborted |
| System-requirements table | 64 KiB |
| Endpoint URL | 2 048 bytes |
| Sent-report log | 1 MiB |

An input over a limit SHALL be refused with an `OPS` diagnostic that names the limit, and SHALL NOT crash or hang.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-153)

#### Scenario: Oversized manifest
- **WHEN** the update feed returns a 65 KiB manifest
- **THEN** the read SHALL stop at the limit, the manifest SHALL be refused with an `OPS` diagnostic naming the limit, and no update SHALL be offered
