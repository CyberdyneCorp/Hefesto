# M13 operations and onboarding UI conformance

How the operations and onboarding screens match the forge design system (`openspec/specs/hefesto-design-system/spec.md`), the requirements of `hefesto-product-operations` and `hefesto-onboarding-and-help`, and their reference boards `docs/design/mockups/Operations.dc.html` and `docs/design/mockups/Onboarding.dc.html` (`openspec/changes/m13-operations/design.md` D16, tasks 14.1–14.3). Same format and rules as [m10-plot-route-ui-conformance.md](m10-plot-route-ui-conformance.md).

Every row names one element of a board, the spec scenario, rule or decision it serves, and the view model and headless test SHELL uses for it. Status values: **board only** (drawn, not built), **todo**, **partial** (built, gap recorded) and **done** (seen in a capture of the product app and matching the board). Nothing is claimed from code reading alone.

Owner: DESIGN (tasks 14.1–14.3: the boards, this table and the board review). SHELL fills in the view model, test and status columns (round 1: 15.1–15.3; round 2: 15.4–15.6; round 3: 15.7–15.8).

## Boards (DESIGN, tasks 14.1 and 14.2)

Drawn on 2026-12-06 (M13 operations round 1, branch `m13-operations-round1-shell`) in the M2–M4/M10 board format: the forge token `<style>` block and the 1.6 px stroke icon set copied from `ShuttleExport.dc.html` (plus download, shield, book, play and file icons), dark and light themes through `data-theme` on the root, numbered annotation pins and "Notes for SHELL", every control naming the command it issues. Each file has two roots: every state in the dark theme, then every state again in the light theme.

| Board | File | Size | States drawn |
|---|---|---|---|
| Operations | `Operations.dc.html` | 1440 × 3900, twice | first-launch "Privacy and updates" sheet over the main window; Settings > Privacy and its administrator-locked state; the preview sheet (crash report, usage statistics, update check) with the exact bytes; "Hefesto quit unexpectedly"; Settings > Updates; update available, downloading, ready to restart, tampered update, `.deb` notice; system-requirement message with one and several items, the below-recommendation notice; console echo |
| Onboarding | `Onboarding.dc.html` | 1440 × 3540, twice | New Project wizard: Template, PDK with Install, Location (valid, invalid name, folder not empty), Settings, Review with the command line, creating, failure; File menu and Welcome window entries; Help > Command Reference; tutorial panel (hint, failed check, completed); console echo |

Renders in `docs/images/ui/` are not made yet.

The commands on the boards that the core does not register yet (`preferences set <key> <value>`, `preferences firstlaunch done`, `preferences preview <category>`) are the shell's proposal for CONSENT (task 4.1); the diagnostic codes shown as `OPS-PROJECT-…` and `OPS-UPDATE-…` are placeholders until PROJECT and UPDATE assign them.

## Operations board (D16; tasks 15.1, 15.2 in round 1; 15.4–15.6 in round 2)

| Board element (pin) | Spec scenario or rule | View model and headless test | Status |
|---|---|---|---|
| First-launch sheet: three choices at their defaults (Ask, Off, On) with the data categories; Use These Settings; × and Esc keep the defaults (pin 1) | "Operations settings and consent": first-launch sheet, "Closing the sheet SHALL keep the defaults"; Q-TAPEOUT-127 | `FirstLaunchModel` (`ops_first_launch_model.hpp`); `tests/unit/shell/ops_first_launch_model_test.cpp` | partial |
| No request of any kind while the sheet is open (pin 1) | scenario "No request before the first-launch sheet" | `NetworkGate` (`ops_first_launch_model.hpp`); `ops_first_launch_model_test.cpp` "no request while the sheet is open" with a transport that fails the test on any call | partial |
| Settings > Privacy: crash-report mode, usage statistics, Preview (pin 2) | "Operations settings and consent"; Q-TAPEOUT-126 | `PrivacyPaneModel` (`ops_settings_model.hpp`); `tests/unit/shell/ops_settings_model_test.cpp` | partial |
| Administrator-locked controls with the lock line (pin 3) | scenarios "Administrator restricts telemetry", "Site layer cannot enable sending" | `PrivacyPaneModel`; `ops_settings_model_test.cpp` "administrator-locked telemetry" | partial |
| Crash report list with Show and Delete, Delete All (pin 2) | "Crash report storage and preview" ("Settings SHALL offer Delete all crash reports"); Q-TAPEOUT-130, -131 | `CrashReportListModel` (`ops_settings_model.hpp`) over `crashreport list`; `ops_settings_model_test.cpp` | partial |
| Preview sheet: exact bytes with the byte count, three categories, Copy (pin 4) | "Crash report storage and preview" ("Show Report SHALL display the exact bytes"); design D5; Q-TAPEOUT-134 (round-1 part) | `PreviewSheetModel` (`ops_settings_model.hpp`); `ops_settings_model_test.cpp` "preview shows the bytes unchanged" | partial |
| View Pending Data, Delete Queued Data (pin 2) | "Telemetry record format and queue"; Q-TAPEOUT-134 | round 2 (task 15.4) | board only |
| "Hefesto quit unexpectedly" with Show Report, Send Once, Always Send, Don't Send (pin 5) | "Crash report storage and preview"; Q-TAPEOUT-131 | round 2 (task 15.4) | board only |
| Settings > Updates (pin 6) | "Desktop update channels"; Q-TAPEOUT-138 | round 2 (task 15.5) | board only |
| Update available, downloading, ready to restart, tampered update, `.deb` notice (pin 7) | "Update manifest and verification" scenario "Tampered update"; Q-TAPEOUT-139 | round 2 (task 15.5) | board only |
| System-requirement message, one and several items; below-recommendation notice (pin 8) | "Minimum system requirements" scenario "No Vulkan driver"; Q-TAPEOUT-146 | round 2 (task 15.6) | board only |
| Console echo (pin 9) | design D16 "every action issues a command echoed in the console" | each model returns command lines run through `ScreenContext::run`; tests check the lines | partial |

## Onboarding board (D16; task 15.3 in round 1; 15.7, 15.8 and 11.3 in round 3)

| Board element (pin) | Spec scenario or rule | View model and headless test | Status |
|---|---|---|---|
| Wizard frame: stepper (done ✓, current, error !), Back / Next / Create, Cancel | "New-project command and atomic creation" (steps Template, PDK, Location, Settings, Review); Q-TAPEOUT-147 | `NewProjectWizardModel` (`onboarding_wizard_model.hpp`); `tests/unit/shell/onboarding_wizard_model_test.cpp` | partial |
| Template: cards per PDK, round-2 kinds disabled (pin 1) | "Templates and example designs"; Q-TAPEOUT-149 | `NewProjectWizardModel` template step; test "Next needs a template" | partial |
| PDK: installed versions, Install for a missing PDK (pin 2) | "New-project wizard" ("offers to install the PDK if it is missing") | `NewProjectWizardModel` PDK step; test "Install issues pdk install" | partial |
| Location: name rule, folder absent or empty, inline errors (pin 3) | "New-project command and atomic creation" (name `[A-Za-z][A-Za-z0-9_]{0,63}`, scenario "Folder not empty") | `NewProjectWizardModel` location step; tests for the name rule and a non-empty folder | partial |
| Settings: units, `magic-compat` ON, agent `none` (pin 4) | "New-project wizard"; Q-TAPEOUT-147 defaults | `NewProjectWizardModel` settings step; test "defaults add no option" | partial |
| Review: files and the exact command; Create issues the same line (pin 5) | scenario "Same result from the wizard and the CLI" | `NewProjectWizardModel::command()`; test "Create issues the command Review shows" | partial |
| Creating and failure (pin 6) | "a failed or cancelled creation leaves no partial project" | `NewProjectWizardModel::finish()`; test "a failed command keeps the wizard open with the diagnostic" | partial |
| File > New Project… (pin 7) | "New-project wizard" | `menu_bar_model.cpp` entry; `onboarding_wizard_model_test.cpp` "File menu starts with New Project…" | partial |
| Welcome window entries New Project…, Open Example…, Tutorials (pin 7) | "Templates and example designs", "Interactive tutorials" | round 3 (tasks 11.3, 15.8) | board only |
| Help > Command Reference (pin 8) | "Command help" | round 3 (task 15.7) | board only |
| Tutorial panel: hint, failed check, completed (pin 9) | "Interactive tutorials" scenario "Step verification" | round 3 (task 15.8) | board only |
| Console echo (pin 10) | design D16 | the wizard returns its command line; the test checks it | partial |

## As landed (SHELL, round 1)

Built on 2026-12-06 (branch `m13-operations-round1-shell`): the view models in `src/shell/desktop/src/ops_first_launch_model.*`, `ops_settings_model.*` and `onboarding_wizard_model.*`, the Raven-free windows `ops_first_launch_sheet.*`, `ops_settings_window.*` (with the preview sheet) and `onboarding_wizard_window.*`, the menu items (`ops_menu.*`, `onboarding_menu.*`) and `OpsDesktopScreens` (`ops_desktop_screens.*`), the unit the main window owns. Tests: `tests/unit/shell/ops_first_launch_model_test.cpp`, `ops_settings_model_test.cpp`, `onboarding_wizard_model_test.cpp` (26 cases, all passing headless). Every `partial` row has these gaps:

- The main window does not own `OpsDesktopScreens` yet (`main_window.hpp` and `m4_window.cpp` belong to no workstream of this change; the edit is an open item for the round integration), so no capture of the product app exists.
- The consent and first-launch state come from `read_core_ops_state` (`ops::consent::resolve` over the session's settings stack, the site file and `<app state>/ops/first-launch.json`). The commands `preferences set|firstlaunch|preview` are the shell's proposal for CONSENT 4.1/4.2 (no core command writes the consent keys yet); `crashreport list` output is parsed as one report per line (id, time, process) until CRASH 5.5 fixes the format.
- The wizard's templates come from `builtin_template_options()` (no file list) until PROJECT's registry (10.2) is bound; Review then lists only `hefesto.project`.
- Install in the wizard runs `pdk install` as a blocking console line, not as a PDK manager job with progress.
- The board's toggles are drawn as Raven check boxes and the segmented controls as button groups (the chosen one primary), as in the Export Image dialog.

## Design-system follow-up

`hefesto-design-system` "Screen patterns follow the reference mockups" lists the main screens; a bullet for the operations and onboarding boards belongs to a file outside this workstream and is reported as an open item for the round integration.

## Sign-off

- Boards drawn: 2026-12-06 (DESIGN, round 1).
- Design review sign-off: signed off 2026-12-06 by the user (delegated, under the user's delegated-sign-off rule of 2026-12-04; checked on the user's M3 Pro: `Operations.dc.html` and `Onboarding.dc.html` rendered in a 1440 px WKWebView, 7800 px and 7080 px tall with the dark root and the light root, nothing clipped and no element overflowing its card; drawn: every state of design D16 listed above). No board changes asked for. The screens are not built yet, so no screen was compared; SHELL may start 15.1–15.3.
